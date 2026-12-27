# app-ask: the desktop app's questions wait for the answer (25 Dec 2026)

Branch `app-ask` from `batch-12d` (c45577bb0). No radio, USB port or probe was used.

## Was it so in the app's real window
Yes. The app of c45577bb0 ran in its own window on a computer (Linux, GTK's `broadwayd` as the display, no USB or serial devices in reach), with web/demo.js's radio on a pty as a stand-in.
- `window.confirm` gave a promise, and the plugin refused it: "dialog.message not allowed". One press on Start beacons sent the start, with no question shown.
- A reload of the page: no BYE reached the radio and the hub's PING went on until the app closed, 8 s later. In that run a stop for the beacon did get out.
- Same run on bf5d9df44: the question is shown with Cancel focused, Cancel sends nothing, the named button sends one start, and BYE comes with the reload. Changing the view (the address after the #) leaves the link up.
- Pressed in the window: the WSPR start only. The other places are tested over stand-ins. Not tried: the app on Windows and macOS.

## What changed
1. a52b6b2b2, `web/ask.js` and `<dialog id="question">`: the words, a button that names what it does, Cancel focused. Escape, a closed dialog, a browser without `<dialog>` and a second question are a no. No key reaches the page behind it, where Space would key PTT; Escape still reaches the one stop. A press in the first 400 ms is not a yes, so a double click can't answer.
2. a52b6b2b2, every place goes through it: `dfu-ui.js` (5), `stick-ui.js` (1), `settings-ui.js` (3), `wspr-ui.js` (1) and the choice between two radios in `app.js`, which used `prompt`.
3. a52b6b2b2, after the yes the same things must still stand, else nothing is sent and the page says so. Update page: the file, the link, the model, the store, control, the erase tick, the updater's device. Stick: the file and the drive. Settings: the link, control and the row's value.
4. a52b6b2b2, WSPR: the dial is read again after the yes (finding 2), one start for a double press (5), "up to 5 W" and "also with nobody there" (4). Start is shut while a Band change runs, and a Stop pressed after the question opened wins.
5. 19fb19080, a reload ends the old page's link in the app itself (finding 3). A link still opening as the page goes is closed too.
6. bf5d9df44, changelog, manual chapters 2 and 8, `docs/known-issues.md` 44, `web/README.md`.

The native format dialog in `app/src/main.rs` is as it was. No dependency or permission was added.

## Tests, on bf5d9df44
- Web: 949 passed, 0 failed. New: `web/test/ask.test.js` (16) and 5 in `wspr-dash.test.js`. They run the pages with `window.confirm` as the plugin leaves it. One test fails when `confirm`, `alert` or `prompt` is used in `web/` again.
- Browser check (`tools/web-smoke.js`): all passed, 67 checks. 15 are new: the longest question whole in the window at 390, 768, 1024 and 1280 px and at 390 x 480, its name and words for a screen reader, Space, Escape and the yes.
- Cargo: 122 passed, 0 failed.
- Mends undone one at a time in a throwaway copy: 19 of 19 caught (one Rust run hit its 280 s limit while compiling; run again with a longer one, it was caught). `main.rs`'s page-load hook has no unit test; the two window runs show it.
- Tests changed because what they pinned changed: the stock button's test in `serial-update.test.js` (it waits now, same assertions) and the "Send one" words in `wspr-dash.test.js` ("at up to 1 W").

## Known, not changed
- By reading the code: a reload doesn't stop the app's Hamlib server; its link to the radio ends with the page's.
- `window.confirm` in the app is still the plugin's. Nothing in `web/` uses it.

## Next
A review, then the merge into `batch-12d`. No pull request was opened: the brief doesn't ask for one.
