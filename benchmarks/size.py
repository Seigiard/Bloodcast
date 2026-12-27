"""Measure logical bytes in clean, uninstrumented ad hoc builds."""

import argparse
import json
import os
import tempfile
from pathlib import Path

from run import run


def measure(ref):
    revision = run("git", "rev-parse", "--verify", "--end-of-options", ref + "^{commit}")
    with tempfile.TemporaryDirectory(prefix="bloodcast-size-") as tmp:
        tree = Path(tmp)
        archive = tree / "source.tar"
        run("git", "archive", "-o", archive, revision)
        run("tar", "-xf", archive, cwd=tree)
        run("scripts/make-app.sh", cwd=tree, env={**os.environ, "BLOODCAST_SIGN_ID": "-"})
        app = tree / "dist/Bloodcast.app"
        executable = app / "Contents/MacOS/bloodcast"
        architectures = run("lipo", "-archs", executable).split()
        slices = {}
        for arch in architectures:
            binary = executable
            if len(architectures) > 1:
                binary = tree / f"slice-{arch}"
                run("lipo", executable, "-thin", arch, "-output", binary)
            slices[arch] = binary.stat().st_size
        return {
            "commit": revision,
            "executable_bytes": executable.stat().st_size,
            "slice_bytes": slices,
            "app_bytes": sum(
                f.stat().st_size for f in app.rglob("*") if not f.is_symlink() and f.is_file()
            ),
        }


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--upstream", default="upstream/main")
    parser.add_argument("--fork", default="HEAD")
    args = parser.parse_args()
    print(json.dumps({key: measure(ref) for key, ref in vars(args).items()}, indent=2))
