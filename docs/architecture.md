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
| `sources.blood` | Commands and snippets, and what the system has to open |
| `sources_mac.blood`, `sources_linux.blood` | Apps, settings panes and system actions of each |
| `windows.blood` | Where each window command puts a window, and the list of open windows |
| `system.blood`, `system_linux.blood` | Volume, media keys and all apps at once; what does the rest on each Linux desktop |
| `platform.blood` | Which system this is, and the words that differ |
| `clips.blood` | Clipboard history |
| `placeholders.blood` | What `{date}` and the like stand for, and filling them in |
| `asking.blood` | The questions that a snippet, link or command asks before it is used |
| `bookmarks.blood` | Reading the bookmark files of web browsers, Firefox's packed ones too |
| `projects.blood` | What the code editors on this computer had open last, from their own files |
| `examples.blood` | What You Can Type: the examples, and which ones this computer can do |
| `filing.blood` | Renaming, moving and copying files |
| `notes.blood` | Quick Notes: what asks for one, its file, and the boxes in it |
| `meaning.blood` | What a word means, from the entries of macOS or WordNet |
| `ssh.blood` | The servers named in `~/.ssh/config` |
| `order.blood` | The order of favorites and pinned copies, and what is hidden from the search |
| `processes.blood` | What runs, grouped by app, with what each takes, and stopping it |
| `recast.blood` | Paste As: other letters, lines, JSON, encodings and colours |
| `made.blood` | What is made up on request: passwords, identifiers, random numbers, dice and coins |
| `shell.blood`, `printed.blood` | Commands typed after a `>`; what a command prints, line by line, while it runs |
| `apple.blood` | Shortcuts of the Shortcuts app on a Mac: listing and running them |
| `look.blood` | Files and screenshots: what is asked for, what came back, the grid |
| `walk.blood` | Going through folders by typing a path |
| `emoji.blood`, `emoji_data.blood` | Emoji and symbols: the grid, the search, skin tones, and the list that `scripts/fetch-emoji.py` writes |
| `menusearch.blood`, `native/mac/menusearch.m` | The menus of the app in front: reading them, finding an item, choosing it |
| `updates.blood` | Asking GitHub for the latest version, and telling of a newer one |
| `plugins.blood`, `accessories.blood` | Plugin command targets, query results, visible rows and live status by key |
| `row_slots.blood` | Alias, shortcut, menu keys and status shared by drawing and speech |
| `plugin_host.blood` | Native service, request encoding and decoding of catalogue entries, events and query replies |
| `command_feedback.blood` | Palette feedback, selection review, progress, result state and permitted actions |
| `native/plugin_platform.h` | Platform operations available to the runtime |
| `native/transform.inc`, `native/selection.inc` | Transform lifetime and macOS selection access, respectively |
| `native/plugin_catalog.inc`, `native/plugin_runtime.m`, `native/plugin_runner.inc` | Package approval, request scheduling and child processes |
| `plugin_controls.blood`, `plugin_preferences.blood` | Settings forms, drafts, validation feedback and opt-in shortcut suggestions |
| `native/plugin_preferences.inc` | Reading and atomically saving settings for approved plugins |
| `native/windows.inc` | Validates and applies window requests from external plugins. Built-in layouts use `windows.blood`. |
| `bindings.blood` | Aliases, and global shortcuts for what the search finds |
| `past.blood` | The searches before, which Up brings back |
| `links.blood` | `bloodcast://` links, and the same words after `bloodcast` in a terminal on Linux |
| `scripts.blood` | The user's scripts: the comments at their top, asking, running them |
| `raycast.blood` | Importing Raycast's snippets and quicklinks: reading, what becomes of each, the preview |
| `undo.blood` | Writing an import, and undoing it |
| `rest.blood` | Starting anew without a window once hidden for a minute, to give memory back |
| `habits.blood` | Learned ranking and favorites |
| `files.blood` | Reading and writing the user's own folder without ever losing a file |
| `prefs.blood` | `settings.txt` and hotkey parsing |
| `search.blood` | Fuzzy matching |
| `units.blood` | Units, and which part of the calculator answers a query |
| `calc.blood`, `tips.blood`, `bases.blood` | Arithmetic; percentages, tips and bills; hex, binary and the like |
| `dates.blood`, `zones.blood`, `zone_rules.blood` | Days and times; time zones; their rules, which `scripts/make-zones.py` writes |
| `currency.blood` | Currencies: reading a question, getting the rates once a day, keeping them |
| `words.blood` | Reading a question word by word, for these |
| `native.blood`, `native/mac/bloodcast_mac.m` | Glass, menus, right clicks, opening, running commands, pasting, clipboard marks, login item, screen lock, the request to GitHub |
| `native/mac/windows.m`, `native/mac/system.m` | Windows of other apps, through Accessibility; volume, media keys, hiding and quitting |
| `native/linux/windows.c` and its `_x11`, `_ipc`, `_kwin` | The same on X11, on Sway, i3 and Hyprland, and on KDE |
| `native/mac/files_mac.m` | Spotlight, the text in screenshots, copied images, thumbnails, Quick Look |
| `native/mac/emoji.m` | Drawing emoji, and which ones this macOS has |
| `native/mac/settings_mac.m` | The settings window, in AppKit |
| `art.blood` | Which icons a frame needs, and keeping them ready |
| `timers.blood`, `watch.blood` | Timers: reading a question, their rows, ringing, handing them over; the stopwatch |
| `selfcheck.blood` | The live self-check |

`native.blood` lists everything Bloodcast asks of the system. `native/mac` answers it on a Mac, and
`native/linux` on Linux, for X11 and Wayland. Shared code never says "Mac": where words differ it uses `s.os.pick`.

`update` has no side effects. It records what should happen in `State`, and the loop in `main.blood`
has it done. That is what makes nearly everything testable without a window.

## Row decorations

A package without `run` can opt into a local binding hint. After approval, the native loader sends
each requested source once per catalogue. Bloodcast resolves the current binding by result key
and draws the alias after the title or the shortcut at the trailing edge. The package receives no
binding data. Reloading replaces the set of sources without changing search or shortcut registration.

A result source can include status in `ResultItem.accessories`. This data lasts until the
next rebuild. Live replies from approved plugins instead stay in `State.accessories`,
keyed by application. Searching again can replace a result without losing the current track.
A status event replaces only the live data for its key. An empty event clears that data.
Reloading the catalogue clears all live status.

`row_slots` combines both sources in descending priority order and resolves current bindings
and application menu keys. Full-width rows reserve space for actions, shortcuts and the alias.
Status items can use up to half of the remaining width. Text can shorten. A badge, counter
or icon must fit whole. Only the local copy changes during fitting, so the selection
announcement can still read the complete status. Grid tiles and split previews keep their
own layouts.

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

Raise `version` in `package.blood`, add that version to `CHANGELOG.md`, and start
`.github/workflows/release.yml` on `main`. It tests, builds and runs the app on macOS and Linux, records which
commit each download came from, and drafts a release. Nothing is public until you publish the draft. The
[Homebrew tap](https://github.com/ChloeVPin/homebrew-tap) follows within about an hour.

Now and then, run `scripts/make-zones.py` on a system with current time zone data: countries change their rules.

Actions are pinned to commits, and Blood to a checksum in `scripts/get-blood.sh`.

## Icons

Interface icons come from [iconmcp.com](https://iconmcp.com) and are bundled in `native/icons.inc`. To
use another one, add its name to `scripts/fetch-icons.py` and run it. `folder`, `image`, `book` and `smile` are our own.

`native/mac/bloodcast_mac.m` draws every icon at its exact pixel size, and `art.blood` uploads it as an
image. Keep icons on whole points: on a 1x display anything else blurs. Don't use Blood's `v.icon`; it
scales app icons from 64 pixels in one rough step.

The app icon is `assets/Bloodcast.icon`, an Icon Composer document. After changing it, run
`scripts/make-icon.sh`, which needs [Macbuild](https://github.com/ChloeVPin/Macbuild) but not an installed
Xcode. The results are kept in `assets`, so building the app needs neither.
