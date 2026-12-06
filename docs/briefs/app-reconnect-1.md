# app-reconnect-1: the app's cable update reaches the end by itself

Agent: pmr171-dev, Opus high (the app's path that writes the radio's flash). Call budget 45, hard: 6 for reading, 12 to reproduce on the radio, 14 for the fix and its tests, 13 for the device runs, the checks and the report. Run times: `node --test web/test/` about 25 s, `node tools/web-smoke.js` about 1 min, an update over the cable about 1 min, `cargo test` in `app/` about 2 min. Written 6 Dec 2026 22:20 UTC by the coordinator. Past about 150k tokens of context with work left: commit, push, write what's left at the end of the report and stop.

## What happened (6 Dec 2026, the app as its own program on Linux, `app/`, Tauri 2)

The radio ran 1.0-beta1-test.6. The owner pressed "Update the radio", which backed up the radio and sent BEGIN. The radio showed its 5 s notice and handed over to its writer at about 20:15 UTC. The radio's port came back at 20:15:44 as `/dev/ttyACM0`, with the same USB ids (5680:5740, serial `...2A`). The app never opened it again: at 20:19 it held no tty, and the radio's screen said "WAITING FOR THE APP". `pmr171 fw status` said `updater, serial update yes`, state receiving, next 0x0 of 0x1167a0. `pmr171 fw update --no-backup --release 1.0-beta1-test.6 FW-NEW.bin` (the CLI in `pmr171/`, run with `~/Work/.venv/bin/python -m pmr171`) carried on at once and finished: hash matched, diag clean. So the radio's side works. The fault is in the app.

## Start

Worktree `/home/user/Work/pmr171-wt/app-reconnect`, branch `app-reconnect` (main ee3f55f9). Read by grepping and reading ranges only:
- `web/app.js` `connect()` and `reconnect()` (about lines 54-143): what it sends after HELLO, what makes it drop a radio;
- `web/serial-update.js` `link()` (94-104; `linkCapMs` 30 s) and how a lost link turns into "waiting";
- `web/link.js` `NativeTransport` (about 300-330) and how it notices a lost port;
- `app/src/serial.rs`: `serial_find`, `serial_open` (exclusive open?), the read thread, `serial_close`, the `Ports` map after a port goes away;
- `web/dfu-ui.js`: the serial flow (`openSerial`, `updWrite`, its `reconnect`, about lines 118 and 197-300);
- `docs/serial-update.md` § the writer: it answers HELLO (capability bit 28 only, release "updater"), PING, BYE and the update messages; anything else gets ERROR 7 (busy);
- the CLI's `UsbReopener` in `pmr171/pmr171/`, which does this right on the radio.

Things to rule in or out, from the code and then on the radio: the old session still reads as connected, so `reconnect()` returns at once; `connect()` rejects or drops a radio whose HELLO_ACK has only bit 28 or release "updater", or takes the writer's ERROR 7 answers to its start-up requests (state, menus, control) as fatal; `link()`'s 30 s runs out before the writer's port is back (the erase takes about 8 s), and the app then waits for a press instead of trying again; on the Rust side `serial_open` fails on the new node (exclusive lock, a stale `Ports` entry), or `serial_find` misses it.

## What to do

1. **Reproduce on the radio with the app's own code.** Write a Node script (scratch, under `$CLAUDE_JOB_DIR/tmp/ar-*`) that loads `web/oproto.js`, `web/link.js` and `web/serial-update.js` with a transport shaped like `NativeTransport`, over the tty (`stty -F <port> raw -echo` and Node's `fs`, reopening by USB ids from `/sys` or `udevadm`, as `serial_find` would). It runs the same flow the page runs: backup, write `~/Work/rc/1.0-beta1-test.6/out/FW-NEW.bin`, accept on the radio, reconnect, done. Accept with the SWD key row in the same command, from a thread once the BEGIN is sent: `python3 -I tools/swd/run.py key --write --key 6` (▶), as `/home/user/.claude/jobs/8d7d82b5/tmp/setlink.py` does. Say where it stops. If the script can't reproduce it, the fault is in the native layer (`serial.rs`, `NativeTransport`): test that with `cargo test` and a Rust test of reopen after the port goes.
2. **Fix it** so the update reaches "Done" with no press after the radio's ▶. That means seeing the port go, finding it again by USB ids (and serial number) for as long as the writer can take (erase and enumeration: allow at least 60 s), opening it, HELLO, and going straight on with the update messages. It must not ask for control or state from the writer. It must handle the radio's restart at the end, from the writer back to OpenPMR, the same way. Fix the browser path too if it shares the fault. "Continue the update" stays for a cable that comes out.
3. **Tests**: host tests with the fake radio doing the real hand-over: the port goes for 1-3 s and comes back as "updater" with bit 28 only, answering ERROR 7 to anything but HELLO, PING, BYE and the update messages, plus an erase delay. Each must fail before your fix. Add a Rust test if the fault was there.
4. **On the radio**: the Node script runs a full update to "Done", twice, with the hash read back. After each, run `python3 -I tools/swd/run.py diag ~/Work/rc/1.0-beta1-test.6/fw.1.elf` and `verify-protected`.

Keep `web/dfu.js`'s and the writer's safety as they are. Keep the backup before a write, the unfinished-write mark and "Continue the update".

## The radio

The coordinator tells the owner to close OpenPMR before your device runs: check that no process holds the port (`fuser` on the tty) before each run, and stop if one does. Volume stays muted (it is: `ts` word +8 low byte 0x00). Write only through the radio's own update path (the app's code or the CLI), never `openocd` writes; sectors 0, 14 and 15 and the serial EEPROM are never written. No TX, no key-up. If a run leaves the radio in its writer, finish it with the CLI command above before you hand back.

## Leave alone

Firmware and `uhsdr/`, `tools/swd/` (use it, don't change it), `STATUS.md`, `docs/status-archive.md`. Don't build or install the app package (the coordinator does). Scratch goes under `$CLAUDE_JOB_DIR/tmp/ar-*`, never `/tmp`. Every test and runner goes through `tools/capped.sh`. A program that crashes once is a finding: never run it in a loop. Stop every run you start; never hand back with one going.

## Checks

- `node --test web/test/` through `tools/capped.sh`: rc 0, with the count and the names of any failing;
- `node tools/web-smoke.js $CLAUDE_JOB_DIR/tmp/ar-smoke` through `tools/capped.sh`: no FAIL;
- `cargo test` in `app/` (as `tools/merge-check.sh` runs it), if `app/src` changed;
- the two device runs to "Done", with the read-back hash, diag and verify-protected.

Commit and push after each step.

## Report

`docs/reports/app-reconnect.md`, at most 20 lines: the cause (with the line), the fix, the tests and whether each failed before, the device runs with their times and hashes, Next. Commit it alone, push the branch. Hand back at most 4 lines.
