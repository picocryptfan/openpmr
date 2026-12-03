# usb-entry-2: usb-entry builds again (the bool order), panelsim 41/41, and its checks run to the end

Agent: pmr171-dev, Opus high (a reset path on the owner's radio). Call budget 30, hard: about 4 for reading, 8 for the build fix, 4 for panelsim, the rest for the checks and report. The checks take most of the time: panelsim about 5 min, each build 3-6 min, `make check test` 5-15 min. Run each detached and wait in calls of at most 280 s; those waits are in the budget. Written 3 Dec 2026 22:08 UTC by the coordinator. Past about 150k tokens of context with work left: commit, push, write what's left at the end of the report and stop.

## Start

Worktree `/home/user/Work/pmr171-wt/usb-entry`, branch `usb-entry` in main (81c44d89) and the fork (`uhsdr/`, d8148b7a); you carry on from usb-entry. Read `docs/reports/usb-entry.md` whole. The last runner's log is `$CLAUDE_JOB_DIR/tmp/ue-run/run.log`, with the build log `build-firmware-pmr171.log` next to it. It stopped when the session crashed; nothing of it is still running.

The runner found:
- `make check test` rc 0 and pytest 39 passed;
- **`firmware-pmr171` failed, 6 errors.** "Conflicting types" for `Pmr171UiKeys_Event`, `_TakeTurn`, `_Covers`, `Pmr171UiApps_Up` and `_Key`: `bool` means two things in one file. The build's "bool order check" fails on `pmr171_oproto_glue.c`, `pmr171_uikeys_glue.c` and `pmr171_uiapps_glue.c`, with the headers pulled in after `<stdbool.h>`;
- **panelsim rc 1, 2/41 scenes**, on the same conflicting declaration.

## What to do

1. **Find which include this job added that brings `<stdbool.h>` ahead of UHSDR's own `bool`**, likely the new update header or a change to `ui_driver.h`. Search for how the other `pmr171_*_glue` headers avoid it and follow the same rule; `tools/build-uhsdr.sh`'s bool order check says what it wants. Fix it without changing any existing function's type.
2. **panelsim 41/41.** Say which scenes the new SET row changes, and that those changes are intended.

## Leave alone

`web/`, the store's format, `tools/swd/`, the expander's band select and the clocks. Sectors 0, 14 and 15 and the serial EEPROM: never erased or written, and the flash guard's checks must still pass. No device, no `openocd`, no USB serial port, no key-up. Don't touch `STATUS.md` or `docs/status-archive.md`. Scratch under `$CLAUDE_JOB_DIR/tmp/u2-*`, never `/tmp`. Stop every run you start, and never hand back with a runner going: if the budget runs out, stop the runner and say which checks didn't run.

## Checks

These are the merge check's checks this branch reaches:
- `tools/build-uhsdr.sh firmware-pmr171`, then `firmware-pmr171-rx`, then `both`, once each: warnings 37, 37 and 38, and no bool order FAIL. Never start two;
- `tools/check-pmr171-layout.sh` on each pmr171 ELF: quote the result lines and bank 1 free;
- `~/Work/.venv/bin/python -I tools/panelsim/check.py`: rc 0, 41/41;
- `make -s -C firmware check test`, only if a file it compiles changed: rc 0, with the names of any failing.

Commit and push after the fix, in both repositories where both change.

## Report

Add a section "usb-entry-2" to `docs/reports/usb-entry.md`, at most 10 lines:
- the cause and the fix;
- panelsim's changed scenes;
- the checks, each with its result;
- Next.

Commit it alone. Push the branch in both repositories. Hand back at most 4 lines.
