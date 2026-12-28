# Bloodcast plugins

The plugin manager and the seven packages in this guide require macOS. Linux builds include the built-in commands and have no plugin settings page.

## Manage packages

Open **Settings → Plugins** to see installed packages, including those without preferences. Use the arrow beside an approved package to see its commands and fields. The package switch pauses the whole package. The switch beside a command pauses just that command. Bloodcast reloads automatically. Save or reset edited fields before switching.

Search Settings for `volume` to see Spotify commands and the volume step together. The search also matches assigned aliases. Use **Settings → Shortcuts** to change bindings. Pausing a command leaves its binding on disk and releases its shortcut until you resume it.

Install and approve packages with `scripts/plugin`. A changed package needs a new review. The switches cannot grant permissions. Use `scripts/plugin disable ID` to revoke approval.

## Alias and shortcut hints

[Aliases](aliases/plugin.json) shows your assigned alias beside each title. [Shortcuts](shortcuts/plugin.json) shows keycaps on the right. Each package contains only a manifest. Bloodcast uses the bindings from **Settings → Shortcuts** and runs no extra process.

Install either package or both from the repository root.

```sh
scripts/plugin install plugins/aliases
scripts/plugin install plugins/shortcuts
```

Review each manifest and run its printed enable command. The command for Aliases ends in `alias`, and the one for Shortcuts ends in `shortcut`. Press **Cmd+R** in Bloodcast. If you already installed a package, use `scripts/plugin inspect aliases` or `scripts/plugin inspect shortcuts` to see its enable command again.

To hide only the shortcut hints, run `scripts/plugin pause shortcuts` and press **Cmd+R**. Use `scripts/plugin pause aliases` to hide the alias badges. Your aliases and global shortcuts continue to work in either case.

Use `scripts/plugin resume shortcuts` to show the hints again. A pause keeps the approval and settings. Use `scripts/plugin disable shortcuts` to revoke approval. After CLI changes, press **Cmd+R**. If a package changed, inspect it and approve the new digest before resuming.

## Writing

Run `scripts/plugin install plugins/writing`, review the package and run `scripts/plugin enable writing <digest> --selection`. Reload with **Cmd+R**. Accept the suggested aliases in **Settings → Shortcuts** to use **en**, **ua**, **sk** and **fix** for English, Ukrainian, Slovak and grammar correction.

Select text in another app and invoke a command. With **--selection**, Bloodcast sends the selection to the configured program immediately on invocation. It requires Accessibility access and a readable selection. It never substitutes clipboard contents. With **--text**, review the selection in the palette and press **Send**. The program can send it to its AI provider. Review the output and choose **Copy** or **Replace**. Closing cannot retract a sent request.

**Settings → Plugins → Writing** stores a command line and four task prompts. Use a trusted executable with its own login. The default uses Codex.

```sh
codex exec --ephemeral --ignore-user-config --no-subagents --disable shell_tool --disable unified_exec --disable plugins -c web_search=disabled --sandbox read-only --skip-git-repo-check -
```

To use Claude Code, run `claude auth login` first and replace the command with this line.

```sh
claude -p --tools "" --strict-mcp-config --disable-slash-commands --no-session-persistence --setting-sources "" --system-prompt "You are a text editor. Return only the edited text."
```

The plugin splits quoted arguments and runs the program directly. Shell pipes and expansions are unavailable. The program receives one JSON object with `task`, `source` and `instructions` on standard input. Return only plain text on standard output and exit with zero. Keep credentials out of the command and prompts. They are stored in plain text. Review your CLI's permissions and retention settings before sending private text.

## Password

Run `scripts/plugin install plugins/password`, review the package and run `scripts/plugin enable password <digest> --secret`. Press **Cmd+R**. In **Settings → Shortcuts**, accept the suggested alias **pw** for **Generate Password**.

Type **pw** and press Return to copy a 16-character password. **pw 24** sets the length for one invocation. In **Settings → Plugins → Password**, choose the default length (5–1024), required character groups and clipboard lifetime (5–600 seconds, default 90). Select at least one group.

The plugin uses Ruby SecureRandom locally. It omits ambiguous characters `0O1Il5S` and uses `!@.-_*` for symbols. It redraws the entire password until every selected group occurs. No vault or network connection is needed.

Bloodcast excludes the secret from its own history and Universal Clipboard. Other clipboard readers may ignore the privacy marks. Normal quit clears the current secret early. A forced quit may leave it on the clipboard.

## Windows

Bloodcast also has built-in window commands. Use the plugin for repeated presses that cycle widths or for a custom gap. The two sets of commands keep separate histories. Use **Restore Window** after a plugin command and **Restore** after a built-in command.

Run `scripts/plugin install plugins/windows` and review the two installed files. Run `scripts/plugin enable windows <digest> --window` with the printed digest. Press **Cmd+R**. Allow **Bloodcast** in **System Settings → Privacy & Security → Accessibility** when prompted.

In **Settings → Shortcuts**, search for **Window Management**. Click **Use** to accept the suggested shortcuts. Hold Control, Shift and Command with Left, Right, Down or Up to tile left, tile right, center or maximize. You can also search for **Restore Window**. Existing window shortcuts continue to work.

**Settings → Plugins → Windows** controls the gap in points (0–100, default 0) and whether repeated presses cycle through half, one third and two thirds. On portrait displays Center Half changes height. A manual move or resize starts a new cycle.

Run `scripts/plugin disable windows` and press **Cmd+R** to release the keys. Bloodcast keeps your saved bindings. Run `/usr/bin/ruby tests/windows/windows_test.rb` to test layouts without moving any windows.

## Currency

The plugin adds UAH, favorite currencies and a list of possible targets. When built-in conversion has a rate, its answer wins. Otherwise Bloodcast waits for the plugin before offering to turn on built-in conversion.

Type a conversion directly in the main search. Press **Return** to copy just the number.

| Search | Results |
| --- | --- |
| `200 uah` | Favorites in your preferred order |
| `200 uah in` | All available target currencies sorted by code |
| `200 uah in e` | Target codes starting with E |
| `200 uah in eur` | One amount in EUR |
| `12.50 EUR to USD` | One amount in USD |

Lists omit the source currency. Codes are case insensitive. The [manifest](currency/plugin.json) lists the 166 supported codes. Each conversion uses the intersection of those codes and the provider's table.

### Installation

From the repository root, run these commands to install and inspect the plugin.

```sh
scripts/plugin install plugins/currency
scripts/plugin inspect currency
```

Review the installed files under `~/.bloodcast/plugins/currency/`. Run `scripts/plugin enable currency <digest> convert` with the printed digest. Press **Cmd+R** in Bloodcast. The `convert` permission lets the plugin handle matching queries. To turn it off, run `scripts/plugin disable currency` and press **Cmd+R**.

### Settings and rates

Open **Settings → Plugins** and select **Currency**. Choose favorite currencies, decimal places and the refresh interval. Click **Save**. The next query uses them.

You can also edit `~/.bloodcast/plugin-data/currency/settings.json` directly. Missing fields use these defaults.

```json
{
  "favorites": ["EUR", "USD", "UAH", "CZK", "PLN"],
  "precision": 2,
  "refreshHours": 24
}
```

Use uppercase codes in favorites. Set precision to an integer from 0 to 8. The plugin rounds ties away from zero. Set refreshHours to an integer from 1 to 168.

[Rates By Exchange Rate API](https://www.exchangerate-api.com). The provider updates daily. The plugin requests a USD table on the first query and after the cache interval. It computes the answer locally. Neither the amount nor the currency pair goes to the provider.

Results show the UTC date of the rates. **Cached** marks rates older than a day or a failed refresh. A failed download leaves the last valid table intact. The plugin waits a minute before it retries. Without a usable table, it reports an error.

Run `/usr/bin/ruby tests/currency/currency_test.rb` for offline tests.

## Spotify

The built-in media keys control the active player and system volume. Use this plugin to launch Spotify, change its own volume or show the current track.

Control the Spotify desktop app on macOS with six commands. An optional status adds the track, artist and playback state to the Spotify application row. Bloodcast runs one JavaScript for Automation (JXA) script through the macOS osascript tool. The plugin reads JSON from standard input and writes its reply to standard output. It needs no Spotify API credentials.

### Install

From the repository root, copy the plugin and inspect it before enabling it.

```sh
scripts/plugin install plugins/spotify
scripts/plugin inspect spotify
```

Review the installed code in `~/.bloodcast/plugins/spotify/`. Replace `<digest>` with the digest from the inspection. Choose one command.

- Enable only the six commands with `scripts/plugin enable spotify <digest>`.
- Also enable automatic track updates with `scripts/plugin enable spotify <digest> track`.

Press **Cmd+R** in Bloodcast to reload. With Spotify open, run **Now Playing**. Allow macOS Automation access to Spotify if prompted. If access fails, check **System Settings → Privacy & Security → Automation**.

### Use

Search by title. Under **Settings → Shortcuts**, accept the suggested aliases `sp`, `spn` and `spp` or assign your own aliases and hotkeys. You can also add the desired lines to `~/.bloodcast/bindings.tsv`. Each alias below is optional. Separate fields with a tab. Reload with **Cmd+R** after editing.

```tsv
plugin:spotify:toggle	sp
plugin:spotify:next	spn
plugin:spotify:previous	spp
plugin:spotify:louder	spu
plugin:spotify:quieter	spd
plugin:spotify:now	spnow
```

| Command | Effect |
| --- | --- |
| Play or Pause | Toggle playback once. |
| Next Track | Skip to the next track. |
| Previous Track | Send Spotify its previous track command. |
| Volume Up | Raise Spotify volume by one step, up to 100. |
| Volume Down | Lower Spotify volume by one step, down to 0. |
| Now Playing | Show playback state and track details. |

### Settings

Open **Settings → Plugins** and select **Spotify**. Change the fields and click **Save**. You can also edit `~/.bloodcast/plugin-data/spotify/settings.json` directly. Missing fields use these defaults.

```json
{
  "autoLaunch": true,
  "volumeStep": 10,
  "trackFormat": "Title and artist"
}
```

Set `volumeStep` to an integer from 1 to 100. Choose `Title only` to hide the artist in **Now Playing** and on the Spotify row.

Playback and volume commands close the palette immediately. **Now Playing** shows the current track in the palette. If a command fails, the palette shows the error.

By default, all six commands open Spotify if it is closed. Set `autoLaunch` to `false` to leave it closed. Play or Pause requests playback on launch. Automatic track updates never open the app. The optional track display requests an update every five seconds while the Spotify row is visible and Spotify is running. The manifest sets a 15-second expiry for stale data.

Run `scripts/plugin list` to see each package and its permitted decorators. If the state is `changed`, inspect the files and approve the new digest before reloading.

To turn off the plugin, run `scripts/plugin disable spotify` and press **Cmd+R**.

### Test

Run `/usr/bin/ruby tests/spotify/spotify_test.rb` on macOS. Ruby is only the test runner. The tests execute JXA with a fake player. They send no Apple events to Spotify.
