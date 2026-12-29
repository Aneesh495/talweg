"""Independent literal-state oracle for the installed offline preview."""
import json
import os
import random
import subprocess
import tempfile
import unittest
from fractions import Fraction
from pathlib import Path

CLI = Path(os.environ.get("TALWEG_TEST_CLI", Path(__file__).resolve().parents[1] / "bin" / "talweg")).resolve()


def reference(blocks, pages, threshold, events):
    slots = [[0] * pages for _ in range(blocks)]
    wear = [0] * blocks
    modified = [0] * blocks
    clock = 1
    for op, b in events:
        if op in ("program", "invalidate"):
            i = slots[b].index(0 if op == "program" else 1)
            slots[b][i] = 1 if op == "program" else 2
            clock += 1
            modified[b] = clock
        else:
            assert 1 not in slots[b] and 2 in slots[b]
            slots[b] = [0] * pages
            modified[b] = 0
            wear[b] += 1
    valid = [s.count(1) for s in slots]
    invalid = [s.count(2) for s in slots]
    ages = [clock - t + 1 for t in modified]
    eligible = [b for b in range(blocks) if invalid[b]]
    fallback = blocks - 1
    greedy = max(eligible, key=lambda b: invalid[b]) if eligible else fallback
    benefit = max(eligible, key=lambda b: Fraction((pages - valid[b]) * ages[b], pages + valid[b])) if eligible else fallback
    return {
        "schema": "talweg-policy-preview-v1", "synthetic": True,
        "pages_per_block": pages, "threshold": threshold, "events": len(events),
        "blocks": [{"id": b, "valid": valid[b], "invalid": invalid[b],
                    "free": pages - valid[b] - invalid[b], "age": ages[b],
                    "erases": wear[b]} for b in range(blocks)],
        "ranking": {"greedy": greedy, "cost_benefit": benefit, "cat": benefit,
                    "has_invalid_pages": bool(eligible)},
        "wear": {"min": min(wear), "max": max(wear), "delta": max(wear) - min(wear),
                 "cold_candidate": wear.index(min(wear)),
                 "needs_rebalance": max(wear) - min(wear) >= threshold},
    }


class PolicyPreview(unittest.TestCase):
    def run_case(self, blocks, pages, threshold, events, cwd):
        result = subprocess.run([str(CLI), "policy-preview", str(blocks), str(pages), str(threshold),
                                 *(f"{op}:{b}" for op, b in events)],
                                cwd=cwd, capture_output=True, text=True, timeout=10)
        self.assertEqual(result.returncode, 0, result.stderr)
        self.assertEqual(result.stderr, "")
        self.assertEqual(json.loads(result.stdout), reference(blocks, pages, threshold, events))
        return result.stdout

    def test_seeded_literal_policy_replay(self):
        with tempfile.TemporaryDirectory() as directory:
            marker = Path(directory) / "storage.flash"
            marker.write_bytes(b"do not touch")
            for seed in range(128):
                rng = random.Random(seed)
                blocks, pages, threshold = 1 + seed % 8, 1 + seed % 9, 1 + seed % 4
                cells = [[0] * pages for _ in range(blocks)]
                events = []
                for _ in range(64):
                    b = rng.randrange(blocks)
                    op = rng.choice(["program", "invalidate", "erase"])
                    if op == "program" and 0 in cells[b]:
                        cells[b][cells[b].index(0)] = 1
                    elif op == "invalidate" and 1 in cells[b]:
                        cells[b][cells[b].index(1)] = 2
                    elif op == "erase" and 1 not in cells[b] and 2 in cells[b]:
                        cells[b] = [0] * pages
                    else:
                        continue
                    events.append((op, b))
                with self.subTest(seed=seed):
                    a = self.run_case(blocks, pages, threshold, events, directory)
                    if seed % 16 == 0:
                        self.assertEqual(a, self.run_case(blocks, pages, threshold, events, directory))
            self.assertEqual(marker.read_bytes(), b"do not touch")
            self.assertEqual(list(Path(directory).iterdir()), [marker])

    def test_fixed_fallback_live_rank_and_boundary(self):
        with tempfile.TemporaryDirectory() as d:
            self.run_case(3, 2, 1, [], d)
            self.run_case(2, 2, 1, [("program", 0), ("program", 0), ("invalidate", 0)], d)
            self.run_case(2, 1, 1, [("program", 0), ("invalidate", 0), ("erase", 0)], d)
            self.run_case(64, 4096, 4096, [("program", 63)], d)
            self.run_case(1, 4096, 1, [("program", 0)] * 4096, d)
            # Greedy selects two invalid pages in block 1, but its older
            # neighbor has the higher benefit score.
            events = [("program", 0), ("invalidate", 0)]
            events += [("program", 1)] * 3 + [("invalidate", 1)] * 2
            result = json.loads(self.run_case(2, 3, 1, events, d))
            self.assertEqual(result["ranking"]["greedy"], 1)
            self.assertEqual(result["ranking"]["cost_benefit"], 0)
            help_result = subprocess.run([str(CLI), "policy-preview", "--help"], cwd=d,
                                         capture_output=True, text=True, timeout=10)
            self.assertEqual(help_result.returncode, 0)
            self.assertIn("program:B", help_result.stdout)

    def test_rejected_operations_have_no_receipt_or_io(self):
        cases = [[], ["0", "1", "1"], ["65", "1", "1"], ["1", "4097", "1"],
                 ["1", "1", "0"], ["1", "1", "4097"], ["+1", "1", "1"],
                 ["1", "1", "1", "program:1"], ["1", "1", "1", "program:-1"],
                 ["1", "1", "1", "program:0junk"], ["1", "1", "1", "program:4294967296"],
                 ["1", "1", "1", "reset:0"], ["1", "1", "1", "invalidate:0"],
                 ["1", "1", "1", "erase:0"], ["1", "1", "1", "program:0", "erase:0"],
                 ["1", "1", "1", "program:0", "program:0"],
                 ["1", "1", "1", "program:0", "invalidate:0", "program:0"],
                 ["1", "1", "1", *(["program:0"] * 4097)]]
        with tempfile.TemporaryDirectory() as d:
            marker = Path(d) / "storage.flash"
            marker.write_bytes(b"keep")
            for args in cases:
                with self.subTest(args=args[:6]):
                    r = subprocess.run([str(CLI), "policy-preview", *args], cwd=d,
                                       capture_output=True, text=True, timeout=10)
                    self.assertNotEqual(r.returncode, 0)
                    self.assertEqual(r.stdout, "")
                    self.assertIn("policy-preview:", r.stderr)
            self.assertEqual(marker.read_bytes(), b"keep")
            self.assertEqual(list(Path(d).iterdir()), [marker])


if __name__ == "__main__":
    unittest.main()
