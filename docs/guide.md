# Guide

## Keys

| Key | Does |
|---|---|
| Option+Space | Show or hide, from any app |
| Return | Open, run or paste the selected item |
| Cmd+Return | The next most useful thing: show an app in Finder, copy without pasting |
| Cmd+1 to Cmd+9 | Run that result |
| Cmd+K | What else you can do with the item. Type to pick a line of the menu |
| Cmd+F | Add to or remove from favorites |
| Tab, Shift+Tab | Search, Clipboard History, Files, Screenshots, Snippets, or the rows of an open menu |
| Cmd+P | Narrow the clipboard history or the files to one kind |
| Cmd+Y | Quick Look at a file or a screenshot |
| Esc | One step back: the menu, the text, the view, then hide |
| Cmd+, | Settings |
| Cmd+R, Cmd+Q | Reload your files, or quit |

With a mouse, the highlight follows the pointer. Click to open. The button at the end of the row, or a right click, opens the same menu as Cmd+K.

## What you can type

- **An app name.** Favorites and what you use most come first. A dot marks what is running.
- **An alias.** A short name of your own, such as `dc` for Discord. It puts that result first.
- **A sum or a conversion.** `1,000 x 3`, `100 + 10%`, `sqrt(81)`, `500 km to mi`, `100 c to f`.
- **A system action or a settings pane.** Lock, sleep, dark mode, mute, Empty Trash, restart and more. The ones you can't undo ask first.
- **A file name,** from three letters on.
- **Anything else.** Search the web for it, in your browser, or look a word up in Dictionary.

## Settings

Press Cmd+, or click Settings. Changes apply at once.

<img src="settings.png" alt="The Clipboard page of the settings window" width="480">

## Aliases and shortcuts

In Settings, Shortcuts, find an app, a command, a view, a snippet, a settings pane or a system action. Then type an alias, or click Record and press the keys. To take a shortcut away, click it and press Delete.

A shortcut works from any app and does what Return does. A view opens in Bloodcast, and the same keys hide it again. Actions you can't undo still ask first. You can have 31 shortcuts besides the one for Bloodcast.

## Menu bar

The bolt in the menu bar opens Bloodcast, a view or Settings. It can also pause the clipboard history, and is dimmed while it does. Hide it in Settings, General.

## Clipboard history

The last 60 copies, with a preview and the app each came from. Images count too, the newest ones up to 16 MB together. In Settings you can turn it off, leave out images or some apps, or have it forget each copy after an hour, 8 hours, a day or a week.

<img src="clipboard.png" alt="Clipboard history with a preview" width="480">

## Files and screenshots

Files finds what Spotlight knows, by name. Choose where to look in Settings, Files. Screenshots shows those taken with macOS, and finds them by name, by day such as `yesterday`, or by the text in them. The first time, macOS needs about a minute to get ready for that.

Return opens a file, and pastes or copies a screenshot. Cmd+K has the rest, such as Open With and Move to Trash.

## Pasting into other apps

macOS needs your permission. Turn on "Paste into other apps" in Settings, General: System Settings opens on the right page, and the switch turns on by itself once you have allowed it. Without it, Return and a snippet's shortcut copy instead.

- **macOS 27.3 and later:** on the System & App Protection Override page, click +, choose Bloodcast under Recently Requested, and allow every app or only the ones you pick. For those, choose Always.
- **Before that:** turn on Bloodcast under Accessibility.

Bloodcast is signed ad hoc, so macOS forgets this after each update and you have to allow it again. To avoid that, set `BLOODCAST_SIGN_ID` to a signing identity before building.

## Your files

Everything is in `~/.bloodcast/`, created on first run. Press Cmd+R after an edit. A file or line that Bloodcast can't read is named in Settings, Search, and never written over.

| File | Holds |
|---|---|
| `settings.txt` | What the settings window shows, one `name = value` per line. Your comments stay |
| `commands.tsv` | One `name<TAB>kind<TAB>value` per line. `kind` is `url`, `shell` or `app` |
| `bindings.tsv` | Your aliases and shortcuts, one `target<TAB>alias<TAB>shortcut` per line. Made by your first change in Settings |
| `snippets/` | One `.md` or `.txt` file per snippet |
| `import-undo.json` | What your imports from Raycast changed, so that you can undo them |
| `favorites.txt`, `habits.tsv` | Written by Bloodcast. To start fresh, quit it and delete them |

A `url` that contains `{query}` asks what to put there. Find it by its name or alias and press Return, then type. The first five are also offered for whatever you type in the search:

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

## From Raycast

In Raycast, run Export Snippets or Export Quicklinks. Then click Import in Settings, Search and choose the `.json` file. Nothing changes until you click Import in the preview.

- **Snippets** become files in `snippets/`. A keyword becomes an alias, which finds the snippet but doesn't expand while you type. Placeholders such as `{date}` are pasted as they are written.
- **Quicklinks** become lines in `commands.tsv`. One `{argument}` becomes `{query}`. Links that need more than one or something like `{clipboard}`, and files that run something, such as `.command`, are left out. The preview says why.
- **Names you already use** keep what you have, unless you choose Raycast's or both.

Undo in the same place takes back the last import, then the one before it. What you changed since stays, and what the import had replaced comes back beside it as `NAME before import`. Until then, `import-undo.json` holds it. Bloodcast can't read `.rayconfig` files.

## Updates

When a newer version is out, a pill at the bottom left of the palette says so. Click it for the releases page. Bloodcast never downloads or installs anything by itself: quit it, then replace the copy in Applications. If you installed it with Homebrew, run `brew upgrade --cask chloevpin/tap/bloodcast` instead.

## Privacy

Bloodcast goes online for one thing: it asks GitHub for the number of the latest release, when it starts and then once a day, or hourly until it gets an answer. GitHub sees your IP address, as with any visit, and Bloodcast sends nothing else about you. Turn it off in Settings, About. What you copy stays in memory and is never written to disk. The text in your screenshots is read on this Mac and kept in a file only your account can open, `~/Library/Caches/io.github.chloevpin.bloodcast/screenshots.tsv`. Turning it off in Settings, Files deletes that file. Anything a password manager marks as secret is never read, or is removed if the mark comes late. A password copied from an app that doesn't mark it stays in the history until you delete it or quit.

## If something doesn't work

- **Option+Space does nothing, opens two apps or can't be recorded.** Another app has it too, which Bloodcast can't always tell. Change or turn it off in that app, such as Raycast, ChatGPT or Claude, then record it again. Or open Bloodcast from Applications, press Cmd+, and record another one.
- **There is no Dock icon.** That is intended. One shows only while Settings is open. Open at login is in Settings, General.
- **macOS asks for permission.** It does so the first time you use dark mode, Empty Trash, log out, restart or shut down, and when Bloodcast first shows a file or screenshot from Desktop, Documents or Downloads.

## Limits

- No currency conversion.
- Files are found by name, not by what is in them.
- Lock Screen uses a private macOS call, because there is no public one.
