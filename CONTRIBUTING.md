# Contributing

Bug reports and pull requests are welcome. For a new feature, please open an issue first.

## While working

`make verify` runs the checks, the tests and the palette without opening a window, so you can keep typing
elsewhere. `make test-ui` runs the palette alone. Its pictures go to `dist/`.

Settings, Quick Look, the menus and the glass need real windows: `make test-native` runs the live
self-check below.

In this fork, `make test` also checks plugin approvals, settings, commands, window geometry
and the benchmark comparison tool. See [benchmarks](benchmarks/README.md) to compare launch,
palette rendering, search and memory across upstream and three plugin profiles.

## Before you send a change

```sh
blood pkg fetch
blood check
blood lint
blood test
./scripts/make-app.sh
mkdir -p /tmp/bc && BLOODCAST_VERIFY_DIR=/tmp/bc dist/Bloodcast.app/Contents/MacOS/bloodcast
```

The last line is the live self-check. It opens the real windows, posts its own key, click, wheel, hotkey
and focus events, prints PASS or FAIL for each, and exits 1 when one fails or it is cut short. It works on
made-up data: it opens and runs nothing, never goes online, and leaves your files, clipboard and shortcut
alone. Don't type during the half minute it takes.
The files ending in `-window.png` show the windows with their glass.

On Linux, `.github/workflows/portable.yml` names what the build needs, and `./scripts/make-linux.sh` takes the place of
`make-app.sh`. The self-check runs without windows there: put `BLOODCAST_HEADLESS=1` before it.

New behaviour needs a test. Anything that ends a session or destroys data must ask first, with Cancel
selected.

## Clean-room rule

Tinycast is AGPL-3.0. Do not copy its code, text or assets into Bloodcast.

How the code fits together, and how to add an icon, is in [the architecture notes](docs/architecture.md).
