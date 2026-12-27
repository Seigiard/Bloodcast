"""Public CLI checks for the benchmark regression budget."""

import json
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path


def report(scale=1, search=1, upstream="base"):
    def sample(index):
        return {
            "launch_ms": 100,
            "open_median_ms": 1,
            "search_median_ms": index,
            "idle_mib": 40,
            "peak_rss_mib": 100,
        }

    data = {
        "hardware": "Mac",
        "macos": "15",
        "blood": "test",
        "workload": "known",
        "commits": {"upstream": upstream},
        "rounds": 3,
        "samples": {
            name: [sample(scale * (search if name == "full" else 1)) for _ in range(3)]
            for name in ("upstream", "bare", "hints", "full")
        },
    }
    data["median"] = {name: rows[0] for name, rows in data["samples"].items()}
    return data


class Comparison(unittest.TestCase):
    def compare(self, current):
        with tempfile.TemporaryDirectory() as tmp:
            old, new = Path(tmp) / "old.json", Path(tmp) / "new.json"
            old.write_text(json.dumps(report()))
            new.write_text(json.dumps(current))
            return subprocess.run(
                [
                    sys.executable,
                    Path(__file__).with_name("compare.py"),
                    old,
                    new,
                    "--max-increase-pct",
                    "10",
                ],
                check=False,
                capture_output=True,
                text=True,
            )

    def test_equal_slowdown_of_control_and_candidate(self):
        result = self.compare(report(scale=2))
        self.assertEqual(result.returncode, 0, result.stderr)

    def test_only_full_search_exceeds_budget(self):
        result = self.compare(report(scale=2, search=1.2))
        self.assertEqual(result.returncode, 1, result.stderr)
        over = [
            line.split()
            for line in result.stdout.splitlines()
            if line.endswith(" OVER")
        ]
        self.assertEqual(
            [(r[0], r[1], r[-2]) for r in over],
            [("full", "search_median_ms", "+20.00%")],
        )

    def test_mismatched_upstream(self):
        result = self.compare(report(upstream="other"))
        self.assertEqual(result.returncode, 2)
        self.assertIn("upstream revision differs", result.stderr)

    def test_missing_round(self):
        current = report()
        current["samples"]["full"].pop()
        result = self.compare(current)
        self.assertEqual(result.returncode, 2)
        self.assertIn("Incomplete rounds", result.stderr)


if __name__ == "__main__":
    unittest.main()
