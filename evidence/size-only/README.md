# Isolating the build flags

Use macOS on Apple silicon with Metal, Command Line Tools, Python 3 and Blood 0.0.23 on PATH. From a clone of Seigiard/Bloodcast with the review branches fetched, run the following in a fresh directory on the evidence branch.

```sh
root=$(git rev-parse --show-toplevel)
work=$(mktemp -d)
git archive 9dc747afb6c112c5155396e79f64fde424fe9714 > "$work/base.tar"
git archive ff76a1d236b9ffbf93401f5c748acc7007faee3e > "$work/opt.tar"
cp "$root"/evidence/size-only/*.py "$work/"
cd "$work"
caffeinate -i python3 -B ab.py > results.json
```

The packaging script signs each build ad hoc and verifies the signature. The size comparison uses two unmodified archives. Bundle bytes count regular files once per path, including the executable.

For timing, the driver extracts both archives again. It applies the same offscreen workload to each. The first launch of each build warms caches and is excluded. The next 16 pairs alternate order. Each process has a fresh temporary home and performs 100 open/search cycles on fixture data. The reported medians give each process equal weight. The JSON includes every recorded pair in execution order.

Launch time includes process creation through the first offscreen frame. It does not measure a user's first launch, native window animation or indexing of real applications. Host load, thermal state and caches can affect the measurements.
