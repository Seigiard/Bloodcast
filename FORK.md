# Maintaining Bloodcast in this fork

Use [next](https://github.com/Seigiard/Bloodcast/tree/next) for the complete launcher.
The default branch tracks [upstream](https://github.com/ChloeVPin/Bloodcast).
For the packages and their permissions, see [the plugin guide](plugins/README.md).

## Branches

| Branch | Purpose |
| --- | --- |
| `upstream/main` | Read-only source of author changes |
| `origin/main` | Fast-forward mirror of upstream |
| `origin/next` | Complete working build and fork CI |
| `series/upstream` | Fixed upstream base for the original review series |
| `series/*` | Review snapshots and measurement evidence |
| `feature/*` | Integration work based on next |
| `contrib/*` | Standalone proposals based on the latest upstream main |

## Keep review and integration separate

**Leave demonstration PRs open.** Use them to discuss one improvement at a time.
Integrate the code into `next` separately. Merging or retargeting the demonstration
PR would remove the independent comparison.

1. Choose a fixed base in the fork. Reuse `series/upstream` for changes based on
   `9dc747a`. For a newer base, pin the upstream commit in a new branch such as
   `series/base-<sha>`. For a dependent change, use its prerequisite review branch.
2. Open the demonstration PR from `series/<change>` to that base, with both
   branches in `Seigiard/Bloodcast`. Check that the diff shows only the intended
   change. Keep the base fixed and the review branches available.
3. For the working build, start a separate `feature/<change>` branch from
   `origin/next`. Cherry-pick the relevant commits or adapt them to the fork.
   Verify the result, then merge the integration PR into `next`. If the code is
   already in `next`, link the existing integration and skip this step.
4. Record the demonstration and integration links below. Confirm the
   demonstration PR remains open after integration.

For example, [#11](https://github.com/Seigiard/Bloodcast/pull/11) shows Linux CI
against the author's code. [#10](https://github.com/Seigiard/Bloodcast/pull/10)
integrated the fork version, including its extra plugin tests.

## Update the fork

The daily T3 job runs `scripts/sync-fork` from the local next checkout.
GitHub scheduled workflows use the default branch, which stays identical to upstream.
The script fetches both remotes without switching branches. It stops on divergence,
unexpected remote URLs or changes under `.github/workflows`. Review those changes
before manually advancing the mirror. Local branches stay in place.

If the script reports `Integration required`, the job opens or reuses one PR
from `Seigiard:main` into `Seigiard:next`. Review the diff, run `make verify` and
merge with a merge commit to retain ancestry. Never squash these sync PRs.
For conflicts, branch from next, merge origin/main there, resolve and submit
that branch into next. Keep conflict resolution off main.

## Propose a change upstream

Discuss the change in an upstream issue first. Link the demonstration PR.
Wait for the maintainer’s response before opening an upstream PR.

Start a fresh `contrib/<change>` branch at upstream/main. Cherry-pick only the relevant commits,
or extract a standalone patch if a change depends on other fork features.
Run the checks on that branch. Keep fork CI, local instructions and unrelated
packages out of the proposal. Record the upstream PR and landed SHA below.

When upstream accepts a change, merge the updated mirror into next first.
If upstream rewrote or squashed it, keep the author's implementation and
retain only the remaining fork behavior. Check for duplicate commands, tests
and registrations. Keep declined or pending features on next.

| Fork review | Scope | Upstream status |
| --- | --- | --- |
| [#2](https://github.com/Seigiard/Bloodcast/pull/2) | Offscreen checks, integrated in [2e1dacc](https://github.com/Seigiard/Bloodcast/commit/2e1dacc) | [PR #16](https://github.com/ChloeVPin/Bloodcast/pull/16) |
| [#3](https://github.com/Seigiard/Bloodcast/pull/3) | Catalogue ownership | Local |
| [#4](https://github.com/Seigiard/Bloodcast/pull/4) | Superseded by #28. Keep `series/slots` as the base for #5. | Historical |
| [#28](https://github.com/Seigiard/Bloodcast/pull/28) | Shared result slots, [plugin integration](https://github.com/Seigiard/Bloodcast/commit/4e4f225) | [Issue #23](https://github.com/ChloeVPin/Bloodcast/issues/23) |
| [#31](https://github.com/Seigiard/Bloodcast/pull/31) | Status slots on upstream keycaps and manual inline scripts, [fork integration](https://github.com/Seigiard/Bloodcast/commit/7d8873f) | [Issue #25](https://github.com/ChloeVPin/Bloodcast/issues/25) |
| [#5](https://github.com/Seigiard/Bloodcast/pull/5) | Protocol and approvals | Local |
| [#6](https://github.com/Seigiard/Bloodcast/pull/6) | Runtime and platform operations | Local |
| [#7](https://github.com/Seigiard/Bloodcast/pull/7) | Host and settings | Local |
| [#8](https://github.com/Seigiard/Bloodcast/pull/8) | Seven optional packages | Local |
| [#9](https://github.com/Seigiard/Bloodcast/pull/9) | Performance harness | Local |
| [#11](https://github.com/Seigiard/Bloodcast/pull/11) | Linux CI, integrated via [#10](https://github.com/Seigiard/Bloodcast/pull/10) | [Issue #14](https://github.com/ChloeVPin/Bloodcast/issues/14) |
| [#12](https://github.com/Seigiard/Bloodcast/pull/12) | Packaging flags, integrated in [b21b871](https://github.com/Seigiard/Bloodcast/commit/b21b871) | [PR #15](https://github.com/ChloeVPin/Bloodcast/pull/15) |
| [#13](https://github.com/Seigiard/Bloodcast/pull/13) | CI size summary against the PR base, integrated via [#14](https://github.com/Seigiard/Bloodcast/pull/14) | [PR #17](https://github.com/ChloeVPin/Bloodcast/pull/17) |

Upstream accepted the offscreen tests (dda990d), size flags (f761873) and
size report (8854a66). It also adopted Linux CI (a9e32a4, 790804c, 7c19d4d).
The original review branches stay open as historical comparisons.

The working build in `next` includes all the improvements above. macOS 15 compatibility
landed separately in [upstream #12](https://github.com/ChloeVPin/Bloodcast/pull/12).

The [window cycling example](https://github.com/Seigiard/Bloodcast/pull/24)
shows the built-in layout change on the fixed upstream base `ddbc93c`.
The working branch also maps former Windows package bindings to built-in commands.

The [built-in currency converter](https://github.com/Seigiard/Bloodcast/pull/26)
uses Frankfurter and ranks destinations by past use. It replaces the Currency
package. See [migration instructions](plugins/README.md#moving-from-the-currency-plugin).

## Plugin manager integration

The [upstream sync and row slots](https://github.com/Seigiard/Bloodcast/pull/15)
preserve the review series above. Follow the working implementation in these PRs.

- [Inventory and approval](https://github.com/Seigiard/Bloodcast/pull/16) lets the CLI and launcher share package state.
- [Command switches](https://github.com/Seigiard/Bloodcast/pull/17) preserve bindings for paused commands.
- [Native Settings](https://github.com/Seigiard/Bloodcast/pull/18) lists packages and searches commands, aliases and fields.

## Build and verification

On macOS, run `make verify` for local checks without visible test windows. See
[CONTRIBUTING.md](CONTRIBUTING.md) for compiler setup and native checks.
Run `scripts/make-app.sh` for an ad hoc signed build in `dist/Bloodcast.app`.
The macOS build includes both arm64 and x86_64.
The fork builds with `--release --opt s`. Compare identical compiler flags
when attributing size changes to features.

The Portable workflow runs on Ubuntu ARM64 and x86_64 when a PR opens,
reopens or receives commits. Each job tests Blood, the benchmark comparison
and three portable Ruby suites, packages the Linux app and runs its offscreen
self-check. The Linux app uses built-in commands only. The plugin host requires macOS.
Changing draft status leaves that run alone. Check runs the macOS matrix
independently for ready code PRs, including the transition to ready.
Returning a PR to draft cancels its macOS run. Both workflows run on pushes
to next. Documentation-only PRs skip Check, except for notices bundled in
the app. If enabling branch protection, require the portable job. A required
workflow excluded by a path filter can stay pending.

The macOS 26 job reports executable and bundle bytes in its Actions summary.
PR jobs also build the exact base commit on the same runner and show the
difference. Size increases alone do not fail the job.

Pushes to next run checks on macOS 15 and 26. The macOS 26 job uploads
`Bloodcast-next` for download. It also measures uninstrumented bundle sizes
on pushes and pull requests into next. With Metal it runs offscreen UI checks
and benchmarks the previous and candidate revisions against one upstream
control. Inspect the `fork-measurements` artifact for raw samples.

The optional Actions variable `BLOODCAST_MAX_INCREASE_PCT` enables a relative
budget. Leave it unset until repeated unchanged builds establish noise on
the target hardware. Hosted runners may lack Metal. Use the
[benchmark guide](benchmarks/README.md) for local runs and inspect
[the original measurements](https://github.com/Seigiard/Bloodcast/tree/bc80105/evidence).

## Choose a command type

Use Script Commands for a file the user runs on demand. Bloodcast already
handles search, arguments, confirmation and process output. Inline output
belongs to that script's row. Searching does not execute the script.

Use a plugin when a command needs an approved host action such as replacing
selected text, writing a secret to the clipboard, or decorating another
application's row. For example, Spotify updates the Spotify app row without
requiring the user to run a script first. Both paths give the palette data
for the same status slots. The palette owns rendering and VoiceOver.
