# Bloodcast plugins

**Local protocol 1.** This fork runs commands, shows bindings on search results, displays status on existing app rows and returns copyable results for matching queries. See the [query example](examples/currency.json).

See the [plugin guide](../../plugins/README.md) for installation and use. The manager is a local command-line tool. It uses the Xcode command line tools to compile the same package reader as the launcher. Settings → Shortcuts edits aliases and hotkeys for enabled commands. Settings → Plugins shows the preferences declared by enabled plugins.

## Protocol examples

The table illustrates the historical example manifests. The [current Spotify commands](../../plugins/README.md#spotify) use inline scripts.

| User action | What runs | What changes |
| --- | --- | --- |
| Type `sp` after accepting the alias | Local search only | Play or Pause comes first. |
| Press Return or its registered hotkey | Spotify receives one `invoke` | Playback changes once. Refresh the track if visible. |
| Scroll Spotify into view | A `decorate` request when due | The existing app row shows the track. Opening Spotify works as before. |
| Type `200 uah in eur` | A `query` after the complete pattern matches | Show a quote inline. Return copies the amount. |
| Close the launcher | Cancel reads and stop polling | An explicit command already dispatched can finish. |

Keep `commands.tsv` for one-shot scripts. A script needs no JSON to run a fixed command. Use a plugin when Bloodcast needs structured output. An executable can be a compiled Blood program or a script with a locally available interpreter. TypeScript needs a runtime such as Bun or a compiled JS entry point. Bloodcast bundles none of these runtimes.

## A plugin on disk

The installer copies a directory under `~/.bloodcast/plugins/<id>/`. Every package includes `plugin.json`. Binding hints need only this file. Other packages declare a program in `run`. See the [Spotify manifest](examples/spotify.json) and [currency manifest](examples/currency.json). These illustrate the format. They do not include executables.

Read manifests on startup and Cmd+R, before resolving bindings. Discovery never runs code. Use the implemented subset of the [manifest schema](manifest.schema.json) and reject duplicate JSON keys, mismatched directory names, duplicate plugin IDs or entry IDs, blank titles, TTL shorter than interval and paths escaping the plugin directory. Use a fixed absolute interpreter or a relative executable beginning with `./`. Resolve relative files against the plugin root. Reject symlinks in the plugin tree. Keep mutable settings, cache and credentials outside that tree.

Set the optional manifest field `iconBundle` to an app bundle identifier such as `com.spotify.client`. Bloodcast looks up the installed app on load and uses its icon for all commands. Missing apps and plugins without this field use the terminal symbol. The lookup works even when the app is closed and automatic status updates are off.

A package is flat. It can contain up to 32 regular files totaling at most 1 MiB. File names use ASCII letters, digits, underscores, dots and hyphens. A leading dot is invalid. The folder name must match the manifest ID. Each request runs from that folder. Store writes under `BLOODCAST_PLUGIN_DATA` in `~/.bloodcast/plugin-data/<id>/`.

The app and `scripts/plugin list` read the same installed packages. A package can be invalid, changed, disabled (no approval), paused, or enabled. The CLI commands `pause ID` and `resume ID` only change a marker in `~/.bloodcast/paused-plugins/`. They require a matching approval. Replacing an approval preserves any pause.

Use `scripts/plugin pause plugin:spotify:next` to hide one command, then press **Cmd+R**. Use the same key with `resume` to restore it. A paused command keeps its entry in `bindings.tsv` but releases its shortcut and alias. The runtime excludes it from direct invocation and shortcut suggestions. Package changes still require approval.

The manager stores approvals in `~/.bloodcast/approved-plugins/<id>`. The first token identifies the reviewed files by a SHA-256 digest. Additional tokens opt into specific queries or decorators. Repeating enable replaces the set of permitted decorators. Disable removes the approval and leaves the package and its data intact. Bloodcast checks approval at reload and again before launch. The digest covers package files only. External interpreters, installed libraries and data files remain outside that check. A local user can change files between verification and launch.

Keep a local enable list keyed by plugin ID and reviewed directory digest. Show the executable, requested automatic triggers and target apps before enabling. Require separate opt-in for automatic queries and decorators. Disable changed code until reviewed again. Allow the user to disable an individual trigger. On reload retire old registrations, data and jobs before publishing the replacement catalogue. An invalid plugin gets a diagnostic and cannot disable unrelated plugins.

## Binding decorators

A manifest without `run` contains exactly `protocol`, `id` and `decorators`. Declare 1–8 entries with distinct IDs. The [aliases](../../plugins/aliases/plugin.json) and [shortcuts](../../plugins/shortcuts/plugin.json) packages can be enabled separately. A single package can also declare both entries.

```json
{
  "protocol": 1,
  "id": "hints",
  "decorators": [
    {"id": "alias", "target": "*", "source": "binding.alias", "position": "afterTitle", "type": "badge"},
    {"id": "shortcut", "target": "*", "source": "binding.shortcut", "position": "trailing", "type": "keycaps"}
  ]
}
```

These are the only supported combinations of target, source, position and type. The wildcard matches search rows with an assigned binding, including commands from other plugins. Bloodcast shows the first alias and the first active shortcut for a row. Several approved entries for one source produce a single hint. Bloodcast lays out the hints alongside any live app status. It never sends bindings to a process or issues a `decorate` request for these entries.

The palette shows both hints by default. A paused package can hide the entries that the user approved. For example, pausing a package approved with `scripts/plugin enable hints <digest> alias` hides the alias and keeps the shortcut visible. Resuming the package or revoking approval restores the default. Press **Cmd+R** to reload after CLI changes.

## Command presentation

For ordinary commands, the optional `presentation` field controls what happens after confirmation and dispatch.

- `silent` (default) hides the palette immediately. Bloodcast ignores successful notices, including any `done.message`.
- `result` keeps the palette open and shows the returned message. A result from a global shortcut opens the palette.

An explicit failure in either mode brings the palette back. Background updates never take focus. The manifest determines the mode before launch, so the child cannot change it in a reply. Queued commands keep their own mode.

Text transforms always use `result`. They temporarily return focus to the source app to read the selection. Window and secret clipboard commands always use `silent`. Omit the field for these specialized commands or specify their required mode. Search queries and decorators have no presentation field.

## Shortcut suggestions

A command can declare an optional `suggestedAlias` (up to 40 UTF-8 bytes) and `suggestedShortcut` (up to 64 characters). Use a single nonblank line for each. For example, the following command suggests both.

```json
{"id": "toggle", "title": "Play or Pause", "suggestedAlias": "sp", "suggestedShortcut": "ctrl+shift+p"}
```

The user decides whether to accept a suggestion in Settings → Shortcuts. Installing a plugin never reserves a key. Bloodcast checks for conflicts and saves accepted bindings in `~/.bloodcast/bindings.tsv`. For example, a user could assign these aliases to Spotify commands.

```tsv
plugin:spotify:toggle	sp
plugin:spotify:next	spn
plugin:spotify:previous	spp
plugin:spotify:louder	spu
plugin:spotify:quieter	spd
plugin:spotify:now	spnow
```

A renamed title keeps its identity. An unresolved binding follows the existing diagnostic path. The current limit of 31 additional global shortcuts still applies.

## Plugin preferences

Add an optional `preferences` array to `plugin.json`. Bloodcast renders the fields in manifest order without running the plugin. See the [Spotify manifest](examples/spotify.json).

```json
{
  "preferences": [
    {"id": "label", "title": "Label", "type": "text", "default": ""},
    {"id": "volumeStep", "title": "Volume step (%)", "type": "number", "min": 1, "max": 100, "default": 10},
    {"id": "autoLaunch", "title": "Open Spotify for commands", "type": "boolean", "default": true},
    {"id": "style", "title": "Style", "type": "select", "options": ["Short", "Long"], "default": "Short"},
    {"id": "favorites", "title": "Favorites", "type": "multiselect", "options": ["EUR", "USD"], "default": ["EUR"]}
  ]
}
```

Declare 1–32 fields. Each needs a unique stable `id` matching `^[a-z][a-zA-Z0-9-]{0,47}$`, a nonblank `title` of up to 100 characters, a `type` and a valid `default`. Use a single line without control characters for each string. The native reader measures string limits in UTF-16 code units unless stated otherwise.

| Type | Value and constraints |
| --- | --- |
| `text` | String of up to 1024 characters. The empty string is valid. |
| `number` | Signed 32-bit integer between the required `min` and `max`, inclusive. |
| `boolean` | JSON `true` or `false`. |
| `select` | One option. |
| `multiselect` | Ordered array of unique options. An empty array is valid. |

Both choice types require one source. Use `options` for 1–256 distinct nonblank strings of up to 64 characters each. Omit the vertical bar (`|`) from option names. A currency query plugin can instead use `"optionsFrom": "currencies"` to reuse its top-level list. The native reader checks IDs, ranges and membership after structural validation.

Read `settings.json` in the directory named by `BLOODCAST_PLUGIN_DATA` at the start of each request. Merge the stored JSON object over the manifest defaults. Use defaults for missing files and keys. Validate the types and bounds before acting because the user can edit the file directly. Preferences are plain text. Keep credentials out of this file.

Bloodcast saves settings atomically under `~/.bloodcast/plugin-data/<id>/settings.json`. Reset removes only the keys declared in the manifest. Unknown keys survive both operations. The data directory stays in place across plugin updates. Changes to `plugin.json` itself require a fresh approval because the package digest changes.

## Temporary clipboard values

The [password plugin](../../plugins/password/plugin.json) declares `secretClipboard: true`. Enable it with `--secret` after reviewing the package. Only manual commands are permitted. A successful response has `kind: "secret"`, a nonblank single-line `value` of at most 1024 UTF-16 code units and an integer `seconds` from 5 to 600. Treat the response pipe as sensitive. Never print it in a terminal or save it in logs.

The host checks approval and the clipboard change count before writing. It marks the item concealed, transient and local to this Mac. A successful copy closes the palette without a notice. Expiry and normal termination clear the clipboard only if it still has the same change count. Other apps with clipboard access may still read it. A crash or forced quit can prevent cleanup.

Commands with `numberArgument: true` accept an exact alias followed by a space and one to nine decimal digits. The optional `number` field reaches the child only on invocation. The host never forwards the entire query. Window commands cannot take numeric arguments.

## Focused window commands

A [window plugin](../../tests/plugins/tiler/plugin.json) declares `"window": true`, a command list and no queries, decorators or icon bundle. The user must explicitly pass `--window` when enabling it. This permits a response to a manually invoked command to position the focused window. Bloodcast handles Accessibility and never sends the window title, application identity or screen origin.

```json
{"v":1,"id":"7","op":"invoke","entry":"right-half","window":{"width":1440,"height":850,"repeat":1}}
```

`repeat` counts prior consecutive placements by this command on the same unchanged window and work area. Return a rectangle in whole points relative to the top left of that area. Keep all four edges inside it. The anchor holds the left edge (0), center (1) or right edge (2) if an app enforces a different minimum size.

```json
{"v":1,"id":"7","kind":"frame","x":960,"y":0,"width":480,"height":850,"anchor":2}
```

Return `{"v":1,"id":"7","kind":"restore"}` to request the original frame. Bloodcast rechecks package approval, focus, geometry and the work area before applying a reply. Ordinary plugins cannot submit frames or restore requests.

## The wire contract

One process handles one request. Write one UTF-8 JSON object and LF to stdin, then close stdin. Read one JSON object from stdout, allowing a final newline. Require EOF and exit code 0 before accepting the response. A process may write diagnostics to stderr. Never parse those as results.

The [message schema](message.schema.json) describes individual objects. The [five exchanges](examples/exchanges.json) pair them for illustration. Only the inner request and response travel on the wire. Bloodcast chooses the plugin, operation and entry, assigns a fresh decimal string ID and keeps the originating context locally.

| Request | Successful reply | Host policy |
| --- | --- | --- |
| invoke with window | frame or restore | Recheck the target before moving it. |
| invoke | done | Show the optional plain-text notice for result commands. Ask first when the manifest says confirm. |
| query | results | Up to 256 rows within 64 KiB. Each can copy a value only on explicit activation. |
| decorate | status | Replace up to eight values for this provider and target. An empty list clears them. |
| any | error | Plain-text message. Show explicit failures, throttle background diagnostics. |

Reject a mismatched version, ID, operation/reply pair, undeclared entry, duplicate result ID, unexpected field, invalid UTF-8 or extra output. Never interpret returned strings as shell, HTML, paths or executable actions. The host chooses the actual target for a status. Only a command can initiate a user-requested side effect. This is a protocol rule, not an OS restriction on a running program.

## Scheduling and state

**Commands.** Index static titles in the regular search. Resolve aliases, favorites, menus and hotkeys by `plugin:<id>:<entry>`. All routes call the normal activation and confirmation path. Serialize invocations per plugin in input order. Allow four queued actions per plugin, then report busy. Never retry a mutation automatically, even if the child dies before replying. A timeout after sending a toggle means the outcome is unknown. Invalidate that plugin's outstanding status reads on dispatch and refresh after completion.

**Queries.** Match only in the main search. Split trimmed input on whitespace. Match the entire token sequence locally, with no arbitrary regular expressions. A decimal is an optional sign, digits and an optional fractional part with a dot or comma. Normalize the separator to a dot. Preserve it as a string. A code is three ASCII letters normalized to uppercase. Literal alternatives such as `in|to` match ASCII case-insensitively and return lowercase. Limit each token to 64 characters. Require a literal and reject overlapping matches at runtime with a diagnostic. Check the built-in calculator first. Send only matched tokens to the single enabled handler. Other input stays local.

Debounce for 120 ms. Keep at most one running read and the newest pending input per entry. Invalidate old results immediately on edit. Compare request ID, plugin generation and query generation even for A → B → A. Ignore late replies after hide, reload or mode change. Keep local search responsive. Place fresh results above web fallback and below an exact alias or built-in answer. Preserve a manually moved selection by key. Freeze results while an action menu is open and revalidate before activation. Never persist ephemeral results in favorites or habits.

For the pattern `<decimal> <code3> in|to <code3>`, an optional `currencies` list supplies known source codes. This also enables shorter inputs. The host sends two tokens for favorites, three for all targets, or four for a one-to-three-letter target prefix. Keep the approved list in the package so matching needs no network access or child process. The [example](examples/currency.json) shows only three codes.

A query manifest can declare a `source` with a title and an HTTPS URL. The action menu can open this link on explicit selection. Child responses cannot supply links or actions. The host rejects credentials, explicit ports and non-domain hosts.

A currency query plugin owns its rates, rounding and source timestamp. Fetch rates independently of the typed amount. Use a dated local cache and label stale quotes. Unsupported pairs return an empty list. With no usable rate show an error. The fixture uses a fictional rate.

**Live app decorators.** Resolve the manifest bundle ID against indexed apps locally. Scope output to the matching `app:<path>` row. For Spotify, poll only while its row is visible and the app is running. A status read must never launch Spotify. Run at most one poll per entry at its declared interval. Skip missed ticks. Stop on hide, target exit or removal. Use a monotonic clock for expiry and deadlines. Drop expired data even after errors. Discard replies for retired targets or generations.

Cache each contribution by plugin, entry and target key. Merge unexpired contributions by descending priority, then plugin ID, entry ID and original position. Bound the merged list to 16. Call `set_accessories` once per changed key because it replaces the whole list. Removing one source must leave the others intact. The [shared row layout](../architecture.md#row-decorations) combines these items with status supplied by the result itself. Give the most important item a higher priority. When space runs out, text can shorten and whole badges, counters or glyphs can disappear. The selection announcement includes the status even when it does not fit. Preserve ranking, scroll, selection, binding hints and action. Never perform I/O in draw or rebuild.

## Process and privacy limits

The runtime applies the following limits. Cap concurrency at four children, reserving one slot for explicit work. Start a deadline at launch. Allow 2 seconds for queries, 3 seconds for status 10 for ordinary commands and 45 for text transforms. Cap each request at 16 KiB, stdout at 64 KiB and discard stderr. Drain pipes concurrently with bounded buffers. On cancellation, timeout or overflow, close input, terminate the process group, escalate after 250 ms, close pipes and reap the child. Bound waits even if descendants keep a pipe open. Do not retain raw input, output or stderr in routine logs.

Run a fixed argv without a login shell or string interpolation. Use a minimal environment with a known PATH, HOME, locale and a private per-plugin data directory. Do not inherit API keys. Preserve the existing macOS responsibility disclaimer for user code. If unavailable, fail closed. Local programs retain user-level file and network access. A manifest and the disclaimer cannot sandbox them. Install only reviewed code. No store, remote installs or automatic plugin updates in this draft.

Only an approved text transform can receive user-confirmed text. Bloodcast never reads the clipboard to fill a text request. Keep password generation in a trusted local helper that marks the pasteboard concealed and clears only its unchanged item. Never send passwords to result rows. Keep irreversible system actions on their native confirmation path.

## Implementation

- `plugin_host.blood` decodes the native catalogue and events. `plugins.blood` updates the catalogue and search results. `command_feedback.blood` controls feedback and text actions. The native manager receives visible app paths and the main search text for local matching. A query child receives only the normalized tokens of its matching pattern, entry ID, operation, protocol version and request ID.
- `native/plugin_catalog.inc` validates packages for both the installer and the app.
- `native/plugin_runtime.m` owns the command queue, visibility checks, expiry and response validation. Reload retires each old instance. A cancelled completion cannot publish into the new catalogue.
- `native/plugin_runner.inc` runs each child on a worker queue with a fixed argv and a minimal environment. Completion returns to the main queue.
- `tests/plugins/run.sh` exercises the CLI and the native interface with a temporary home. It needs Finder running to identify a visible application. The sample never sends Finder events.

## Future work

1. **Hardening.** Exercise duplicate IDs, floods, descendants holding pipes, competing providers, expiry and disabling a plugin. Verify the launcher stays usable. Add a second implementation language before freezing the format.

## Text transforms

Declare `textTransform: true` and choose either `--text` or `--selection` at approval. Only manual commands are allowed. A text transform cannot also declare a window, secret clipboard, number argument, decorator or query. With `--text`, Bloodcast previews the selection in the palette and starts the process only after **Send**. With `--selection`, invoking the command sends selected text immediately after focus returns to the source app. Missing or blank selections never start the process. The palette displays progress, errors and results. Escape cancels the local operation. A provider may already have received the request.

Request and response each occupy one JSON line.

```json
{"v":1,"id":"8","op":"invoke","entry":"english","text":"Dobrý deň"}
{"v":1,"id":"8","kind":"text","text":"Hello"}
```

Return nonblank plain text or a short error message. Never echo the input in errors. Bloodcast previews the result. **Replace** requires the original input, application, window, focused element, selected range and text. If replacement fails, the result stays available for **Copy**.

## Sources and decisions

- [Muoi extensions](https://github.com/louishuyng/muoi/blob/74d994c90f4ef566441cbfaa4d891b6ea17de198/docs/extensions.md) use a versioned manifest and JSON lines for interactive views. Borrow argv and native rendering. Defer sessions, forms and back navigation.
- [Beamstream](https://github.com/getbeamstream/beamstream/blob/5d3912b17f9b1d7a588ed31837c097d1514a43fe/docs/extensions.md) supports arbitrary programs and inline keyword results. Its [runner](https://github.com/getbeamstream/beamstream/blob/5d3912b17f9b1d7a588ed31837c097d1514a43fe/src/features/extensions/runner.rs) keeps the latest pending query. Add explicit response correlation and keep input off argv.
- [Hwik](https://github.com/papig-dev/hwik/blob/3038afbc4677e582561a3829956b83c1f9e7c343/README.md#scripts) accepts Alfred Script Filter JSON. Consider an adapter only if existing scripts justify it.
- [Alfred](https://www.alfredapp.com/help/workflows/inputs/script-filter/json/) separates result identity and activation, with caching and reruns. Its [queue options](https://www.alfredapp.com/help/workflows/inputs/script-filter/) inform read scheduling.
- [Raycast](https://developers.raycast.com/api-reference/user-interface/list) supports accessories on extension-owned lists. [Script Commands](https://github.com/raycast/script-commands) keep simple scripts cheap to author. Preserve that distinction. Decorating an existing app row is a separate host feature here.
