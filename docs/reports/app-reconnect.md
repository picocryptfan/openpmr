# app-reconnect-1: the app's cable update reaches the end by itself

Brief `docs/briefs/app-reconnect-1.md`. Branch `app-reconnect`. Fix 0eb3787c.

- **Cause** (in the page, not in `serial.rs`): `web/dfu-ui.js` line 389 gave the update `reconnect: () => (window.pmrApp && navigator.serial ? window.pmrApp.reconnect() : Promise.resolve(false))`, and line 119 had the same gate. The app's WebKitGTK page has no `navigator.serial`, so in the app the update never tried to reconnect. `link()` waited 30 s, then stopped at "waiting". Behind that, `web/app.js` `connect()` (line 95) sent STATE_GET and the stream subscriptions right after HELLO. The writer answers those with ERROR 7, so a reconnect would have closed the session anyway. And `dfu-ui.js` only got a session through `pmrViews.connected()`, which must not run on the writer.
- **Fix**: new `web/relink.js` (in `index.html`). `reconnect()` finds the port by USB ids and serial number, as the bridge reports them. `startUp()` sends no start-up requests to a HELLO_ACK with release "updater". The update now takes its session and reconnect from `window.pmrApp`, with no `navigator.serial` gate. `app.js` uses these; `pmrApp.session()` is new. `linkCapMs` is now 60 s (was 30 s). The backup, the unfinished-write mark, "Continue the update" and `dfu.js` are unchanged.
- **Tests** (`web/test/serial-update.test.js`, 2 new):
  - The hand-over in the app: the port goes for 1.5 s and comes back as the writer (bit 28 only, ERROR 7 to everything but HELLO, PING, BYE and 0xB8-0xBF). The erase takes 2.5 s. A second radio with the same ids is on the bus. The port goes again at the restart. This test fails with the old start-up and with the old `navigator.serial` gate.
  - Reconnect with no `navigator.serial`, the 60 s wait, matching by ids and serial: fails with the old gate and with the old 30 s cap.
- **Brief vs code**: test.6's confirm is the 5 s notice. It goes ahead by itself, and any key stops it (`fwupdate.py` line 370). A ▶ key row during the notice cancelled the first try; nothing was written. The runs press ▶ only to grant control before the backup.
- **Device runs** (`node run.js` from the job folder, with the app's oproto, link, relink and serial-update over `/dev/ttyACM*`, FW-NEW.bin, image sha256 40d3ecbc46621318…):
  1. Repro (21:56 UTC), run the way the app ran before the fix: the port went at 12.6 s, then "waiting" at 42.7 s. The fixed reconnect and "Continue the update" then reached the writer on ttyACM1 (HELLO only), wrote the image, found the radio again on ttyACM2 and showed Done at 53 s. Hash read back: match.
  2. Full 1 (21:57:45): port gone at 12.5 s and back 1.2 s later as the writer, erase 8 s, Done at 31.4 s, hash read back: match. Diag: no problems. verify-protected: sectors 0, 14 and 15 match.
  3. Full 2 (21:58:36): the same timings, Done at 31.4 s, hash match, diag no problems, verify-protected match.
  The radio ends on 1.0-beta1-test.6, out of its writer. No TX.
- **Checks** on 216c5626 (the same code as 0eb3787c): `node --test web/test/` 255/255 pass. `web-smoke` all passed, no FAIL. `app/src` unchanged, so no `cargo test`.

Next: after the restart, the new firmware didn't answer its first HELLO, about 2.5 s after its port came back. The retry worked, but in the app the status line will show "did not answer HELLO" once. Treat that as a quiet retry (next review). The owner can try "Update the radio" in a rebuilt app package (the coordinator builds it).
