import os
import subprocess
import tempfile
import unittest
from pathlib import Path

CLI = Path(os.environ.get("TALWEG_TEST_CLI", Path(__file__).resolve().parents[1] / "bin" / "talweg")).resolve()


class ServeExistingImage(unittest.TestCase):
    def test_serve_does_not_format_existing_unreadable_media(self):
        with tempfile.TemporaryDirectory(prefix="talweg-existing-") as directory:
            root = Path(directory)
            image = root / "unreadable.flash"
            socket = root / "test.sock"
            original = b"offline storage image fixture\n"
            image.write_bytes(original)
            # An old build might start serving after reformatting the image.
            # Always stop the fixture process and inspect the image afterward.
            with subprocess.Popen(
                [str(CLI), "serve", "--media", str(image), "--socket", str(socket)],
                cwd=root, text=True, stdout=subprocess.PIPE, stderr=subprocess.PIPE,
            ) as process:
                try:
                    stdout, stderr = process.communicate(timeout=2)
                except subprocess.TimeoutExpired:
                    process.terminate()
                    stdout, stderr = process.communicate(timeout=5)
            self.assertEqual(image.stat().st_size, len(original),
                             f"serve replaced existing media: {stdout} {stderr}")
            self.assertEqual(image.read_bytes(), original)
            self.assertEqual(process.returncode, 1, stdout + stderr)
            self.assertIn("will not replace existing media", stderr)
            self.assertFalse(socket.exists())
