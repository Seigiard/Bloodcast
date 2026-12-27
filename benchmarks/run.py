"""Build two pinned revisions, then interleave isolated Bloodcast profiles."""

import argparse
import hashlib
import json
import os
import platform
import statistics
import subprocess
import sys
import tempfile
from pathlib import Path

HERE = Path(__file__).resolve().parent
ROOT = HERE.parent
PROFILES = ("upstream", "bare", "hints", "full")
HINTS = {"aliases": "alias", "shortcuts": "shortcut"}
FULL = {
    **HINTS,
    "currency": "convert",
    "password": "--secret",
    "spotify": "track",
    "windows": "--window",
    "writing": "--selection",
}


def run(*args, cwd=ROOT, env=None):
    return subprocess.run(
        args, check=True, cwd=cwd, env=env, stdout=subprocess.PIPE, text=True
    ).stdout.strip()


def build(parent, name, revision):
    print(f"Building {name} {revision[:10]}", file=sys.stderr, flush=True)
    tree = parent / name
    tree.mkdir()
    archive = parent / f"{name}.tar"
    run("git", "archive", "-o", archive, revision)
    run("tar", "-xf", archive, cwd=tree)
    run(sys.executable, HERE / "workload.py", cwd=tree)
    run("scripts/make-app.sh", cwd=tree, env={**os.environ, "BLOODCAST_SIGN_ID": "-"})
    return tree / "dist/Bloodcast.app/Contents/MacOS/bloodcast"


def prepare(parent, profile, manager):
    home = parent / f"home-{profile}"
    home.mkdir()
    env = {
        **os.environ,
        "HOME": str(home),
        "CFFIXED_USER_HOME": str(home),
        "BLOODCAST_HEADLESS": "1",
        "BLOODCAST_VERIFY_DIR": str(home),
        "BC_PROFILE": profile,
    }
    plugins = {"full": FULL, "hints": HINTS}.get(profile, {})
    for name, entry in plugins.items():
        package = parent / "fork" / "plugins" / name
        info = run(manager, "install", package, env=env)
        (digest,) = [
            line.split()[1] for line in info.splitlines() if line.startswith("Digest: ")
        ]
        run(manager, "enable", name, digest, entry, env=env)
    actual = run(manager, "list", env=env).splitlines()
    expected = sorted(f"{key}\tenabled {value}" for key, value in plugins.items())
    if actual != expected:
        raise RuntimeError(f"Unexpected {profile} catalogue: {actual}")
    return env


def benchmark(args, parent):
    commits = {
        name: run("git", "rev-parse", "--verify", "--end-of-options", ref + "^{commit}")
        for name, ref in [("upstream", args.upstream), ("fork", args.fork)]
    }
    binaries = {name: build(parent, name, rev) for name, rev in commits.items()}
    manager = parent / "plugin"
    run(
        "clang",
        "-fobjc-arc",
        "-framework",
        "Foundation",
        "scripts/plugin.m",
        "-o",
        manager,
        cwd=parent / "fork",
    )
    envs = {name: prepare(parent, name, manager) for name in PROFILES}
    samples = {name: [] for name in PROFILES}
    # A Williams design balances both position and the preceding profile.
    orders = [
        [PROFILES[(i + offset) % 4] for offset in (0, 1, 3, 2)]
        for i in range(4)
    ]
    cycles = {name: [] for name in PROFILES}
    for i in range(-1, args.rounds):
        for name in orders[i % 4]:
            binary = binaries["upstream" if name == "upstream" else "fork"]
            sample = json.loads(
                run(sys.executable, HERE / "measure.py", binary, env=envs[name])
            )
            raw = sample.pop("cycles_ns")
            print(i + 1, name, sample, file=sys.stderr, flush=True)
            if i >= 0:
                samples[name].append(sample)
                cycles[name].append(raw)
    return {
        "commits": commits,
        "workload": hashlib.sha256(
            b"".join(
                (HERE / f).read_bytes() for f in ("run.py", "workload.py", "measure.py")
            )
        ).hexdigest(),
        "hardware": run("sysctl", "-n", "machdep.cpu.brand_string"),
        "macos": platform.mac_ver()[0],
        "blood": run("blood", "--version"),
        "rounds": args.rounds,
        "median": {
            name: {key: statistics.median(row[key] for row in rows) for key in rows[0]}
            for name, rows in samples.items()
        },
        "samples": samples,
        "cycles_ns": cycles,
        "order": [orders[i % 4] for i in range(args.rounds)],
    }


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--upstream", default="upstream/main")
    parser.add_argument("--fork", default="HEAD")
    parser.add_argument("--rounds", type=int, default=8)
    args = parser.parse_args()
    if args.rounds < 1:
        parser.error("--rounds must be positive")
    with tempfile.TemporaryDirectory(prefix="bloodcast-bench-") as tmp:
        print(json.dumps(benchmark(args, Path(tmp)), indent=2, allow_nan=False))


if __name__ == "__main__":
    main()
