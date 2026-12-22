"""Ensure incomplete benchmark responses are not counted as successful samples."""
import runpy
import struct
import unittest
from pathlib import Path

BENCH = runpy.run_path(str(Path(__file__).resolve().parents[1] /
                           "benchmarks" / "bench_latency_percentiles.py"))
send_cmd = BENCH["send_cmd"]
FMT = BENCH["HDR_FORMAT"]


class FakeSocket:
    def __init__(self, data):
        self.data = data

    def sendall(self, data):
        pass

    def recv(self, size):
        result = self.data[:min(size, 3)]
        self.data = self.data[len(result):]
        return result


class ResponseTests(unittest.TestCase):
    def test_incomplete_response_is_not_success(self):
        header = struct.pack(FMT, BENCH["TALWEG_PROTO_MAGIC"], 2, 0, 1,
                             0, 1, 0, 4, 0)
        self.assertEqual(send_cmd(FakeSocket(header + b"ab"), 2), (-1, b""))
        self.assertEqual(send_cmd(FakeSocket(header[:-1]), 2), (-1, b""))
        self.assertEqual(send_cmd(FakeSocket(header + b"abcd"), 2), (0, b"abcd"))
