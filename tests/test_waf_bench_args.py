"""Profile validation runs without a Talweg device."""
import json
from pathlib import Path
import subprocess
import sys
import tempfile
import unittest

SCRIPT = Path(__file__).resolve().parents[1] / "benchmarks" / "bench_waf_analysis.py"


class WafProfileTests(unittest.TestCase):
    def test_invalid_counts_never_start_the_benchmark(self):
        with tempfile.TemporaryDirectory() as scratch:
            profile = Path(scratch) / "profile.json"
            for count in (0, -1, 1.5, True, "500", None):
                with self.subTest(count=count):
                    profile.write_text(json.dumps({"total_operations": count}), encoding="utf-8")
                    result = subprocess.run([sys.executable, str(SCRIPT), "--workload", str(profile)],
                                            cwd=scratch, capture_output=True, text=True, timeout=10)
                    self.assertEqual(result.returncode, 2, result.stdout + result.stderr)
                    self.assertIn("total_operations must be a positive integer", result.stderr)
                    self.assertFalse(result.stdout)
                    self.assertNotIn("Traceback", result.stderr)

    def test_invalid_profile_fields_fail_before_media_setup(self):
        cases = [
            ({"working_set_lbas": 0}, "working_set_lbas"),
            ({"working_set_lbas": True}, "working_set_lbas"),
            ({"distribution": "random-typo"}, "distribution"),
            ({"overprovisioning_sweep": []}, "overprovisioning_sweep"),
            ({"overprovisioning_sweep": [-0.1]}, "overprovisioning_sweep"),
            ({"overprovisioning_sweep": [float("nan")]}, "overprovisioning_sweep"),
            ({"distribution": "zipfian", "theta": "1"}, "theta"),
        ]
        with tempfile.TemporaryDirectory() as scratch:
            profile = Path(scratch) / "profile.json"
            for content, field in cases:
                with self.subTest(content=content):
                    profile.write_text(json.dumps(content), encoding="utf-8")
                    result = subprocess.run([sys.executable, str(SCRIPT), "--workload", str(profile)],
                                            cwd=scratch, capture_output=True, text=True, timeout=10)
                    self.assertEqual(result.returncode, 2, result.stdout + result.stderr)
                    self.assertIn(field, result.stderr)
                    self.assertFalse(result.stdout)
                    self.assertNotIn("Traceback", result.stderr)

if __name__ == "__main__":
    unittest.main()
