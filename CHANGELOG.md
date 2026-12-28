# Changelog

## 0.2.0

### Linux

- Runs on X11, and on Wayland with GNOME, KDE Plasma, Sway, Hyprland and others. The search, its menus and Settings are drawn in liquid glass there, with buttons, switches, sliders and fields that look and move as on macOS, in light and dark. Screen readers such as Orca can read all of it, IBus and Fcitx write Chinese, Japanese and Korean into it, and Files shows how a text file begins
- Comes as a `.deb` for Ubuntu and Debian, an `.rpm` for Fedora and a `.tar.gz` for others, for Intel, AMD and ARM

### New views

- Emoji & Symbols: find any emoji or symbol by name or meaning, with the ones you used last first, your skin tone, and Return to paste it
- Open Windows lists every window, and Return goes there
- Menu Items finds what is in the menus of the app you came from, and Return chooses it
- Bookmarks finds those of Chrome, Edge, Brave, Vivaldi, Opera and Firefox by name, site or folder
- Recent Projects lists the folders you last had open in VS Code, Cursor, Windsurf, VSCodium, IntelliJ, Android Studio and others, also those on servers. Return opens one in its editor, and Cmd+K opens a terminal there
- What You Can Type: about 30 examples of what the search understands. Type `?` or `help` to see them, and Return to try one. After an update, the search offers What’s New for a few days
- Quick Notes: type `note buy milk` to keep something, `add bread to shopping` to go on with a note, and Tick Off in Cmd+K for lists. Each one is a text file in `~/.bloodcast/notes/`, and the search finds what is in it
- Running Processes shows what each app and program takes, with its helpers in one row, and quits or stops it. It also tells which one listens on a port: type `port 3000` or `kill port 3000`

### Commands and apps

- Run a command: type `>` and then the command, such as `> git status`. You see what it prints while it runs, Cmd+. stops it, and Return on `>` finds the ones you ran before. Cmd+Return runs it in the terminal, and Cmd+K can copy what it prints or save it under a name
- Type `ssh` to see the servers from your `~/.ssh/config`, or `ssh root@10.0.0.7` for any other. Return connects in the terminal
- `shell show` in `commands.tsv` shows what a command prints while it runs, `shell copy` copies it, and `confirm` asks first. Leave one running, and it stands on top of the search until you look at it again
- Put your own scripts into `~/.bloodcast/scripts/`, or begin one with New Script. Those written for Raycast's Script Commands work as they are, with their names, icons and questions
- A command that fails says so at once, also when Bloodcast is closed. `shell tell` in `commands.tsv` tells the last line of what a command prints
- On a Mac, what you made in the Shortcuts app is in the search. Return runs it, Cmd+Return opens it there, and Cmd+K shows or copies what it hands back. It can have an alias or a keyboard shortcut too
- Window commands: halves, thirds, quarters, center, maximize, restore, next display and more, from the search, an alias or a global shortcut. Repeat Left, Right or Center Half for a third, then two thirds
- More system actions: volume, media keys, Wi-Fi, hidden files in the Finder, Bluetooth on Linux, eject, hide or quit all other apps and more. Quitting and everything else that could cost work asks first
- Links open Bloodcast from other apps, notes and scripts: `bloodcast://clipboard`, or `bloodcast://search?text=10+km+to+mi`. On Linux, `bloodcast open clipboard` and `bloodcast search 10 km to mi` do the same in a terminal
- Hide or restart an app that runs from Cmd+K, or with `hide slack` and `restart slack`
- Keep Awake keeps the computer and its display on, for as long as you like, for 1 or 4 hours, or as you say: `keep awake for 45 min` or `keep awake until 6pm`
- Clear Clipboard History, Quit Bloodcast, Import from Raycast, Shortcuts & Aliases and the guide are in the search

### Clipboard and snippets

- Pin copies in the clipboard history with Cmd+F. They stay on top and don't expire until Bloodcast quits
- Files you copy in the Finder or another file manager are in the clipboard history as files, with their icon and a preview. Return pastes them again, also several at once
- Copy Text in Image in Cmd+K, for a copied image, a screenshot or any other image file. It is read on your computer
- Paste As in Cmd+K turns a copy or a snippet into something else first: other letter case, `snake_case`, sorted lines, indented JSON, URL-encoded, Base64, or a color as RGB or HSL
- Answers, colors and whatever else Bloodcast copies for you are in the clipboard history too, except passwords and PINs it made
- New Snippet and New Link in the search, and Save as Snippet and Save as Link for a copy
- Edit a snippet, show its file or move it to the Trash from Cmd+K
- Placeholders in snippets, links and commands: `{date}`, `{clipboard}`, `{selection}`, `{argument}`, `{cursor}` and more. Snippets that have them as plain text need a backslash now: `\{date}`
- Links and commands can ask for several things, with defaults and lists to choose from
- The import from Raycast keeps placeholders and takes links with several arguments

### Timers

- Timers: type `timer 10m`, `timer 25 min tea` or `remind me in 20 minutes to call`. The time left stands on top of the search, Cmd+K there adds minutes, and a sound and a message tell when it is up
- Alarms and reminders for any day of the year ahead: `alarm 7am`, `remind me to call mom at 5pm` or `remind me friday to pay rent`
- A stopwatch: type `stopwatch`. It counts on top of the search, Return pauses it and lets it go on, and Cmd+Return copies its time
- Timers, alarms and the stopwatch stay when Bloodcast quits or the computer restarts

### Answers while you type

- The calculator answers dates and times (`days until march 3`, `3pm london in new york`), number bases, tips, discounts and split bills, and knows about 150 units. `10 km` alone is shown in miles, `72 f` in Celsius, `march 3` with its weekday, and `90 min` in hours, with a timer to start for it. `tokyo` tells the time there, and `christmas` the day
- It also takes sums in words (`max 3 5 9`, `double 50`), a parenthesis that is still open, and numbers written `1 234,5` or `1.234,5`. `5 gb at 100 mbps` tells how long a download takes, and `10 km in 50 min` how fast a run was
- It converts about 150 currencies (`100 usd to eur`) once you turn that on in Settings, Search. While it is on, Bloodcast gets one table of rates from [Frankfurter](https://frankfurter.dev) once a day. Nothing you type leaves your computer. `100 usd in` lists what you can convert to, with the currencies you use first, and `$20` alone is shown in three
- `define serendipity` tells what a word means, from the dictionaries of your Mac, or on Linux from WordNet when it is installed
- Passwords, PINs, UUIDs, random numbers, dice and coins: type `new password`, `uuid`, `random 1-100` or `2d6`
- Type a color, such as `#c8152f`, to see it and to get it as RGB, HSL or hex. Pick Color copies one from the screen
- Turn a text into another one while you type: `uppercase hello`, `base64 hello`, `url encode a&b` or `hello world in snake case`. `lorem ipsum 3` copies three paragraphs to fill a page with
- Ask about your computer: `my ip`, `battery`, `disk space`, `memory usage`, `uptime`, `os version` or `hostname`

### Search

- Say what you want in a few words: `quit safari`, `turn off wifi`, `volume 30`, `heart emoji`, `clipboard invoice` or `find report`
- Results show their alias and shortcut
- Up in an empty search brings back what you searched for before
- Search one website: `youtube cats`, `wiki ada lovelace` or `maps berlin`. `translate good morning to german` opens Google Translate
- The search knows other words for things: `reboot` finds Restart, `do not disturb` finds Focus, and `imessage` finds Messages
- Fewer names that only have the letters you typed scattered in them, so that what you see is what you meant
- Give your favorites the order you like, with Cmd+Option+Up and Down or from Cmd+K. It works for pinned copies and favorite emoji too
- Hide from Search in Cmd+K leaves out what you never look for. Settings, Search shows it again
- Your Downloads, Documents and other folders are in the search, and can have an alias or a shortcut
- Walk through your folders: `~/` lists your home folder, Tab goes into the selected folder and Shift+Tab back out
- Rename, move or copy a file or a folder from Cmd+K. Bloodcast asks for the name or the folder, never writes over anything, and shows the file where it is then
- `latest downloads` lists what came into Downloads last, to open, copy or look into it. It can have a keyboard shortcut
- Type a web address to open it, or an email address to write to it

### Speed and feel

- Bloodcast opens faster, in steady use and after a rest, and slow app icons no longer hold it up
- The cursor in the search stands between the right letters when you move it or click, also in Hebrew and Arabic. Click twice to mark a word, three times for everything, or drag
- Page Up and Page Down go through a long list, and Cmd+Up and Cmd+Down to its ends
- Looks for a newer version every four hours instead of once a day, and at once with Check Now in Settings, About
- The palette no longer goes away when it is opened right after Settings, when macOS takes the keyboard for a moment, or when Quick Look is closed while it still opens

## 0.1.3

- Runs on Intel Macs too, from macOS 15
- Stays over a full-screen app while the Settings window is open
- Never waits for macOS to make the icon on the About page
- The shortcut works right after Settings was opened from the menu bar. It did nothing until Bloodcast had been opened another way

## 0.1.2

- Aliases: give an app, command, view, snippet, settings pane or system action a short name, such as `dc` for Discord
- Global shortcuts for the same things
- A Shortcuts page in Settings for both
- Runs on macOS 15 and later, on Apple silicon. Liquid Glass still needs macOS 26, and before that Bloodcast draws its own controls
- Uses less memory while hidden: about 9 MB instead of 39 on the Mac it was measured on
- Opens over full-screen apps instead of moving to the desktop. While the Settings window is open it still moves there
- The highlight glides from row to row and carries the Return key with it. Menus drop from their row, views fade in, and the palette rises as it opens. Closing and typing stay instant
- Nothing moves when Reduce motion is on in System Settings
- The search puts initials first, such as `vsc` for Visual Studio Code, and an exact name before anything you use more
- The calculator shows the sum above a larger answer. It takes `100 + 20% of 50` and decimal commas, and leaves dates and phone numbers alone. `log` is now base 10, and `ln` is the natural one
- Shortcuts in menus look like keys
- A new Settings window with real macOS controls, a sidebar you can search and all shortcuts in one table. It always opens in front, and follows light and dark
- Files: find files by name, narrow them to a kind and see the details. Open Quick Look with Cmd+Y, choose another app to open one, or move it to the Trash. The search shows a few as well
- Screenshots: shown as pictures, and found by their day or the text in them. The text is read on your Mac, and you can turn that off. Return pastes or copies the image
- Clipboard history keeps images, and can show only text, links, colors or images
- Choose apps whose copies are never kept. Passwords and Keychain Access are on that list from the start
- Choose the search engine: Google, DuckDuckGo, Bing, Ecosia or Kagi
- A button for each view, and the keys that work on the selected item at the bottom
- Import snippets and quicklinks from Raycast in Settings, Search. You see every change first, choose what happens to names you already use, and can undo every import
- Links with `{query}` are found by their name or alias, take a shortcut, and ask what to look for. The search offers the first five for any text
- Look up a word in Dictionary
- Recording a shortcut says why nothing changed when another app comes forward, or keeps that shortcut for itself
- VoiceOver says what is selected as you move through the list and the menus
- Text stands out more when Increase contrast is on in System Settings
- Searching the clipboard history finds only copies that have the words you typed
- Dividing by zero has an answer
- Pasting is only offered when there is an app to paste into

Thanks to [Seigiard](https://github.com/Seigiard) for macOS 15 support, smaller builds and better checks, and for proposing aliases and shortcuts, and to [lucrbvi](https://github.com/lucrbvi) for reporting the full-screen problem.

## 0.1.1

- A new look: quieter, with one crimson key on the row that Return acts on
- The highlight follows the pointer. The button on a row, or a right click, shows what else you can do with it
- A settings window, on Cmd+, : shortcut recorder, open at login, how long to keep copies, what to search
- An icon in the menu bar opens the palette, a view or Settings, and pauses the clipboard history
- Tells you when a newer version is out. It asks GitHub once a day, which you can turn off in Settings, About
- Pasting into other apps is a switch, and opens the right page of System Settings on macOS 27.3 and later
- Clips say which app they came from and when. They can be forgotten after an hour, a day or a week
- Cmd+Return does the second thing on the menu, such as Show in Finder
- Search ignores accents, takes words in any order and offers the closest names after a typo
- System Settings panes have their real icons, and apps with the same name can be told apart
- Calculator: `1,000+2`, `3x4`, `10÷4`, `100+10%`, `2(3)` and `0xff` work, and very long input no longer crashes it
- Your own commands no longer run with Bloodcast's macOS permissions. One that needs any asks for itself
- The row shows what a command will run, and Bloodcast tells you when one fails
- A text that its app marks as secret a moment late is removed from the clipboard history
- Files that can't be read are named and left alone, never written over
- Lock Screen only counts as done when macOS says so
- The app is signed with the hardened runtime, and asks properly before it controls Finder or System Events
- Fixes a crash at every launch after `habits.tsv` was damaged
- Now needs macOS 26

Thanks to [prezus](https://github.com/prezus), whose pull requests pointed out many of the problems fixed here.

## 0.1.0

First release.

- App search with favorites and learned ranking
- Calculator, percentages and unit conversion
- Clipboard history with a preview, and pasting into the previous app
- Snippets, links and shell commands from plain text files
- System actions and 32 System Settings panes
- Native Liquid Glass on macOS 26 and later
