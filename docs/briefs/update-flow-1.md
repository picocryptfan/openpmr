# update-flow-1: updating the radio from the app, one plain step at a time, the firmware built in

Agent: pmr171-dev, Opus high (the app's path that writes the radio's flash). Call budget 40, hard: 6 for reading, 20 for the flow, 6 for the start scripts and the package, 8 for the checks and the report. Run times: `node --test web/test/` about 15 s, `tools/web-smoke.js` about 1 min. Written 5 Dec 2026 05:10 UTC by the coordinator. Past about 150k tokens of context with work left: commit, push, write what's left at the end of the report and stop.

The owner (5 Dec 2026), after the first cable update worked: "it has to be more simple or more step by step in the next version". Then: "I don't want to connect that way anymore. Connect on radio doesn't show up and its clunky", "Make it easy for me as if I'm someone else who doesn't know", and "Make it seamless for the user. Always." What tripped them up: they had to find `FW-NEW.bin` in a folder they couldn't see; Write stayed grey with no reason given; they pressed "Connect to the updater" before the radio was in it, which gave only "no devices found"; the status line still said "Back up the radio next" after the backup; and the text talks about SWD, `docs/device-runs.md` and USB ids.

## Start

Worktree `/home/user/Work/pmr171-wt/update-flow`, branch `update-flow` (main ccccc546: master and the start-rule branch, whose `start-linux.sh` now offers to install the udev rule). Read by grepping and reading ranges only: `web/dfu-ui.js` (182 lines), the `#dfu` section of `web/index.html`, `web/dfu.js`'s exports, `web/test/dfu.test.js`'s fakes, `tools/tester/start-linux.sh`, `start-windows.ps1`, and `tools/tester-zip.sh`.

## What to do

1. **One guided flow** behind one button, "Update the radio". Show one step at a time with one main button each, in plain words, and say what to do on the radio:
   restart into the updater (▶ on the radio; the app waits for the serial port to go, then for the updater to appear) →
   connect to the updater (with `navigator.usb.getDevices()` when this browser has seen it before; else one picker filtered to the updater, with a sentence saying what to pick) →
   back up (by itself: kept in the browser and saved to Downloads without a click) →
   write and check →
   done (the radio restarts, and the app connects to it again by itself).
   Every disabled button says why. A step can't be pressed before the one it needs. "Leave without writing" is always there, and so are the recovery words when a write didn't finish.
2. **The firmware built in**: the package carries its firmware, with a small manifest (version, size, SHA-256) the page fetches. The flow offers that build by name and version, with nothing to pick. "Use another file" (your own backups, other versions) stays, as a small link. Put it where the start scripts' server can serve it: for example `tools/tester-zip.sh` copies `FW-NEW.bin` and `manifest.json` into `app/firmware/`. Say where in the report.
3. **A browser profile that lasts**: the start scripts now make a new profile every launch and delete it on exit. That loses the radio's permissions and the backups kept in the browser. Use a fixed folder instead: `${XDG_DATA_HOME:-$HOME/.local/share}/OpenPMR/browser` on Linux and `%LOCALAPPDATA%\OpenPMR\browser` on Windows.
4. **Words**: no SWD, no docs paths and no USB ids in the main flow. Put them under a "Details" fold for those who want them.
5. **Tests**: unit tests for the flow's steps against the fakes in `dfu.test.js` (the order, the guards, the disabled reasons, the built-in image's checks), and `tools/web-smoke.js` still passing. If it is cheap, add a walk of the new flow to the smoke test with a fake updater.

Keep `web/dfu.js`'s safety exactly as it is: sectors 1-9 only, the image checks, the vector table written last, everything read back, and never sector 0, 10-15 or the option bytes. Keep the kept-backup list and the unfinished-write marker.

## Leave alone

Firmware and `uhsdr/` (another job, update-confirm, is changing the radio's side), `tools/swd/`, `STATUS.md`, `docs/status-archive.md`. Update `docs/tester-guide.md` § "Install by cable" to the new flow, in plain words and at most 12 lines. No device, no `openocd`, no USB serial port, no key-up. Scratch goes under `$CLAUDE_JOB_DIR/tmp/uf-*`, never `/tmp`. Every test, simulator and runner goes through `tools/capped.sh`. A program that crashes once is a finding: never run it in a loop. Stop every run you start; never hand back with one going.

## Checks

- `node --test web/test/` through `tools/capped.sh`: rc 0, with the count and the names of any failing;
- `node tools/web-smoke.js $CLAUDE_JOB_DIR/tmp/uf-smoke` through `tools/capped.sh`: no FAIL;
- `bash -n` on the Linux start script, and a run of it with `OPENPMR_NO_BROWSER=1` that serves the app and the firmware manifest.

Commit and push after each step.

## Report

`docs/reports/update-flow.md`, at most 20 lines: the steps as the user sees them, where the built-in firmware lives, the profile folders, the tests with their results, Next. Commit it alone. Push the branch. Hand back at most 4 lines.
