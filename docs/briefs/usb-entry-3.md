# usb-entry-3: build the bool fix, remove the new warning, panelsim 41/41

Agent: pmr171-dev, Opus high (a reset path on the owner's radio). Call budget 26, hard: 3 for reading, 15 for the builds and their waits, 4 for the warning and panelsim, 4 for the report. Run times: each build takes 3-6 min, longer while another job holds the shared lock, and panelsim takes about 5 min. Run each one detached and wait in calls of at most 280 s; those waits count in the budget. Written 4 Dec 2026 00:15 UTC by the coordinator. If you pass about 150k tokens of context with work left: commit, push, write what's left at the end of the report and stop.

## Start

Worktree `/home/user/Work/pmr171-wt/usb-entry`, branch `usb-entry`: main e82ef071 or later, fork (`uhsdr/`) b4d6c411 or later. Read the "usb-entry-2" section and its Next in `docs/reports/usb-entry.md`. The session crashed while usb-entry-2 ran: a runaway test in another job filled memory, and the system's out-of-memory killer stopped everything. That is why one panelsim and a build chain died with empty logs.

## What to do

1. Build `firmware-pmr171` on the bool fix. If it still shows 38 warnings, find the one this branch adds by comparing the warning lines with master's build (`/home/user/Work/pmr171-open-source`, the merge check's build logs). Fix it in the code, without a pragma or a flag.
2. Run panelsim and get 41/41. Name each scene the new SET row changes and say whether the change is intended.

## Leave alone

`web/`, the store's format, `tools/swd/`, the expander's band select and the clocks. Sectors 0, 14 and 15 and the serial EEPROM: never erased or written. No device, no `openocd`, no USB serial port, no key-up. Don't touch `STATUS.md`. Scratch under `$CLAUDE_JOB_DIR/tmp/u3-*`, never `/tmp`. Before you hand back, check by process list that nothing you started is still running.

## Checks

Run every test and simulator through the memory cap. A run the cap kills is a failure to report; don't raise the cap.
- `tools/build-uhsdr.sh firmware-pmr171`, then `firmware-pmr171-rx`, then `both`, once each: rc 0, warnings 37, 37 and 38, and no bool order FAIL. Never start two.
- `tools/check-pmr171-layout.sh` on each pmr171 ELF: quote the result lines and bank 1 free.
- `/home/user/Work/pmr171-open-source/tools/capped.sh ~/Work/.venv/bin/python -I tools/panelsim/check.py`: rc 0, 41/41.
- `/home/user/Work/pmr171-open-source/tools/capped.sh make -s -C firmware check test`: only if a file it compiles changed.

Commit and push after each fix, in both repositories where both change.

## Report

Add a section "usb-entry-3" to `docs/reports/usb-entry.md`, at most 10 lines:
- the warning: what it was and the fix;
- panelsim's changed scenes;
- each check with its result;
- Next.

Commit the report alone and push the branch in both repositories. Hand back at most 4 lines.
