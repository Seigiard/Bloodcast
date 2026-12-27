# Architecture

See the [local plugin protocol](plugins/README.md) for commands, inline search results, live application status and example messages.

## Files

| File | Holds |
|---|---|
| `palette.blood` | `State`, `Msg`, the list layout and the pure `update` function |
| `results.blood` | What matches a query, in which order |
| `view.blood` | Drawing the palette |
| `menus.blood` | The rows of the menus macOS draws |
| `settings.blood` | The settings window's state, update function and what each page holds |
| `main.blood`, `settings_window.blood` | The two windows and the event loop |
| `actions.blood` | Carrying out actions, the clipboard, the shortcut |
| `sources.blood` | Apps, commands, snippets, settings panes, system actions |
| `clips.blood` | Clipboard history |
| `look.blood` | Files and screenshots: what is asked for, what came back, the grid |
| `updates.blood` | Asking GitHub for the latest version, and telling of a newer one |
| `plugins.blood`, `accessories.blood` | Plugin command targets, query results, visible rows and status layout |
| `plugin_host.blood` | Native service, request encoding and decoding of catalogue entries, events and query replies |
| `command_feedback.blood` | Palette feedback, selection review, progress, result state and permitted actions |
| `native/plugin_platform.h` | Platform operations available to the runtime |
| `native/transform.inc`, `native/selection.inc` | Transform lifetime and macOS selection access, respectively |
| `native/plugin_catalog.inc`, `native/plugin_runtime.m`, `native/plugin_runner.inc` | Package approval, request scheduling and child processes |
| `plugin_controls.blood`, `plugin_preferences.blood` | Settings forms, drafts, validation feedback and opt-in shortcut suggestions |
| `native/plugin_preferences.inc` | Reading and atomically saving settings for approved plugins |
| `plugins/windows/main.rb`, `native/windows.inc` | The Windows plugin computes layouts. AppKit checks the focused window, applies bounded frames and keeps restore history |
| `bindings.blood` | Aliases, and global shortcuts for what the search finds |
| `raycast.blood` | Importing Raycast's snippets and quicklinks: reading, what becomes of each, the preview |
| `undo.blood` | Writing an import, and undoing it |
| `rest.blood` | Starting anew without a window once hidden for a minute, to give memory back |
| `habits.blood` | Learned ranking and favorites |
| `files.blood` | Reading and writing `~/.bloodcast` without ever losing a file |
| `prefs.blood` | `settings.txt` and hotkey parsing |
| `search.blood` | Fuzzy matching |
| `calc.blood`, `units.blood` | Arithmetic; percentages and units |
| `native.blood`, `native/bloodcast_mac.m` | Glass, menus, right clicks, opening, running commands, pasting, clipboard marks, login item, screen lock, the request to GitHub |
| `native/files_mac.m` | Spotlight, the text in screenshots, copied images, thumbnails, Quick Look |
| `native/settings_mac.m` | The settings window, in AppKit |
| `art.blood` | Which icons a frame needs, and keeping them ready |
| `selfcheck.blood` | The live self-check |

`update` has no side effects. It records what should happen in `State`, and the loop in `main.blood`
has it done. That is what makes nearly everything testable without a window.

## Row decorations

A package without `run` can opt into a local binding hint. After approval, the native loader sends
each requested source once per catalogue. Bloodcast resolves the current binding by result key
and draws the alias after the title or the shortcut at the trailing edge. The package receives no
binding data. Reloading replaces the set of sources without changing search or shortcut registration.

Live app status follows a separate path. The runtime schedules approved decorators for visible apps
and combines their replies by app. The palette fits this status into the space left by the title,
binding hints and actions.

## Command flow

Search and shortcuts share catalogue keys and activation rules. A numeric argument belongs to the action.
The key used for favorites, bindings and usage stays the same. The event loop drains global shortcuts in
order so each action can complete its dispatch before the next takes its place.

The plugin adapter translates the native wire format into Blood values. The palette decides how to present
them. Explicit failures can summon the palette. Background decoration failures leave focus alone. Only a
host permission failure can offer a link to Accessibility settings. A plugin message cannot request it.

`command_feedback.blood` owns the footer and pending notices. A requested result takes precedence
over a deferred launch failure. Opening the palette consumes one notice. A text preview leaves
pending notices alone. The queue holds up to 16 distinct notices. At capacity, a new explicit
request displaces the last notice and a new background error is dropped.

The native adapter distinguishes unknown commands, busy plugins, changed or disabled packages,
and invalid arguments. A process that exits unsuccessfully reports its numeric exit code. The
runner discards stderr and ignores stdout on failure because either stream may contain private data.

An external process replies to one JSON v1 request. The runtime validates its request ID and result kind.
Search uses request identity even when a query returns to the same spelling. A text transform owns a
cancellable session. Closing the result or editing the search retires that session. Replacement rechecks
the original selection. The macOS adapter owns the window and field references and copies secrets
directly to the pasteboard. Neither references nor passwords belong in the palette state.

Run `tests/plugins/run.sh` with Blood on PATH. It checks direct service dependencies using the Blood
compiler and checks the native runtime's transitive imports using Clang. It exercises both permitted
and rejected dependencies. The manager tests compare the host windows before and after plugin
operations. The runner tests cover process limits, cancellation and safe exit diagnostics.
These checks cover application code. Installed executables still run as
the local user.


The window is layered, bottom to top: panel `NSGlassEffectView`, dark scrim, the Metal view with the
rows, one `NSGlassEffectView` for each control and the open menu, then Blood's overlay Metal view with
their labels. That order lets rows slide under real glass.

The selection follows the pointer, so no row has a hover colour. What acts on a row sits on that row, and
everything around the controls swallows clicks, so that a near miss opens nothing.

Colour alphas in `view.blood` look tiny because Blood blends in linear light. Judge them on screen, not
by their numbers.

## Releasing

Raise `version` in `package.blood`, add that version to `CHANGELOG.md`, and push a tag such as `v0.1.1`.
`.github/workflows/release.yml` then tests and builds it, records which commit the zip came from, and drafts
a release with the changelog section as its text. Nothing is public until you publish the draft.
After that, put the new `version` and the zip's `sha256` in `Casks/bloodcast.rb` in
[homebrew-tap](https://github.com/ChloeVPin/homebrew-tap), or Homebrew keeps installing the old version.

Actions are pinned to commits, and Blood to a checksum in `scripts/get-blood.sh`.

## Icons

Interface icons come from [iconmcp.com](https://iconmcp.com) and are bundled in `native/icons.inc`. To
use another one, add its name to `scripts/fetch-icons.py` and run it. `folder`, `image` and `book` are our own.

`native/bloodcast_mac.m` draws every icon at its exact pixel size, and `art.blood` uploads it as an
image. Keep icons on whole points: on a 1x display anything else blurs. Don't use Blood's `v.icon`; it
scales app icons from 64 pixels in one rough step.

The app icon is `assets/Bloodcast.icon`, an Icon Composer document. After changing it, run
`scripts/make-icon.sh`, which needs [Macbuild](https://github.com/ChloeVPin/Macbuild) but not an installed
Xcode. The results are kept in `assets`, so building the app needs neither.
