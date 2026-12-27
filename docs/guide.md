# Guide

## Keys

| Key | Does |
|---|---|
| Option+Space | Show or hide, from any app |
| Return | Open, run or paste the selected item |
| Cmd+Return | The next most useful thing: show an app in Finder, copy a clip without pasting it |
| Cmd+1 to Cmd+9 | Run that result |
| Cmd+K | What else you can do with the item. Type to pick a line of the menu |
| Cmd+F | Add to or remove from favorites |
| Tab, Shift+Tab | Search, Clipboard History, Snippets |
| Esc | One step back: the menu, the text, the view, then hide |
| Cmd+, | Settings |
| Cmd+R, Cmd+Q | Reload your files, or quit |

With a mouse, the highlight follows the pointer. Click to open. The button at the end of the row, or a right click, opens the same menu as Cmd+K.

## What you can type

- **An app name.** Favorites and what you use most come first. A dot marks what is running.
- **An alias.** A short name of your own, such as `dc` for Discord. It puts that result first.
- **A sum or a conversion.** `1,000 x 3`, `100 + 10%`, `sqrt(81)`, `500 km to mi`, `100 c to f`.
- **A system action or a settings pane.** Lock, sleep, dark mode, mute, Empty Trash, restart and more. The ones you can't undo ask first.
- **Anything else.** Search the web for it, in your browser.

## Settings

Press Cmd+, or click Settings. Changes apply at once.

<img src="settings.png" alt="The Clipboard page of the settings window" width="480">

## Aliases and shortcuts

In Settings, Shortcuts, find an app, a command, a view, a snippet, a settings pane or a system action. Then type an alias, or click Record and press the keys. To take a shortcut away, click it and press Backspace.

A shortcut works from any app and does what Return does. A view opens in Bloodcast, and the same keys hide it again. Actions you can't undo still ask first. You can have 31 shortcuts besides the one for Bloodcast.

## Window management

Install the [Windows plugin](../plugins/README.md#windows) and enable window access. Search for **Window Management** in the launcher or in **Settings → Shortcuts**. Assign shortcuts there or add the following tab-separated examples to `bindings.tsv` and press Cmd+R.

```tsv
plugin:windows:left-half		ctrl+shift+cmd+left
plugin:windows:right-half		ctrl+shift+cmd+right
plugin:windows:center-half		ctrl+shift+cmd+down
plugin:windows:maximize		ctrl+shift+cmd+up
```

Bloodcast still reads old `window:` targets for shortcuts, favorites and ranking. Open **Settings → Plugins → Windows** to adjust the gap or turn off cycling.

Left Half, Right Half and Center Half cycle through half, one third and two thirds of the available width. On a portrait screen, Center Half changes the height instead. Maximize fills the usable area without entering full screen. The monitor containing the largest part of the window wins.

Restore Window (`plugin:windows:restore`) returns the window to its position before the first layout. A manual change of more than two points or a change of work area starts a new sequence. Bloodcast remembers up to 32 windows until it quits.

Allow Bloodcast in **System Settings → Privacy & Security → Accessibility**. Window commands use the focused window of the app you came from. Full-screen, minimized and fixed-size windows are excluded. Apps can impose a minimum size.

## Local plugins

Open **Settings → Plugins** and choose an enabled plugin. Bloodcast shows the controls the plugin declares. To choose several values, search for each one and select it. The order of selection sets the order of the list. Click **Done**, then **Save**. Switching plugins keeps unsaved edits separate. **Reset to Defaults…** asks for a second click and affects only the selected plugin.

Each plugin reads its own `~/.bloodcast/plugin-data/<id>/settings.json`. If you change the file outside Bloodcast, press **Cmd+R** to reload it. Reload discards unsaved edits across all plugins. Bloodcast refuses to overwrite an unreadable or externally changed file.

In **Settings → Shortcuts**, click **Use** to accept a suggested alias or shortcut. Suggestions only fill empty fields. If either value conflicts with an existing assignment, Bloodcast leaves both fields unchanged. You can also type an alias or record your own shortcut.

The optional [currency plugin](../plugins/README.md) converts amounts directly in Search. Type `200 uah` for favorites, `200 uah in` for the list, or `200 uah in eur` for one currency. Press Return to copy the number. The plugin downloads one USD rate table and calculates locally. [Rates By Exchange Rate API](https://www.exchangerate-api.com).

Follow the [Spotify installation guide](../plugins/README.md) to review and enable commands. After Cmd+R, find the commands in Settings → Shortcuts. A plugin command keeps its alias when its title changes. Its target in `bindings.tsv` looks like `plugin:spotify:toggle`. Search results show aliases and registered shortcuts beside the title.

Plugins run as your user and can use files and the network. Enable only code you trust. Approve automatic track updates separately.

## Menu bar

The bolt in the menu bar opens Bloodcast, a view or Settings. It can also pause the clipboard history, and is dimmed while it does. Hide it in Settings, General.

## Clipboard history

The last 60 texts, with a preview and the app each came from. Text only. In Settings you can turn it off or have it forget each text after an hour, 8 hours, a day or a week.

<img src="clipboard.png" alt="Clipboard history with a preview" width="480">

## Pasting into other apps

macOS needs your permission. Turn on "Paste into other apps" in Settings, General: System Settings opens on the right page, and the switch turns on by itself once you have allowed it. Without it, Return and a snippet's shortcut copy instead.

- **macOS 27.3 and later:** on the System & App Protection Override page, click +, choose Bloodcast under Recently Requested, and allow every app or only the ones you pick. For those, choose At Any Time.
- **Before that:** turn on Bloodcast in the list, which older versions call Accessibility.

Bloodcast is signed ad hoc, so macOS forgets this after each update and you have to allow it again. To avoid that, set `BLOODCAST_SIGN_ID` to a signing identity before building.

## Your files

Everything is in `~/.bloodcast/`, created on first run. Press Cmd+R after an edit. A file or line that Bloodcast can't read is named in Settings, Search, and never written over.

| File | Holds |
|---|---|
| `settings.txt` | What the settings window shows, one `name = value` per line. Your comments stay |
| `commands.tsv` | One `name<TAB>kind<TAB>value` per line. `kind` is `url`, `shell` or `app` |
| `bindings.tsv` | Your aliases and shortcuts, one `target<TAB>alias<TAB>shortcut` per line. Made by your first change in Settings |
| `snippets/` | One `.md` or `.txt` file per snippet |
| `favorites.txt`, `habits.tsv` | Written by Bloodcast. Delete them to start fresh |

A `url` that contains `{query}` becomes a search link for whatever you type:

```
Wikipedia	url	https://en.wikipedia.org/w/index.php?search={query}
```

A `shell` line runs in `zsh` from your home folder. The row shows the command before you run it, and Bloodcast tells you if it failed. It doesn't get Bloodcast's macOS permissions: a script that needs any asks for its own.

In `bindings.tsv`, either the alias or the shortcut can be empty. The name after `cmd:` is the one in `commands.tsv`:

```
app:/Applications/Discord.app	dc
cmd:Play or Pause	sp	ctrl+option+p
view:clipboard	cb	cmd+shift+v
```

## Updates

When a newer version is out, a pill at the bottom left of the palette says so. Click it for the releases page. Bloodcast never downloads or installs anything by itself: quit it, then replace the copy in Applications. If you installed it with Homebrew, run `brew upgrade --cask chloevpin/tap/bloodcast` instead.

## Privacy

Bloodcast asks GitHub for the number of the latest release, when it starts and then once a day, or hourly until it gets an answer. GitHub sees your IP address, as with any visit, and Bloodcast sends nothing else about you. Turn it off in Settings, About. This setting does not control network requests from plugins you enable. What you copy stays in memory and is never written to disk. Anything a password manager marks as secret is never read, or is removed if the mark comes late. A password copied from an app that doesn't mark it stays in the history until you delete it or quit.

## If something doesn't work

- **Option+Space does nothing.** Another app may have it, which macOS doesn't tell Bloodcast. Open Bloodcast again from Applications, press Cmd+, and record another shortcut.
- **There is no Dock icon.** That is intended. Open at login is in Settings, General.
- **macOS asks for permission.** It does so the first time you use dark mode, Empty Trash, log out, restart or shut down.

## Limits

- No file search.
- Lock Screen uses a private macOS call, because there is no public one.
- Apple silicon only.
