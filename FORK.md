# Maintaining Bloodcast in this fork

Use [next](https://github.com/Seigiard/Bloodcast/tree/next) for the complete launcher.
The default branch tracks [upstream](https://github.com/ChloeVPin/Bloodcast).
For the packages and their permissions, see [the plugin guide](plugins/README.md).

## Branches

| Branch | Purpose |
| --- | --- |
| `upstream/main` | Read-only source of author changes |
| `origin/main` | Fast-forward mirror of upstream |
| `origin/next` | Full fork, CI builds and integration target for new changes |
| `series/*` | Original review snapshots and measurement evidence |
| `feature/*` | New work based on next, with PRs into next |
| `contrib/*` | One independent proposal based on the latest upstream main |

Set the pull request destination explicitly to **Seigiard/Bloodcast → next**.
GitHub may suggest the original repository when opening a PR from a fork.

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

Start a fresh branch at upstream/main. Cherry-pick only the relevant commits,
or extract a standalone patch if a change depends on other fork features.
Run the checks on that branch. Keep fork CI, local instructions and unrelated
packages out of the proposal. Record the upstream PR and landed SHA below.

When upstream accepts a change, merge the updated mirror into next first.
If upstream rewrote or squashed it, keep the author's implementation and
retain only the remaining fork behavior. Check for duplicate commands, tests
and registrations. Keep declined or pending features on next.

| Fork review | Scope | Upstream status |
| --- | --- | --- |
| [#2](https://github.com/Seigiard/Bloodcast/pull/2) | Offscreen checks | Local |
| [#3](https://github.com/Seigiard/Bloodcast/pull/3) | Catalogue ownership | Local |
| [#4](https://github.com/Seigiard/Bloodcast/pull/4) | Result row slots | Local |
| [#5](https://github.com/Seigiard/Bloodcast/pull/5) | Protocol and approvals | Local |
| [#6](https://github.com/Seigiard/Bloodcast/pull/6) | Runtime and platform operations | Local |
| [#7](https://github.com/Seigiard/Bloodcast/pull/7) | Host and settings | Local |
| [#8](https://github.com/Seigiard/Bloodcast/pull/8) | Seven optional packages | Local |
| [#9](https://github.com/Seigiard/Bloodcast/pull/9) | Performance harness | Local |

These review snapshots are already included in next. macOS 15 compatibility
landed separately in [upstream #12](https://github.com/ChloeVPin/Bloodcast/pull/12).

## Build and verification

Run `make verify` for local checks without visible test windows. See
[CONTRIBUTING.md](CONTRIBUTING.md) for compiler setup and native checks.
Run `scripts/make-app.sh` for an ad hoc signed build in `dist/Bloodcast.app`.
The fork builds with `--release --opt s`. Compare identical compiler flags
when attributing size changes to features.

The Portable workflow runs Blood, benchmark comparison tests and four Ruby
suites on Ubuntu ARM64 when a PR opens, reopens or receives commits.
Changing draft status leaves that run alone. Check runs the macOS matrix
independently for ready code PRs, including the transition to ready.
Returning a PR to draft cancels its macOS run. Both workflows run on pushes
to next. Documentation-only PRs skip Check, except for notices bundled in
the app. If enabling branch protection, require the portable job. A required
workflow excluded by a path filter can stay pending.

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
