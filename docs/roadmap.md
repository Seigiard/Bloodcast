# Bloodcast fork roadmap

Build a small launcher in Blood for Apple silicon Macs running macOS 15 and later. Keep the search loop local. Use scripts for one-shot actions and add a plugin protocol when a command needs an interactive preview.

## 1. Ship one app for both systems

- [x] Build with a recent SDK and a macOS 15 deployment target. Use native Liquid Glass when available and the existing Blood controls otherwise.
- [x] Run the same executable on macOS 15 and 27. All 57 UI checks passed on 15. Six checks failed on a locked macOS 27 session on both the base and the patch.
- [ ] Repeat with the newer Mac unlocked. Check focus, menus, paste, the keyboard shortcut and native glass. Keep the upstream patch independent of the fork.
- [ ] Give the fork its own bundle identifier, settings directory and update source before distributing builds. Disable upstream update prompts until fork releases exist.

![Bloodcast calculator on macOS 15](sequoia-calculator.png)

## 2. Make daily shortcuts work

- [ ] Index installed apps and browser PWAs, including per-user application folders. Support aliases and global shortcuts. Launch an installed PWA in its own window and focus it on repeat.
- [ ] Use Accessibility to move the focused window on its current display. With Control-Shift-Command, Left, Right and Down anchor the window left, right and center. Each key cycles width through 1/2, 1/3 and 2/3. Up maximizes within the visible work area. Test multiple displays, minimum sizes and manual resizing.
- [ ] Keep inline math and Enter to copy. Add a currency provider for queries like `200 uah in eur` and `100 USD to CZK`. Configure a default target, rate source and refresh interval. Cache timestamped rates locally, show stale data offline and handle missing pairs without guessing. Test cross rates and rounding with fixed quotes.

## 3. Extend script commands

- [ ] Support aliases, separate arguments, stdin, output, errors, timeouts and cancellation. Never interpolate search text into shell source. Run only on explicit selection.
- [ ] Implement Spotify play/pause, next, previous, volume up/down and now playing with `sp`, `spn`, `spp`, `spu`, `spd` and `spnow`.
- [ ] Add `pw` with secure randomness and a concealed clipboard item. Clear it after 90 seconds only if the pasteboard has not changed. Verify it never enters history.
- [ ] Keep the built-in Empty Trash command. Verify that Cancel is the default and test cancellation without deleting files.

## 4. Protect clipboard history

- [ ] Bind Shift-Command-V. Support search, paste, pause, exclusions by app and deletion. Respect transient and concealed values, including late privacy markers.
- [ ] Offer encrypted local storage with a Keychain key and optional 90-day retention. Keep memory-only mode. Verify expiry and deletion after restarting.

## 5. Add AI actions for selected text

- [ ] Capture the selection and remember the original app. Prototype translation to English, Ukrainian and Slovak plus grammar correction in the original language.
- [ ] Define a versioned JSON protocol over stdin and stdout for previews, actions, errors and cancellation. Keep provider credentials outside scripts and logs. Send text only on explicit invocation.
- [ ] Preview the result. Offer copy, replace and cancel. If the selection changed, offer copy only. Test missing permissions, network failure and focus changes.

## 6. Switch one Mac at a time

- [ ] Package shared settings and commands through chezmoi. Keep credentials, history and permissions machine-local.
- [ ] Pilot on the newer Mac, then the older one. Compare startup, idle memory, search latency and shortcut conflicts. Keep the previous launcher available until each workflow passes on each Mac.
