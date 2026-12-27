# Contributing

Bug reports and pull requests are welcome. For a new feature, please open an issue first.

## Before you send a change

Run `make verify` on macOS with the Command Line Tools. Make looks for Blood on PATH and
then in `~/Library/Caches/Bloodcast/blood-0.0.23`. For a temporary compiler, run

```sh
compiler=$(./scripts/get-blood.sh "$(mktemp -d)") && export PATH="$compiler:$PATH"
```

The default target runs `make check`
(type checking and lint), `make test` (Blood, plugin and native geometry tests) and `make test-ui`.
The UI test builds your working sources in a temporary directory. It leaves the installed app and
`dist/Bloodcast.app` alone. No commit, VM or GitHub push is needed.

### UI checks

- `make test-ui` (also `make screenshots`) uses offscreen Metal for both the palette and Settings.
  It posts events into Blood UI's queues and saves 25 Retina PNGs in the printed directory under
  `dist/`. The verifier samples frontmost app and visible windows every 50 ms. It rejects missing,
  blank, incorrectly sized and unexpectedly repeated consecutive frames. It does not compare
  screenshots with golden images.
- `make test-native` explicitly opens windows and takes focus. Run it on an available desktop
  when checking AppKit, the Dock, menu bar, native menu wake-up, right-click delivery or glass.
  Keep the desktop unlocked and avoid typing while it runs. The files ending in `-window.png`
  include the macOS window appearance.

Both modes use the same test data and scenarios in `selfcheck.blood`. The headless run sets
`BLOODCAST_VERIFY_DIR` and `BLOODCAST_HEADLESS=1`. Its 67 checks include 42 behavior checks and
25 captures. It injects menu choices and context actions after the AppKit boundary. The 72 native
checks include three additional system assertions and two additional frame captures. Neither mode
registers real global hotkeys or executes the selected commands.

New behaviour needs a test. Anything that ends a session or destroys data must ask first, with Cancel
selected.

## Local performance comparison

See [benchmarks](benchmarks/README.md) to compare launch, palette rendering, search and memory
across upstream and three plugin profiles. Use a logged-in Mac and committed revisions.

## Clean-room rule

Tinycast is AGPL-3.0. Do not copy its code, text or assets into Bloodcast.

How the code fits together, and how to add an icon, is in [the architecture notes](docs/architecture.md).
