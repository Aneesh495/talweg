#!/usr/bin/env python3
"""
Talweg End-to-End Block I/O Integration Test Suite
Validates random read/write consistency, unmapped read zeroing, and TRIM semantics.
"""

import unittest
import subprocess
import socket
import struct
import time
import os
import tempfile

TALWEG_PROTO_MAGIC = 0x54574750

TALWEG_CMD_PING = 1
TALWEG_CMD_READ = 2
TALWEG_CMD_WRITE = 3
TALWEG_CMD_TRIM = 4
TALWEG_CMD_FLUSH = 5
TALWEG_CMD_STATS = 6
TALWEG_CMD_GC = 7

HDR_FORMAT = "<IHHQIIiII"
HDR_SIZE = struct.calcsize(HDR_FORMAT)

class TalwegIntegrationTest(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        work = tempfile.TemporaryDirectory(prefix="talweg-io-")
        cls.addClassCleanup(work.cleanup)
        cls.socket_path = os.path.join(work.name, "io.sock")
        cls.media_path = os.path.join(work.name, "io.flash")

        subprocess.run(["./bin/talweg", "format", "--output", cls.media_path, "--blocks", "128", "--pages", "64"],
                       check=True, stdout=subprocess.DEVNULL)
        server = subprocess.Popen(["./bin/talweg", "serve", "--socket", cls.socket_path, "--media", cls.media_path],
                                  stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
        cls.addClassCleanup(cls._stop_server, server)
        for _ in range(50):
            if os.path.exists(cls.socket_path):
                return
            if server.poll() is not None:
                raise RuntimeError(f"Talweg server exited during setup: {server.returncode}")
            time.sleep(0.05)
        raise RuntimeError("Talweg server did not create its socket")

    @staticmethod
    def _stop_server(server):
        server.terminate()
        try:
            server.wait(timeout=5)
        except subprocess.TimeoutExpired:
            server.kill()
            server.wait()

    def _recv_exact(self, s, n):
        buf = b""
        while len(buf) < n:
            chunk = s.recv(n - len(buf))
            if not chunk:
                break
            buf += chunk
        return buf

    def _send_cmd(self, s, cmd, lba=0, payload=b""):
        hdr = struct.pack(HDR_FORMAT, TALWEG_PROTO_MAGIC, cmd, 0, 1, lba, 1, 0, len(payload), 0)
        s.sendall(hdr)
        if payload:
            s.sendall(payload)
        resp_hdr_bytes = self._recv_exact(s, HDR_SIZE)
        self.assertEqual(len(resp_hdr_bytes), HDR_SIZE)
        magic, resp_cmd, flags, tag, r_lba, count, status, payload_len, crc = struct.unpack(HDR_FORMAT, resp_hdr_bytes)
        resp_payload = b""
        if payload_len > 0:
            resp_payload = self._recv_exact(s, payload_len)
            self.assertEqual(len(resp_payload), payload_len)
        return status, resp_payload

    def test_01_ping(self):
        with socket.socket(socket.AF_UNIX, socket.SOCK_STREAM) as s:
            s.connect(self.socket_path)
            status, _ = self._send_cmd(s, TALWEG_CMD_PING)
            self.assertEqual(status, 0)

    def test_02_write_read_consistency(self):
        with socket.socket(socket.AF_UNIX, socket.SOCK_STREAM) as s:
            s.connect(self.socket_path)
            golden = {}
            for i in range(100):
                lba = i * 7
                data = os.urandom(4096)
                golden[lba] = data
                status, _ = self._send_cmd(s, TALWEG_CMD_WRITE, lba=lba, payload=data)
                self.assertEqual(status, 0)

            for lba, expected_data in golden.items():
                status, payload = self._send_cmd(s, TALWEG_CMD_READ, lba=lba)
                self.assertEqual(status, 0)
                self.assertEqual(len(payload), 4096)
                self.assertEqual(payload, expected_data)

    def test_03_trim_and_zero_read(self):
        with socket.socket(socket.AF_UNIX, socket.SOCK_STREAM) as s:
            s.connect(self.socket_path)
            lba = 999
            data = b"T" * 4096
            status, _ = self._send_cmd(s, TALWEG_CMD_WRITE, lba=lba, payload=data)
            self.assertEqual(status, 0)

            status, payload = self._send_cmd(s, TALWEG_CMD_READ, lba=lba)
            self.assertEqual(payload, data)

            # Trim LBA
            status, _ = self._send_cmd(s, TALWEG_CMD_TRIM, lba=lba)
            self.assertEqual(status, 0)

            # Reading trimmed LBA returns zeroes
            status, payload = self._send_cmd(s, TALWEG_CMD_READ, lba=lba)
            self.assertEqual(status, 0)
            self.assertEqual(payload, b"\x00" * 4096)

    def test_04_stats_reporting(self):
        with socket.socket(socket.AF_UNIX, socket.SOCK_STREAM) as s:
            s.connect(self.socket_path)
            status, payload = self._send_cmd(s, TALWEG_CMD_STATS)
            self.assertEqual(status, 0)
            self.assertGreaterEqual(len(payload), 56)

    def test_heatmap_distinguishes_preview_cells_from_controller_metrics(self):
        result = subprocess.run(
            ["./bin/talweg", "heatmap", "--socket", self.socket_path, "--blocks", "32"],
            capture_output=True, text=True, timeout=5,
        )
        self.assertEqual(result.returncode, 0, result.stderr)
        self.assertIn("Illustrative layout only; no per-block erase data", result.stdout)
        self.assertIn("Preview cells: 32", result.stdout)
        self.assertIn("Live aggregate wear: Min Erase:", result.stdout)
        self.assertNotIn("Total Blocks:", result.stdout)
        self.assertNotIn("HEALTHY", result.stdout)

if __name__ == '__main__':
    unittest.main()
