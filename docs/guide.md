# Guide

## Keys

| Key | Does |
|---|---|
| Option+Space | Show or hide, from any app |
| Return | Open, run or paste the selected item |
| Cmd+Return | The next most useful thing: show an app in Finder, copy without pasting |
| Cmd+1 to Cmd+9 | Run that result |
| Page Up, Page Down | A page up or down. Cmd+Up and Cmd+Down go to the first and the last result |
| Up, right after opening | What you searched for before, and again for the one before that. It is never written to disk |
| Cmd+K | What else you can do with the item. Type to pick a line of the menu |
| Cmd+F | Add to or remove from favorites, or pin a copy |
| Cmd+Option+Up, Down | Move a favorite or a pinned copy up or down among the others. On Linux, Ctrl+Shift+Up and Down |
| Tab, Shift+Tab | Search, Clipboard History, Files, Screenshots, Snippets, Emoji & Symbols, or the rows of an open menu |
| Cmd+P | Narrow the clipboard history, the files or the emoji to one kind |
| Cmd+. | Stop the command whose output you see. Press it again to force it |
| Cmd+Y | Quick Look at a file or a screenshot |
| Esc | One step back: the menu, the text, the question, the view, then hide |
| Cmd+, | Settings |
| Cmd+R, Cmd+Q | Reload your files, or quit |

On Linux, Cmd is Ctrl, Option is Alt and Return is Enter. More about it is [below](#on-linux).

With a mouse, the highlight follows the pointer. Click to open. The button at the end of the row, or a right click, opens the same menu as Cmd+K.

## What you can type

Bloodcast shows examples itself: type `?`, or `help timer` for those about something. Return tries the selected one, and Esc goes back to the list.

- **An app name.** Favorites and what you use most come first. A dot marks what is running.
  Hide from Search in Cmd+K leaves out what you never want to see, until you choose Show Again in Settings, Search.
- **An alias.** A short name of your own, such as `dc` for Discord. It puts that result first.
- **A sum.** `1,000 x 3`, `100 + 10%`, `sqrt(81)`, `255 in hex`. Start with `=` when it could be something else, as in `=24/7`.
- **A conversion.** `500 km to mi`, `5'11" in cm`, `100 c to f`, `100 Mbps to MB/s`. An amount alone, such as `10 km` or `72 f`, is shown in the unit that others use for it.
- **A currency.** `100 usd to eur`, `$20 + 15% in pounds`, once you turn it on in Settings, Search. `100 usd in` lists what you can convert to. The rates are for information: a bank or a card uses its own.
- **A date or a time.** `days until march 3`, `3 weeks from today`, `9am to 5:30pm`, `time in tokyo`, `3pm london in new york`.
- **A bill.** `20% tip on $45`, `$120 split 4 ways`, `15% off $80`.
- **What a word means.** `define ad hoc` or `serendipity meaning`. It comes from the dictionaries you turned on in the Dictionary app, or on Linux from WordNet, once `wordnet` is installed. Return copies a meaning.
- **Something made up.** `new password`, `password 32`, `pin 4`, `uuid`, `random 1-100`, `flip a coin`, `2d6`. Make Another in Cmd+K tries again.
- **An address.** `example.com` or `localhost:3000`, to open it.
- **A path.** `~/` lists your home folder, and `~/Documents/ta` what begins with those letters in Documents. Tab goes into the selected folder, Shift+Tab back out, and Return opens it. Type the dot to see hidden files: `~/.`.
- **A color.** `#ff8800`, `rgb(255, 136, 0)` or `hsl(32, 100%, 50%)`, written another way. Add `to hsl` for the one you want.
- **A timer.** `timer 10m`, `timer 25 min tea`, `10 minute timer`, `remind me in 20 minutes to call`. The time left stands on top of the search, where Return stops it and Cmd+K adds minutes or starts it over. A sound and a message tell when it is up. If that was while the search was closed, the next opening says so as well. A running timer keeps the computer from falling asleep by itself.
- **An alarm or a reminder.** `alarm 7am`, `remind me to call mom at 5pm`, `remind me friday to pay rent`, `remind me on march 3 at noon to renew`. A day without a time means 9 in the morning. One that is more than a day away lets the computer sleep. Bloodcast has to run for it to ring: alarms and timers stay when it quits, and it tells what it missed when it starts again.
- **The stopwatch.** `stopwatch` starts it. It stands on top of the search then, where Return pauses it or lets it go on, and Cmd+K copies its time or takes it off. A keyboard shortcut does the same as Return from any app.
- **One website.** `youtube cats`, `wiki ada lovelace`, `translate good morning to german`.
- **A text to turn into another.** `uppercase hello`, `base64 hello`, `hello world in snake case`, `lorem ipsum 3`.
- **A window command,** such as `left half` or its initials, `lh`.
- **A system action or a settings pane.** Volume, media keys, Wi-Fi, lock, sleep, dark mode, Hide All Other Apps, Empty Trash, restart and more. The ones that could cost you work ask first. Pick Color copies a color from anywhere on the screen. Keep Awake keeps the computer and its display on until you choose Stop Keeping Awake or quit Bloodcast, or for as long as you say: `keep awake for 45 min`, `keep awake until 6pm`.
- **A shortcut** from the Shortcuts app on a Mac. Return runs it, and Cmd+Return opens it there.
- **A command,** after a `>`. See [Commands](#commands).
- **A note.** `note buy milk` keeps it, and `add bread to shopping` goes on with the note that begins with that word. See [Quick notes](#quick-notes).
- **A server.** `ssh` lists those from your `~/.ssh/config`, and Return connects to one in the terminal.
- **A file name,** from three letters on. `latest downloads` lists the newest ones in Downloads.
- **Anything else.** Search the web for it, in your browser, or look a word up in Dictionary.

## Commands

Type `>` and a command, such as `> git status`, and press Return. It runs in `zsh` from your home folder, on Linux in your own shell, and what it prints appears line by line. Type to find a line, press Return to copy it, or Cmd+Return to copy all of them.

- **Stop it** with Cmd+., which does what Ctrl+C does in a terminal. If it doesn't listen, press Cmd+. again.
- **Leave it running** with Esc, or hide Bloodcast. It stands on top of the search until you look at it again, and Bloodcast tells you when it is done.
- **Change it** with Esc, which brings back what you typed.
- **The ones you ran before** appear below a `>`. Tab puts the selected one into the search. Like the clipboard history, they are never written to disk, and Cmd+K forgets one at once.
- **Run in Terminal** with Cmd+Return. A command that asks for something, such as a password, needs that.
- **Save as Command** in Cmd+K keeps it under a name.

## Settings

Press Cmd+, or click Settings. Changes apply at once.

<img src="settings.png" alt="The Clipboard page of the settings window" width="480">

## Aliases and shortcuts

In Settings, Shortcuts, find an app, a command, a view, a snippet, a settings pane, a system action or one of Apple's shortcuts. Then type an alias, or click Record and press the keys. To take a shortcut away, click it and press Delete.

A shortcut works from any app and does what Return does. A view opens in Bloodcast, and the same keys hide it again. Actions you can't undo still ask first. You can have 31 shortcuts besides the one for Bloodcast.

The search shows both on the results that have them.

## Links

Links open Bloodcast from another app, a note or a script:

- `bloodcast://clipboard`, and in the same way `files`, `screenshots`, `snippets`, `emoji`, `windows`, `menus`, `bookmarks`, `projects`, `processes`, `notes`, `examples`, `downloads` and `settings`
- `bloodcast://search?text=10+km+to+mi` types something into the search. It works for the others too, such as `bloodcast://emoji?text=heart`

A link only shows something. It never runs, opens or changes anything by itself, and it can't fill in a command after `>`. In a terminal, use `open bloodcast://clipboard` on a Mac, and `bloodcast open clipboard` or `bloodcast search 10 km to mi` on Linux.

## Windows

These move the window you came from. Give the ones you use a shortcut in Settings, Shortcuts, and they work without opening Bloodcast.

- **Halves, thirds, fourths and quarters.** On an upright display, thirds and fourths lie on top of each other.
- **Left, Right and Center Half** go on to a third, two thirds and back to a half when you repeat them.
- **Maximize, Almost Maximize, Center, Make Larger, Make Smaller,** or only the full height or width.
- **Next Display and Previous Display.** A window that fills half of one display fills half of the other.
- **Restore** puts it back where it was before the first of these.
- **Toggle Full Screen and Minimize.**

Open Windows lists every window, minimized ones last. Type part of a title or an app, then press Return to go there.

macOS wants the same permission for this as for [pasting](#pasting-into-other-apps), and Bloodcast asks for it the first time. On Linux, your desktop decides what works, and Bloodcast leaves out the rest. GNOME on Wayland lets no app move the windows of others.

## Menu bar

The bolt in the menu bar opens Bloodcast, a view or Settings. It can also pause the clipboard history, and is dimmed while it does. Hide it in Settings, General.

## Clipboard history

The last 60 copies, with a preview and the app each came from. Images count too, the newest ones up to 16 MB together, and so do files copied in the Finder or another file manager. Of those only the place is remembered: one that was moved or deleted since can’t be pasted. In Settings you can turn it off, leave out images or some apps, or have it forget each copy after an hour, 8 hours, a day or a week.

Cmd+F pins a copy, up to 40. Pinned ones stay on top and don't expire, until Bloodcast quits. To keep a copy for good, choose Save as Snippet, Save as Note or Save as Link in Cmd+K.

Paste As in Cmd+K turns a copy or a snippet into something else first: `UPPERCASE`, `Title Case`, `snake_case`, sorted lines, everything on one line, indented JSON, URL-encoded, Base64, or a color as RGB or HSL. The copy itself stays as it is. Copy Text in Image reads the text in a copied image, line by line.

<img src="clipboard.png" alt="Clipboard history with a preview" width="480">

## Files and screenshots

Files finds what Spotlight knows, by name. Choose where to look in Settings, Files. Screenshots shows those taken with macOS, and finds them by name, by day such as `yesterday`, or by the text in them. The first time, macOS needs about a minute to get ready for that.

Return opens a file, and pastes or copies a screenshot. Cmd+K has the rest, such as Open With, Rename, Copy Text in Image and Move to Trash. For a folder, Look Inside lists what is in it.

Move to and Copy to ask for a folder: type its name, or a path with Tab to go in and Shift+Tab to go back out. Nothing is ever written over, and the search shows the file where it is then.

## Emoji and symbols

Type a name, a meaning or a face such as `:)`: `tada` finds 🎉, `lol` finds 😂 and `not equal` finds ≠. Return pastes. What you used last stands first, and Cmd+F keeps one at the very top. Cmd+K sets the skin tone and copies the name or the Unicode number.

## Quick notes

Type `note` and what to remember, or search for Quick Notes and type there. The view lists what you wrote, the newest first, and finds every word in it. Return opens a note in your text editor, and Cmd+Return copies it. Cmd+K has Add to It, which goes on with a list as a list, and Tick Off for lines that begin with `- [ ]`. A copy becomes a note with Save as Note.

Each note is a text file in `~/.bloodcast/notes/`. To keep them in a folder that syncs, put a link to it there.

## Menu items

Search for Menu Items, or give it a shortcut in Settings, Shortcuts. It lists what you can choose now in the menus of the app in front, with the shortcut of each. Return chooses it. Words from the menus count too: `file pdf` finds Export as PDF. It needs the permission below.

## Bookmarks

Search for Bookmarks, or give it a shortcut. It finds those of Chrome, Edge, Brave, Vivaldi, Opera, Chromium and Firefox by name, site or folder. Return opens one in your default browser. Bloodcast reads them when the view opens and keeps none. Firefox saves its own once a day, so new ones come later. Safari's need access to your whole disk, which Bloodcast doesn't ask for.

## Recent projects

Search for Recent Projects, or type `project` and a name. It lists what you last had open in VS Code and the editors made from it, such as Cursor, Windsurf and VSCodium, and in those of JetBrains and Android Studio, when they are installed. Projects on a server that you reach with SSH are there too. Return opens one in the editor that had it last. Cmd+K opens it with another app or in the terminal, or looks inside. Bloodcast reads them when the view opens and keeps none.

## Running processes

Search for Running Processes, or type `kill`. It lists your own apps and programs with the memory and the processor time they take, the helpers of an app in one row. Cmd+P sorts by either, or shows only those that listen on a port. Type `port 3000` in the search to see what holds that one, and to stop it. Return quits an app or stops a program, after asking. Two with the same name are told apart by their process ID. Cmd+K has Force Quit, the process ID and the path. What the system needs to keep you logged in is left out.

## Pasting into other apps

macOS needs your permission, which also covers window commands and media keys. Turn on "Paste into other apps" in Settings, General: System Settings opens on the right page, and the switch turns on by itself once you have allowed it. Without it, Return and a snippet's shortcut copy instead.

- **macOS 27.3 and later:** on the System & App Protection Override page, click +, choose Bloodcast under Recently Requested, and allow every app or only the ones you pick. For those, choose Always.
- **Before that:** turn on Bloodcast under Accessibility.

Bloodcast is signed ad hoc, so macOS forgets this after each update and you have to allow it again. To avoid that, set `BLOODCAST_SIGN_ID` to a signing identity before building.

## On Linux

- **The shortcut** is Alt+Space. On a desktop that lets no app have shortcuts, add one in its settings that runs `bloodcast toggle`.
- **Pasting, window commands and the list of windows** work as far as your desktop allows. Settings says what is missing, and what your desktop can't do is left out of the search.
- **Ctrl+Y** shows a file in Bloodcast itself.
- **Your files** are in `~/.config/bloodcast/`.
- **The text in screenshots** is read when Tesseract is installed, and kept in `~/.cache/bloodcast/screenshots.tsv`.
- **The icon** is in the system tray. GNOME needs the AppIndicator extension for it.

## Your files

Everything is in `~/.bloodcast/`, created on first run. Type `New Note`, `New Snippet`, `New Link` or `New Script` in the search to add one. To change one, choose Edit in Cmd+K. If you open a file yourself, press Cmd+R after an edit. A file or line that Bloodcast can't read is named in Settings, Search, and never written over.

| File | Holds |
|---|---|
| `settings.txt` | What the settings window shows, one `name = value` per line. Your comments stay |
| `commands.tsv` | One `name<TAB>kind<TAB>value` per line. `kind` is `url`, `shell` or `app` |
| `bindings.tsv` | Your aliases and shortcuts, one `target<TAB>alias<TAB>shortcut` per line. Made by your first change in Settings |
| `snippets/` | One `.md` or `.txt` file per snippet |
| `notes/` | The same for your [quick notes](#quick-notes) |
| `scripts/` | Your [scripts](#scripts), also in folders |
| `rates.tsv` | Exchange rates, while Convert currencies is on |
| `import-undo.json` | What your imports from Raycast changed, so that you can undo them |
| `favorites.txt`, `hidden.txt`, `habits.tsv`, `timers.txt` | Written by Bloodcast. To start fresh, quit it and delete them |

A `url` that contains `{query}` asks what to put there. Find it by its name or alias and press Return, then type. The first five are also offered for whatever you type in the search:

```
Wikipedia	url	https://en.wikipedia.org/w/index.php?search={query}
```

A `shell` line runs in `zsh` from your home folder. The row shows the command before you run it, and Bloodcast tells you if it failed. It doesn't get Bloodcast's macOS permissions: a script that needs any asks for its own.

After `shell`, write `show` to see what the command prints, `copy` to copy that, or `tell` for a message with its last line. After any kind, `confirm` asks before it goes on:

```
Free disk space	shell show	df -h /
Commit hash	shell copy	git -C ~/Code/app rev-parse HEAD
Stop containers	shell confirm	docker stop {argument name="container"}
```

In `bindings.tsv`, either the alias or the shortcut can be empty. The name after `cmd:` is the one in `commands.tsv`:

```
app:/Applications/Discord.app	dc	
cmd:Play or Pause	sp	ctrl+option+p
view:clipboard	cb	cmd+shift+v
```

## Scripts

Every script in `scripts/` is in the search, in whatever language it is. Raycast's Script Commands work as they are: copy them there, or link their folder, as in `ln -s ~/raycast-scripts ~/.bloodcast/scripts/mine`. Comments at the top say what a script is called and how it runs:

```
#!/bin/bash
# @raycast.title Look Up a Word
# @raycast.mode compact
# @raycast.argument1 { "type": "text", "placeholder": "Word" }
```

| Comment | Says |
|---|---|
| `title`, `packageName`, `description` | What it is found by. Without a title, the name of its file |
| `mode` | `fullOutput` shows what it prints. `compact` and `silent` tell the last line in a message. `inline` keeps the search open and displays the last nonempty line beside the script after you run it. The row shows `Running…` while the script runs and `Done` if it succeeds without output. Reloading scripts clears previous results. |
| `icon` | An emoji, or the path of an image |
| `argument1` to `argument3` | What to ask for: `text`, or a `dropdown` with its `data`. Also `optional` and `percentEncoded` |
| `needsConfirmation` | `true` asks before it runs |
| `currentDirectoryPath` | The folder it runs in, otherwise its own |

Icons from the web do nothing. What you type for a `password` can be seen.

On macOS an inline shell script can also supply a status for a visible, running application. For example, the [Spotify commands](../plugins/README.md#live-track-on-the-spotify-application-row) use these headers.

```sh
#!/bin/sh
# @raycast.mode inline
# @raycast.refreshTime 5s
# @bloodcast.target com.spotify.client
```

Both headers and explicit approval are required. Use a self-contained UTF-8 `.sh` file up to 64 KiB, without arguments or confirmation. The interval accepts whole seconds, minutes or hours from 5s through 24h. Approval covers the relative path and exact file contents. Review any external programs the script calls separately.

Automatic runs use `/bin/sh` in the script directory with `BLOODCAST_REFRESH=1`. They stop after four seconds or when the row leaves view. Only the last nonempty line of a successful run is shown. Returning no output clears the status. Manual execution still uses the command’s own row.

## Placeholders

Snippets and `commands.tsv` can hold these. Bloodcast fills them in when you use the text:

| Placeholder | Becomes |
|---|---|
| `{date}`, `{time}`, `{datetime}`, `{day}` | Now, the way your system writes it |
| `{clipboard}`, `{clipboard offset=1}` | The last text you copied, or the one before it |
| `{selection}` | The text that is selected in the app you came from |
| `{argument name="to"}`, `{query}` | What you type when Bloodcast asks |
| `{cursor}` | Nothing. The cursor goes there after pasting |
| `{snippet name="Signature"}` | Another snippet |
| `{uuid}` | A new random identifier |

- **Dates** take `offset="+1d -2h"` with `m`, `h`, `d`, `w`, `M` or `y`, `format="yyyy-MM-dd"` and `locale="fr-FR"`.
- **Arguments** take `default="you"`, and `options="kind, short"` for a list to choose from. The same name is asked once.
- **Changes** follow a `|`, as in `{clipboard | trim | uppercase}`: `uppercase`, `lowercase`, `trim`, `percent-encode`, `json-stringify` or `raw`.

In a link, values are percent-encoded unless you add `raw`. In a command they are passed as text and never run. Copies marked as secret are not filled in. Write `\{date}` to paste `{date}` itself.

## From Raycast

Script Commands go into [`scripts/`](#scripts).

In Raycast, run Export Snippets or Export Quicklinks. Then click Import in Settings, Search and choose the `.json` file. Nothing changes until you click Import in the preview.

- **Snippets** become files in `snippets/`. A keyword becomes an alias, which finds the snippet but doesn't expand while you type. [Placeholders](#placeholders) work, except `{calculator}` and `{browser-tab}`.
- **Quicklinks** become lines in `commands.tsv`. Links that need a placeholder Bloodcast doesn't have, and files that run something, such as `.command`, are left out. The preview says why.
- **Names you already use** keep what you have, unless you choose Raycast's or both.

Undo in the same place takes back the last import, then the one before it. What you changed since stays, and what the import had replaced comes back beside it as `NAME before import`. Until then, `import-undo.json` holds it. Bloodcast can't read `.rayconfig` files.

## Updates

When a newer version is out, a pill at the bottom left of the palette says so. Click it for the releases page. Bloodcast never downloads or installs anything by itself: quit it, then replace the copy in Applications. If you installed it with Homebrew, run `brew upgrade --cask chloevpin/tap/bloodcast` instead.

## Privacy

Bloodcast goes online for one thing, and for a second one if you turn that on. It asks GitHub for the number of the latest release, when it starts, then every four hours, or hourly until it gets an answer. Check Now in Settings, About asks right away. GitHub sees your IP address, as with any visit, and Bloodcast sends nothing else about you. Turn it off in Settings, About.

Convert currencies in Settings, Search is off at first. While it is on, Bloodcast gets one public table of exchange rates from [Frankfurter](https://frankfurter.dev), a free service that puts together the rates of many central banks, once a day. When none come, it tries again after one, two and then every four hours. Frankfurter, and Cloudflare in front of it, see your IP address and nothing of what you type: the converting is done here, through the euro where neither currency is one. The rates are kept in `rates.tsv` in your folder, readable only by your account. Turning it off deletes that file.

What you copy stays in memory and is never written to disk, unless you save it as a snippet or a note. So do the commands you type after a `>`. What a command prints, and the text read in an image you copied, goes to a file without a name, which is gone once you have it. The text in your screenshots is read on your computer and kept in a file only your account can open, on a Mac `~/Library/Caches/io.github.chloevpin.bloodcast/screenshots.tsv`. Turning it off in Settings, Files deletes that file. Anything a password manager marks as secret is never read, or is removed if the mark comes late. A password copied from an app that doesn't mark it stays in the history until you delete it or quit. One that Bloodcast makes up is marked, and never in the history.

## If something doesn't work

- **Option+Space does nothing, opens two apps or can't be recorded.** Another app has it too, which Bloodcast can't always tell. Change or turn it off in that app, such as Raycast, ChatGPT or Claude, then record it again. Or open Bloodcast from Applications, press Cmd+, and record another one.
- **There is no Dock icon.** That is intended. One shows only while Settings is open. Open at login is in Settings, General.
- **macOS asks for permission.** It does so the first time you use dark mode, Empty Trash, log out, restart or shut down, and when Bloodcast first shows a file or screenshot from Desktop, Documents or Downloads.

## Limits

- Currencies: about 150, with rates that are up to a few days old. The answer says from when they are. They are averages, not what a bank or a card charges.
- Files are found by name, not by what is in them.
- Lock Screen uses a private macOS call, because there is no public one.
