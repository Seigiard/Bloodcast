# Bloodcast fork roadmap

Build a small launcher in Blood for Apple silicon Macs running macOS 15 and later. Keep the search loop local. Use scripts for one-shot actions and add a plugin protocol when a command needs an interactive preview.

Keep currency conversion and AI independent. The launcher owns input, result rendering and action dispatch. Each provider owns its settings and data. Validate the shared interface with both use cases before stabilizing it.

## Upstream candidates

Start with configurable application folders. Discuss each new feature in an upstream issue before submitting a focused PR, as requested in CONTRIBUTING.md. Propose script arguments and output separately. Keep personal commands and provider choices in the fork.

## 1. Ship one app for both systems

- [x] Build with a recent SDK and a macOS 15 deployment target. Use native Liquid Glass when available and the existing Blood controls otherwise.
- [x] Run the same executable on macOS 15 and 27. All 57 UI checks passed on both systems with the screens unlocked.
- [ ] Verify real paste permissions and global shortcut registration outside the self-check sandbox.
- [ ] Give the fork its own bundle identifier, settings directory and update source before distributing builds. Disable upstream update prompts until fork releases exist.

![Bloodcast calculator on macOS 15](sequoia-calculator.png)

![Bloodcast calculator on macOS 27](macos-27-calculator.png)

## 2. Make daily shortcuts work

- [ ] Let users add and remove application search folders in Settings. Preserve the current defaults. Refresh results after changes and deduplicate overlapping folders. Treat browser-installed `.app` bundles like other applications. Verify discovery, launch and refocus with a PWA in a custom folder.
- [ ] Support aliases and global shortcuts for indexed applications.
- [ ] Use Accessibility to move the focused window on its current display. With Control-Shift-Command, Left, Right and Down anchor the window left, right and center. Each key cycles width through 1/2, 1/3 and 2/3. Up maximizes within the visible work area. Test multiple displays, minimum sizes and manual resizing.
- [ ] Keep inline math and Enter to copy. Add a currency provider for queries like `200 uah in eur` and `100 USD to CZK`. Configure a default target, rate source and refresh interval. Cache timestamped rates locally, show stale data offline and handle missing pairs without guessing. Test cross rates and rounding with fixed quotes.

## 3. Extend script commands

- [ ] Support aliases, separate arguments, stdin, output, errors, timeouts and cancellation. Never interpolate search text into shell source. Run only on explicit selection.
- [ ] Implement Spotify play/pause, next, previous, volume up/down and now playing with `sp`, `spn`, `spp`, `spu`, `spd` and `spnow`.
- [ ] Add `pw` with secure randomness and a concealed clipboard item. Clear it after 90 seconds only if the pasteboard has not changed. Verify it never enters history.
- [ ] Keep the built-in Empty Trash command. Verify that Cancel is the default and test cancellation without deleting files.

## 4. Protect clipboard history

- [ ] Bind Shift-Command-V. Support search, paste, pause, exclusions by app and deletion. Respect transient and concealed values, including late privacy markers.
- [ ] Keep the existing 60-entry in-memory history for the first release. Evaluate encrypted storage only if history must survive restarts. Decide entry limits and expiry separately if persistence is added.

## 5. Add AI actions for selected text

- [ ] Capture the selection and remember the original app. Prototype translation to English, Ukrainian and Slovak plus grammar correction in the original language.
- [ ] Define a versioned JSON protocol over stdin and stdout for previews, actions, errors and cancellation. Keep provider credentials outside scripts and logs. Send text only on explicit invocation.
- [ ] Preview the result. Offer copy, replace and cancel. If the selection changed, offer copy only. Test missing permissions, network failure and focus changes.

## 6. Switch one Mac at a time

- [ ] Package shared settings and commands through chezmoi. Keep credentials, history and permissions machine-local.
- [ ] Pilot on the newer Mac, then the older one. Compare startup, idle memory, search latency and shortcut conflicts. Keep the previous launcher available until each workflow passes on each Mac.
