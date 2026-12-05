# webupd-1: the app updates the radio over its own link, the ROM updater kept as the fallback

Agent: pmr171-dev, Opus high (the app's path that writes the radio's flash). Call budget 40, hard: 6 for reading, 22 for the code and tests, 8 for the checks, 4 for the report. `node --test web/test/` about 15 s, `tools/web-smoke.js` about 1 min. A merge check is running as you start: before any test or smoke run, wait until `pgrep -f tools/merge-check.sh` prints nothing, in calls of at most 280 s (they count in the budget). Written 5 Dec 2026 06:20 UTC by the coordinator. Past about 150k tokens of context with work left: commit, push, write what's left at the end of the report and stop.

The owner (5 Dec 2026): "Make it seamless for the user. Always.", "Make it easy for me as if I'm someone else who doesn't know", and of the WebUSB updater: "I don't want to connect that way anymore". The design is `docs/serial-update.md` (§3-§5 are this job; §4 has the messages). Job 2's web codec for 0xB8-0xBF is merged (`docs/reports/updproto.md`). The radio's side is being written now (updglue: FLASH_READ, UPDATE_GET, UPDATE_BEGIN and the confirm; fwprog: the writer). Test against a fake radio until both land.

## Start

Worktree `/home/user/Work/pmr171-wt/webupd`, branch `webupd` (main fbec217c). Read by grepping and reading ranges only: `web/dfu.js` (its pure parts: `checkImage`, `backupVerdict`, `planBackups`, `pruneBackups`, the kept-backup store, the unfinished-write mark), `web/dfu-flow.js` and `web/dfu-ui.js` (the guided steps), `web/link.js` and the session (HELLO_ACK's capability bits), the web codec's update messages, `web/test/dfu.test.js`'s fakes, `tools/web-smoke.js`.

## What to do

1. **`web/fwimage.js`**: move `dfu.js`'s pure parts there, used by both paths; `dfu.js`'s behaviour and its tests unchanged.
2. **The serial path** behind the same "Update the radio" button, chosen by itself when HELLO_ACK has bit 28; else the ROM updater flow as now. Steps as the user sees them: back up (FLASH_READ over the open link, sector by sector, skipping the blank ones UPDATE_GET reports, into the same kept-backup store, with the same verdicts and pruning), write (the mark set, UPDATE_BEGIN, "press ▶ on the radio", the chunks with a window of 16 on USB and 4 on Bluetooth and the progress, UPDATE_END), done (reconnect after the restart by itself, HELLO_ACK's release name and UPDATE_GET's hash checked, the mark cleared). Every refusal shown in plain words from its reason code. A lost link mid-write: "the radio is waiting", and "Continue the update" resumes at the radio's next offset with the same image (kept until done). No SWD, docs paths or ids in the main flow.
3. **Backup by itself**: when the radio answers FLASH_READ (even without bit 28), the backup step uses it, so a backup no longer needs the ROM updater.
4. **Tests**: a fake radio in `web/test/` that follows the writer's rules (`firmware/fwwriter/fwwriter.c`: chunks in order, the ACK's next offset, the states and reasons) and the link's drops; tests for the order, the window, bad CRC and offset replies, resume, refusals, the backup's skipping and verdicts, and the fallback to the ROM flow without bit 28. `tools/web-smoke.js` still passing.

## Leave alone

Firmware and `uhsdr/`, `web/dfu.js`'s safety for the ROM path (sectors 1-9 only, the image checks, the vector table last, read-back), `tools/swd/`, `STATUS.md`, `docs/status-archive.md`, `docs/tester-guide.md`. No device, no `openocd`, no USB serial port, no key-up. Every test, simulator and runner goes through `tools/capped.sh`. A program that crashes once is a finding: fix the cause first, never in a loop. Stop every run and waiter you start. Scratch goes under `$CLAUDE_JOB_DIR/tmp/wu-*`, never `/tmp`.

## Checks

- `node --test web/test/` through `tools/capped.sh`: rc 0, with the count and the names of any failing;
- `node tools/web-smoke.js $CLAUDE_JOB_DIR/tmp/wu-smoke` through `tools/capped.sh`: no FAIL, with its ok count.

Commit and push after each step.

## Report

`docs/reports/webupd.md`, at most 20 lines: the steps as the user sees them, what moved to `fwimage.js`, the fake radio, the tests with counts, what the device runs must check, Next. Commit it alone. Push the branch. Hand back at most 4 lines.
