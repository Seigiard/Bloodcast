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
- **A sum or a conversion.** `1,000 x 3`, `100 + 10%`, `sqrt(81)`, `500 km to mi`, `100 c to f`.
- **A system action or a settings pane.** Lock, sleep, dark mode, mute, Empty Trash, restart and more. The ones you can't undo ask first.
- **Anything else.** Search the web for it, in your browser.

## Settings

Press Cmd+, or click Settings. Changes apply at once.

<img src="settings.png" alt="The Clipboard page of the settings window" width="480">

## Menu bar

The bolt in the menu bar opens Bloodcast, a view or Settings. It can also pause the clipboard history, and is dimmed while it does. Hide it in Settings, General.

## Clipboard history

The last 60 texts, with a preview and the app each came from. Text only. In Settings you can turn it off or have it forget each text after an hour, 8 hours, a day or a week.

<img src="clipboard.png" alt="Clipboard history with a preview" width="480">

## Pasting into other apps

macOS needs your permission. Turn on "Paste into other apps" in Settings, General: System Settings opens on the right page, and the switch turns on by itself once you have allowed it. Without it, Return copies instead.

- **macOS 27.3 and later:** on the System & App Protection Override page, click +, choose Bloodcast under Recently Requested, and allow every app or only the ones you pick. For those, choose At Any Time.
- **Before that:** turn on Bloodcast in the list, which older versions call Accessibility.

Bloodcast is signed ad hoc, so macOS forgets this after each update and you have to allow it again. To avoid that, set `BLOODCAST_SIGN_ID` to a signing identity before building.

## Your files

Everything is in `~/.bloodcast/`, created on first run. Press Cmd+R after an edit. A file or line that Bloodcast can't read is named in Settings, Search, and never written over.

| File | Holds |
|---|---|
| `settings.txt` | What the settings window shows, one `name = value` per line. Your comments stay |
| `commands.tsv` | One `name<TAB>kind<TAB>value` per line. `kind` is `url`, `shell` or `app` |
| `bindings.tsv` | Optional aliases and global shortcuts for existing results |
| `snippets/` | One `.md` or `.txt` file per snippet |
| `favorites.txt`, `habits.tsv` | Written by Bloodcast. Delete them to start fresh |

A `url` that contains `{query}` becomes a search link for whatever you type:

```
Wikipedia	url	https://en.wikipedia.org/w/index.php?search={query}
```

A `shell` line runs in `zsh` from your home folder. The row shows the command before you run it, and Bloodcast tells you if it failed. It doesn't get Bloodcast's macOS permissions: a script that needs any asks for its own.

## Aliases and global shortcuts

Create `~/.bloodcast/bindings.tsv` and press Cmd+R in Bloodcast. Separate the target, alias and shortcut with tabs. Leave the last column off for an alias alone. Use two tabs after the target for a shortcut alone.

```tsv
app:/Applications/Discord.app	dc
cmd:Play or Pause	sp	ctrl+option+p
view:clipboard		cmd+shift+v
view:snippets	sn
sys:Empty Trash	trash
```

Use the full path of an indexed app (`~/` works), the exact name of a command from `commands.tsv` or the displayed name of a system action. The two view names above open Clipboard History and Snippets. Commands that need a `{query}` cannot run without input.

Type an exact alias in Search to put its original result first. Case does not matter. Press Return to use it. A global shortcut works from any app. Actions such as Empty Trash still ask for confirmation.

Combine Cmd, Ctrl, Option or Shift with a letter, digit, Space, Left, Right, Up, Down or F1 to F12. Only function keys work without Cmd, Ctrl or Option. Bloodcast supports 31 global shortcuts in addition to the launcher. Cmd+V and Cmd+R stay available for paste and reload. Turning off Commands or System Actions in Settings releases their shortcuts until you turn them on again. Settings → Search reports invalid rows and conflicts. The first binding wins. macOS may allow another app to use the same shortcut.

## Updates

When a newer version is out, a pill at the bottom left of the palette says so. Click it for the releases page. Bloodcast never downloads or installs anything by itself: quit it, then replace the copy in Applications.

## Privacy

Bloodcast goes online for one thing: once a day it asks GitHub for the number of the latest release. GitHub sees your IP address, as with any visit, and Bloodcast sends nothing else about you. Turn it off in Settings, About. What you copy stays in memory and is never written to disk. Anything a password manager marks as secret is never read, or is removed if the mark comes late. A password copied from an app that doesn't mark it stays in the history until you delete it or quit.

## If something doesn't work

- **Option+Space does nothing.** Another app may have it, which macOS doesn't tell Bloodcast. Open Bloodcast again from Applications, press Cmd+, and record another shortcut.
- **There is no Dock icon.** That is intended. Open at login is in Settings, General.
- **macOS asks for permission.** It does so the first time you use dark mode, Empty Trash, log out, restart or shut down.

## Limits

- No file search and no currency conversion.
- Lock Screen uses a private macOS call, because there is no public one.
- Apple silicon only.
