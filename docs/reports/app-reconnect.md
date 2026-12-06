# app-reconnect-1: the app's cable update reaches the end by itself

Brief `docs/briefs/app-reconnect-1.md`. Branch `app-reconnect`.

- **Cause** (two faults, both in the page, none in `serial.rs`): `web/dfu-ui.js` gave the update `reconnect: () => (window.pmrApp && navigator.serial ? ... : false)` (line 389, and the after-update reconnect at line 119): the app's WebKitGTK page has no `navigator.serial`, so in the app the update never reconnected; `link()` waited its 30 s and stopped at "waiting". Behind it, `web/app.js` `connect()` (line 95) sent STATE_GET and the stream subscriptions right after HELLO; the writer answers those with ERROR 7, so even a reconnect would have closed the session. And `dfu-ui.js` took its session from `pmrViews.connected()`, which a writer-only connect must not call.
- **Fix** (0eb3787c): `web/relink.js` holds the reconnect (the port by USB ids and serial number), `startUp()` (no start-up requests to a HELLO_ACK with release "updater"), and the update's session and reconnect from `window.pmrApp` with no `navigator.serial` gate. `app.js` uses them; `pmrApp.session()` gives the update the page's session on the writer; `linkCapMs` 30 s to 60 s. Backup, the unfinished-write mark, "Continue the update" and `dfu.js` unchanged.
- **Tests** (`web/test/serial-update.test.js`): the cable hand-over in the app (port gone 1.5 s, back as the writer with bit 28 only, ERROR 7 to all but HELLO/PING/BYE/0xB8-0xBF, erase 2.5 s, a second radio of the same ids on the bus, the restart gone again): fails with the old start-up (ERROR 7) and with the old `navigator.serial` gate. The reconnect/60 s test: fails with the old gate and the old 30 s cap.
- **Device runs**: pending.

Next: the repro run (`$CLAUDE_JOB_DIR/tmp/ar-run/run.js repro`), then two full runs, diag and verify-protected after each.
