# Bloodcast plugins

The plugin manager and the five packages in this guide require macOS. Linux builds include the built-in commands and have no plugin settings page.

## Manage packages

Open **Settings → Plugins** to see installed packages, including those without preferences. Use the arrow beside an approved package to see its commands and fields. The package switch pauses the whole package. The switch beside a command pauses just that command. Bloodcast reloads automatically. Save or reset edited fields before switching.

Search Settings for `volume` to see Spotify commands and the volume step together. The search also matches assigned aliases. Use **Settings → Shortcuts** to change bindings. Pausing a command leaves its binding on disk and releases its shortcut until you resume it.

Install and approve packages with `scripts/plugin`. A changed package needs a new review. The switches cannot grant permissions. Use `scripts/plugin disable ID` to revoke approval.

## Alias and shortcut hints

Bloodcast shows aliases and active shortcuts directly from **Settings → Shortcuts**. No packages are required. The optional [Aliases](aliases/plugin.json) and [Shortcuts](shortcuts/plugin.json) packages still support users who paused a hint. Pausing an approved package hides that hint without disabling the binding. Resuming it or removing its approval restores the default display.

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

## Moving from the Windows plugin

**Left Half**, **Right Half** and **Center Half** are built in. Repeat the same command on the same window to cycle through half, one third and two thirds. **Maximize** fills the available area. **Restore** returns to the frame before the first move. Moving or resizing the window by hand starts a new cycle.

If you installed the former Windows package, run `scripts/plugin disable windows` and reload with **Cmd+R**. Existing window aliases and shortcuts resolve to the built-in commands. New bindings use `sys:Left Half`, `sys:Right Half`, `sys:Center Half`, `sys:Maximize` and `sys:Restore`.

## Moving from the Currency plugin

Turn on **Settings → Search → Convert currencies**. Bloodcast downloads daily Frankfurter rates and converts locally. Type `200 uah in` to browse destinations. Select a result to copy it and move that currency up in later searches.

If you installed the former package, run `scripts/plugin disable currency` and reload with **Cmd+R**. You can then remove `~/.bloodcast/plugins/currency` and its old cache in `~/.bloodcast/plugin-data/currency`. The built-in converter uses its own cache and learns destinations from selections.

## Spotify

### Script Commands

Run `scripts/install-spotify` from the repository root on macOS. This creates six Script Commands in `~/.bloodcast/scripts/spotify` and refuses to overwrite an existing folder. The hidden controller uses macOS JavaScript for Automation. You can use these commands without a plugin manager, a Spotify API key or a background process.

Press **Cmd+R**. Assign aliases in **Settings → Shortcuts**. For example, these entries in `~/.bloodcast/bindings.tsv` use tab separators.

```tsv
script:spotify/toggle.sh	sp
script:spotify/next.sh	spn
script:spotify/previous.sh	spp
script:spotify/now.sh	np
```

**Now Playing** shows the last requested track beside the command until you run it again or reload. The other five commands close the palette. Running a command can open Spotify and macOS may ask for Automation access. The commands share the optional settings file in `~/.bloodcast/plugin-data/spotify/settings.json`.

If you already use the plugin, replace the `plugin:spotify:<id>` targets with `script:spotify/<id>.sh` and retain the other columns. Pause its six commands under **Settings → Plugins → Spotify** to avoid duplicates. Keep the approved track decorator for live updates on the application row. To switch back, move the script folder out of the search path, restore the binding targets and resume those commands.

### Optional plugin and live updates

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
