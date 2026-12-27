"""Compare two local benchmark runs, optionally enforcing a relative budget."""

import argparse
import json
import math
import statistics
from pathlib import Path

METRICS = (
    "launch_ms",
    "open_median_ms",
    "search_median_ms",
    "idle_mib",
    "peak_rss_mib",
)


def relative(report, profile, key):
    rows = report["samples"]
    count = report["rounds"]
    if count < 1 or len(rows[profile]) != count or len(rows["upstream"]) != count:
        raise ValueError(f"Incomplete rounds for {profile}")
    ratios = []
    for row, control in zip(rows[profile], rows["upstream"]):
        a, b = row[key], control[key]
        if not all(math.isfinite(x) and x > 0 for x in (a, b)):
            raise ValueError(f"Invalid {profile} or upstream {key}")
        ratios.append(a / b)
    center = statistics.median(ratios)
    mad = statistics.median(abs(x - center) for x in ratios)
    return center, 100 * mad / center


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
        if old["commits"]["upstream"] != new["commits"]["upstream"]:
            parser.error("Incompatible runs: upstream revision differs")
        print("Profile / upstream, median of paired ratios (relative MAD)")
        exceeded = False
        for profile in ("bare", "hints", "full"):
            for key in METRICS:
                (a, noise_a), (b, noise_b) = (
                    relative(report, profile, key) for report in (old, new)
                )
                delta = (b - a) * 100 / a
                failed = limit is not None and delta > limit
                exceeded |= failed
                print(
                    f"{profile:6} {key:18} {a:.4f} ({noise_a:.2f}%) -> "
                    f"{b:.4f} ({noise_b:.2f}%) {delta:+7.2f}%{' OVER' if failed else ''}"
                )
    except (OSError, ValueError, TypeError, KeyError) as exc:
        parser.error(str(exc))
    return int(exceeded)


if __name__ == "__main__":
    raise SystemExit(main())
