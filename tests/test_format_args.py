import os
import subprocess
import tempfile
import unittest
from pathlib import Path

CLI = Path(os.environ.get("TALWEG_TEST_CLI", Path(__file__).resolve().parents[1] / "bin" / "talweg")).resolve()


class FormatArguments(unittest.TestCase):
    def test_malformed_options_do_not_replace_existing_images(self):
        cases = [
            (["--block", "4"], "--block"),
            (["--pages"], "--pages"),
            (["--output"], "--output"),
            (["--output", "--blocks", "32"], "--output"),
            (["--pages", "2junk"], "--pages"),
            (["--pages", "0"], "--pages"),
            (["--user-lba", "-1"], "--user-lba"),
            (["--user-lba", "4294967296"], "--user-lba"),
        ]
        for args, flag in cases:
            with self.subTest(args=args), tempfile.TemporaryDirectory() as folder:
                image = Path(folder) / "storage.flash"
                image.write_bytes(b"keep this image")
                result = subprocess.run(
                    [str(CLI), "format", "--output", str(image), "--blocks", "16", "--pages", "2", *args],
                    cwd=folder, capture_output=True, text=True, timeout=10,
                )
                self.assertEqual(image.read_bytes(), b"keep this image")
                self.assertNotEqual(result.returncode, 0)
                self.assertIn(flag, result.stderr)
                self.assertEqual(sorted(p.name for p in Path(folder).iterdir()), ["storage.flash"])

    def test_valid_small_image_still_formats(self):
        with tempfile.TemporaryDirectory() as folder:
            image = Path(folder) / "test.flash"
            result = subprocess.run(
                [str(CLI), "format", "--output", str(image), "--blocks", "16", "--pages", "2", "--user-lba", "12"],
                cwd=folder, capture_output=True, text=True, timeout=10,
            )
            self.assertEqual(result.returncode, 0, result.stderr)
            self.assertGreater(image.stat().st_size, 16 * 2 * 4096)
            self.assertIn("12 sectors", result.stdout)
