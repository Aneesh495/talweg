"""Exercise benchmark argument handling without touching flash or sockets."""

import contextlib
import io
import runpy
import sys
import unittest
from pathlib import Path
from types import SimpleNamespace
from unittest.mock import Mock, patch


SCRIPT = Path(__file__).resolve().parents[1] / "benchmarks" / "bench_latency_percentiles.py"


class InvalidLatencyBenchmarkArguments(unittest.TestCase):
    def test_invalid_workloads_are_rejected_before_opening_media(self):
        for flag, value in [
            ("--ops", "0"), ("--ops", "-1"),
            ("--ratio", "-0.01"), ("--ratio", "1.01"),
            ("--ratio", "nan"), ("--ratio", "inf"),
        ]:
            with self.subTest(flag=flag, value=value):
                main = runpy.run_path(str(SCRIPT))["main"]
                native = Mock()
                native.run.side_effect = AssertionError("invalid input reached media setup")
                filesystem = SimpleNamespace(path=SimpleNamespace(exists=lambda _: False))
                stderr = io.StringIO()
                with patch.dict(main.__globals__, {"subprocess": native, "os": filesystem}), \
                        patch.object(sys, "argv", [str(SCRIPT), flag, value]), \
                        contextlib.redirect_stderr(stderr), contextlib.redirect_stdout(io.StringIO()):
                    with self.assertRaises(SystemExit) as caught:
                        main()
                self.assertEqual(caught.exception.code, 2)
                self.assertIn(flag, stderr.getvalue())
                native.run.assert_not_called()


if __name__ == "__main__":
    unittest.main()
