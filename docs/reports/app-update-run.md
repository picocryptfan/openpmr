# Report: app-update-run (the packaged app's radio update, and the first HELLO after the restart)

21 Dec 2026, branch `app-update-run` from master 642cfbdf. Job 1 of the USB control plan (#237). Host part only: no radio.

## What changed (commit ab38d03c)
- **The first HELLO after the restart.** Already a quiet retry on master: d26d118e (7 Dec, the day after `app-reconnect.md` was written) made `pmrApp.reconnect()` connect with `quiet: true`, so a failed try says nothing and keeps its failure for `pmrApp.why()`, and `relink.test.js` covers it. What was still wrong: the cap's message. After UPDATE_END, `SerialUpdate.link()` gave up with the "link was lost ... Continue the update" text (kind `waiting`), so the "hasn't come back after the update" message in `drive()` could never show while the port stayed down. Now, once the quiet tries after the restart run to the cap (`doneMs`, 120 s), the update stops once with "The radio hasn't come back after the update. Turn it off and on, then press Connect." plus "The last try: ..." from the new `why()` option, kind `check`. `dfu-ui.js` passes `pmrApp.why()` in.
- **The packaged app's writes.** `NativeTransport.write()` sent each frame as its own `serial_write` call without waiting for the one before. Tauri runs each async command as a task of its own (`tauri-2.13.0/src/ipc/mod.rs:340-345`, `respond_async` calls `async_runtime::spawn`), so two writes in flight have no order guarantee, and the update keeps 16 chunks in flight on USB. Under node the transport wrote in order, which is why the node-driven runs could not show it. Writes now go through a promise chain: one `serial_write` at a time, in the order sent; a failed write still reports `lost`, and writes after a close are dropped. Whether the packaged app ever did reorder frames on the radio is not known: no packaged-app update has been run. The cost of one call at a time over 16 is not measured.
- Unchanged: `app/src/` (so no `cargo test`), the writer, the protocol, the button-to-writer path (`dfu-ui.js` builds `SerialUpdate` with the page's session and reconnect in both the app and the browser; no other difference found).

## Tests
- New, each failing on the base (31/33 pass in the three files before the fix, 33/33 after):
  - `native-transport.test.js`: "writes reach the bridge one at a time, in the order sent" (before: 16 writes in flight at once).
  - `serial-update.test.js`: "the new firmware never answers after the restart: the quiet tries run to the cap, then one message with the last try" (before: the `waiting` text).
- New, passing before and after (a guard): "the new firmware ignores its first HELLO after the restart: a quiet retry, then Done" (the fake radio drops the new firmware's first HELLO, as seen on 6 Dec).
- `node --test web/test/` on ab38d03c: 335/335 pass. No `cargo test`: no Rust change. No full host suite (the merge-check queue runs it).

## Build (not run: a merge check was running at 14:24 UTC, and the build waits for it)
- `cd ~/Work/pmr171-wt/app-update-run/app && ../tools/capped.sh 8G cargo tauri build` (as `appshell.md` built it, about 9 min). Targets in `tauri.conf.json`: deb and appimage. Where they land: Tauri's usual `app/target/release/bundle/deb/` and `bundle/appimage/`, not checked on this build. Don't commit them; delete `app/target/` after.

## Radio steps for the coordinator (3)
Each in the packaged app, the radio on our firmware with bit 28, a backup taken first, receive only.
1. **One update.** "Update the radio" with a known image. Passes: Done shown with no press after the 5 s notice; the release name shown is the image's; no "did not answer HELLO" line in the status; the hash read back (UPDATE_GET) matches the file's SHA-256; an SWD read of sectors 0, 14 and 15 matches the read from before.
2. **Cable pulled at about 30 %.** Pull the USB cable at about 30 % of the write, wait 10 s, plug it back, press "Continue the update". Passes: the waiting message while the cable is out (not a failure); the write resumes at the radio's next offset (not 0); Done and the hash read back match, as in step 1.
3. **App closed mid-write.** Close the app at about 30 %, reopen it, Connect, press "Continue the update". Passes: the radio's writer still waiting on reopen; the write resumes at its next offset; Done, the hash read back match, and sectors 0, 14 and 15 match.

## Review of #240: the findings (commit 747ca4e5)
1. High, fixed: Disconnect dropped PTT off and BYE. `NativeTransport.close()` now waits for the frames queued before it, 2 s at most (`drainMs`), then closes the port; a lost port drops them. Past the cap, `close()` resolves false, the session closes as 'stuck', and the page says the radio may not have heard transmit off. Other paths that send then close (take-back, a failed connect, the update's restart) go through the same `close()`. Web Serial is unchanged: its writes go to the stream at once, as on master; not run in a browser here. Tests, failing before: "a close right after writes", "a close whose queue never drains", "Disconnect right after PTT on: PTT off and BYE reach the port before it closes".
2. Medium, fixed: "Turn it off and on" now only when the writer's last state was vectors or done; otherwise the link loop's waiting message ("Continue the update") stands. Test, failing before: "the cable out right after UPDATE_END and never back". Not changed: the `doneMs` check with the link up (`this.now() > this.doneEnd` in `drive()`) still says turn it off whatever the state; for the next review.
3. Medium, fixed: `R.single` in `relink.js` shares one reconnect in flight, used by `app.js` `reconnect()` (and the test rig); a failed `connect()` now closes its own session, not the page's current one. Test, failing before: "one reconnect at a time". `app.js` itself has no test harness, so its wiring is checked by reading only.
4. Low, not reproduced, not changed: "one slow window" (ACKs held 1.5 times `ackMs` at chunk 20) passes before and after; kept as a guard. Whether a longer or repeated hold counts a clean link as noisy is not known.
5. Low, not changed: no time-out on the write chain itself (Rust `tcdrain`); the 2 s cap only bounds Disconnect's wait in the page, and `serial_close` can still wait on the port's mutex.
- Tests on 747ca4e5: `node --test web/test/` 341/341; `node tools/web-smoke.js` 37 ok, 1 fail, the base's known one ("the radio's menu reads into the Settings view"). No `cargo test`: no `app/src/` change. Default chosen: `drainMs` 2000.

## Next
The coordinator builds the package (command above) and runs the three radio steps. Then the plan's job 2 (drop-webusb).
