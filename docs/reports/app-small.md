# app-small: the WSPR beacon in the app, and small app faults (25 Dec 2026)

Branch `app-small`, from `origin/batch-12d` at 8ca57f86e. No firmware code, nothing on the radio.

1. **WSPR view: built** (Digital, WSPR; ac51c4715 and the commit after it). The brief was right: nothing in the app started or stopped a beacon.
   - `web/wspr.js` holds the words and choices, `web/wspr-ui.js` the view. A start asks once with the power, the dial, how often and for how long. Defaults: 1 W and 2 hours, as the radio; one slot in 10, the least it can send. The radio's own figures replace them when it reports them. Its set tone is kept.
   - One more control than the brief named: Band, which sets WSPR mode and that band's dial, because the mode list is not shown on this page and a start needs both. Set clock is there for the same reason.
   - Refused in words: TX lock (the radio's own reason), listen-only or a guest, and a receive-only build. A receive-only build doesn't report the bit, so the view is empty and says why; ERROR 14 has its words too.
   - The bar's red button and Esc stop it, a waiting one too ("Sending WSPR beacons. Stop"), as FT8's do. A start still in the queue is taken back.
   - The page starts one only from a press: the test pulls the link while a beacon is on, connects again, runs 5 minutes and counts no new start.
2. **Receive panel: fixed**, one row each at 1280, 1024 and 390 px. The four labels had no layout of their own. App volume has the same rows. The browser check now measures all three widths.
3. **Guest list: the two rows added** (c4b7ed948, `LETS_IN` in `app/src/hub.rs`: 16822 RS-232 CAT, 17201 USB control). The settings files' own list (`STARTS_TX`, `web/settings.js`) had both already.
   - The radio has no such list: `pmr171_oproto_glue.c` hands SET_VALUE from any client in control to the menu. It can't tell a guest: it sees only the app's own link. So the app's hub is the one place that refuses.
   - No code on this branch attaches a guest yet (`Role::Remote` is used by tests only), so the changelog doesn't name it.
4. **Bluetooth prompt: on the radio's own screen, left alone.** "Allow this Bluetooth device to control and transmit?" is drawn by `pmr171_oproto_glue.c` from line 640 (`PANEL_LINE`), over the scope. The app has no pairing prompt. Whether it covers the Reset store and model questions was not checked on a radio or in panelsim.
5. **Docs**: manual 07 and 08, the changelog, `web/README.md`.

One test's wording changed: `txstop.test.js` line 80 used 'wspr' as its example of an unknown source, and it is a real one now. It uses 'morse'; what it asserts is the same.

A fault found in the first pictures and fixed: with `wspr.js` loaded after `demo.js`, Try the demo pressed before the page had finished loading failed with "require is not defined". It now loads first, and a test holds the order.

## Tests
On b2174cb91 (only this report changed after it):
- Web tests: 920 passed, 0 failed. The run before it was cut off by its own 110 s limit on the loaded computer (load 15 to 25), with three files unfinished and one failure in `stops.test.js` ("a stop goes out at once with three requests ahead of it: the sound's": the sound read off, not on). It passed in the full rerun; why it failed is not known.
- Browser check (`tools/web-smoke.js`): 52 passed, 0 failed. New: the Receive panel at the three widths, the WSPR view.
- App (`cargo test`): 121 passed, 0 failed. The two tests of the guest's rows are among them.

## Not tested
A real radio, and the Tauri window (the confirm is the browser's own, as Settings uses).

## Pictures
`~/.local/state/openpmr/jobs/app-small/`: `receive-1280|1024|390.png`, `wspr-1280|1024|390.png`, `wspr-1280-missing.png`, `wspr-390-foot.png`.
