"""Compare two local benchmark runs, optionally enforcing a relative budget."""

import argparse
import json
import math
from pathlib import Path

METRICS = (
    "launch_ms",
    "open_median_ms",
    "search_median_ms",
    "idle_mib",
    "peak_rss_mib",
)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("baseline", type=Path)
    parser.add_argument("current", type=Path)
    parser.add_argument("--max-increase-pct", type=float)
    args = parser.parse_args()
    limit = args.max_increase_pct
    if limit is not None and (not math.isfinite(limit) or limit < 0):
        parser.error("The budget must be a nonnegative finite percentage")
    try:
        old, new = (json.loads(p.read_text()) for p in (args.baseline, args.current))
        for key in ("hardware", "macos", "blood", "workload", "rounds"):
            if old[key] != new[key]:
                parser.error(f"Incompatible runs: {key} differs")
        exceeded = False
        for profile in ("bare", "hints", "full"):
            for key in METRICS:
                a, b = (report["median"][profile][key] for report in (old, new))
                if not all(math.isfinite(x) and x > 0 for x in (a, b)):
                    parser.error(f"Invalid {profile} {key}")
                delta = (b - a) * 100 / a
                failed = limit is not None and delta > limit
                exceeded |= failed
                print(
                    f"{profile:6} {key:18} {a:9.3f} -> {b:9.3f} {delta:+7.2f}%{' OVER' if failed else ''}"
                )
    except (OSError, ValueError, TypeError, KeyError) as exc:
        parser.error(str(exc))
    return int(exceeded)


if __name__ == "__main__":
    raise SystemExit(main())
