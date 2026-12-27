# Bloodcast performance measurements

Run on a logged-in Apple silicon Mac with Metal, Python 3.9+, Git, Clang and the project's Blood compiler on PATH. Use trusted commits only. The runner builds and executes code from both revisions.

```sh
git fetch upstream main
control=$(git rev-parse upstream/main)
python3 benchmarks/run.py --rounds 8 --upstream "$control" > before.json
# After committing a change, use the same upstream revision and benchmark scripts.
python3 benchmarks/run.py --rounds 8 --upstream "$control" > after.json
python3 benchmarks/compare.py before.json after.json --max-increase-pct 10
```

Both revisions need the headless palette. For the first universal build, use
`control=8c1f663` and `--fork 22f73dc` for the preceding Apple silicon build.
The current harness can measure both with the same workload. Earlier results from
the hidden panel use a different rendering path and require a new baseline.

Set `--fork` to test another committed revision. The defaults are `upstream/main` and `HEAD`. Local edits to the app are excluded. Results go to stdout as JSON and progress goes to stderr.

## Local reference runs

Two eight-round runs on the same M1 Pro compare the integrated fork before
and after plugin management. Both use upstream `8c1f663` as the control.
The snapshots include package sizes, individual round metrics and medians.
They omit the per-cycle traces, so this comparison reports paired ratios
without pooled search percentiles.

```sh
python3 benchmarks/compare.py benchmarks/baselines/7c302c4.json benchmarks/baselines/dab35b0.json
```

With seven packages, the median time to the first frame was 120.13 ms
on the manager build and 108.85 ms on its upstream control. The earlier
fork took 107.63 ms with a 107.24 ms control. The paired launch ratio
increased by 11.87%. The runs took place at different times, so repeat
the measurement before attributing the difference to a specific change.
The universal bundle grew by 33,168 bytes between the two fork revisions.

These samples describe one machine. For a CI regression check, measure
both commits on the same runner with the same compiler, workload and
upstream control. Look at the relative median absolute deviation before
interpreting a timing difference. The integration of upstream `b4d192d`
came after these measurements.

## Workload

The runner instruments disposable Git archives and signs the apps ad hoc. It leaves the running launcher alone. An upstream build and three profiles of the same fork binary use the built-in self-check data. Each profile has a separate temporary home. The fork loads either zero packages, the two binding decorators, or those decorators plus Spotify, Windows, Currency, Password and Writing. The manager approves the shipped packages only in the temporary profiles. Bloodcast loads their catalogues and preferences. It does not execute external commands, poll the clipboard or register global shortcuts.

Each profile gets one discarded warm-up process. Each block of four rounds balances each position and each adjacent pair of profiles within a round. The default is eight measured rounds. Each measured process renders an initial frame, waits hidden, then performs 100 open/search/hide cycles with ten fixed prefixes. Metal completes rendering offscreen. The benchmark excludes focus changes, hotkey delivery, compositor delay, scanning personal apps and background plugin activity.

## Reading the JSON

- `launch_ms` measures process launch through the first completed offscreen frame, with OS caches warm. This is not a reboot or disk-cold test.
- `open_*` measures palette preparation and rendering. `search_*` measures setting a query through its rendered results. Each process reports a median and a nearest-rank p95 in milliseconds.
- `idle_cpu_pct` is user plus system CPU time over two seconds of hidden event processing, as a percentage of one core.
- `idle_mib` and `end_mib` are macOS physical footprint before and after the cycles. `growth_mib` includes caches and allocator retention. It cannot prove a leak.
- `peak_rss_mib` is maximum resident set size over the process lifetime. Its accounting differs from physical footprint.

The process waits for the sampler at both idle boundaries and after the last cycle.
`order` lists the profiles in execution order. Each entry in `cycles_ns` contains 100
open and search durations in nanoseconds. Cycle index modulo ten identifies the
prefix in `workload.py`. Include all cycles when investigating slow queries.
The comparison also reports pooled search p95 for cycles 1–20 and 21–100
separately. The first two passes over the ten prefixes include initialization
costs. Both phases remain in the full statistics and the regression budget.
Offscreen allocations contribute to the final footprint even on upstream.
Use idle memory for launcher comparisons.

The top-level medians summarize the per-process samples. A median of p95 values is not a pooled p95. Compare on the same Mac, display setup, power mode and background load. Keep the raw samples to inspect variation.

For each round, `compare.py` divides the fork value by that round’s upstream
value. It compares medians of these ratios and prints each relative median
absolute deviation (MAD). A shared slowdown cancels in the ratio. Inspect
absolute durations as well as ratios before drawing conclusions. Relative
MAD describes variation and does not establish statistical significance.
Use the same upstream commit in both runs.

The optional budget checks each fork profile's launch, median open, median search, idle footprint and peak RSS. Exit 1 means an increase above the chosen percentage. Exit 2 means invalid or incompatible input. Omit the threshold for a descriptive comparison. Choose a budget from repeated unchanged runs before gating CI. Changes in CPU model, macOS, compiler, measurement scripts or round count require a new baseline.

## Application size

Run `python3 -B benchmarks/size.py --upstream "$control" --fork HEAD` on the same Mac.
This builds both revisions from clean archives without performance instrumentation.
The JSON reports each architecture in `slice_bytes`, the complete executable
and the sum of regular file lengths in the
ad hoc signed app bundle. The bundle includes the executable. It excludes external
plugin packages, filesystem allocation overhead and download compression.

Compare matching slices when one build is universal and the other is Apple silicon only.
The complete universal executable also includes a header and alignment padding.
Both builds use the release flags from their own revision.
