# usb-control-3: the two failed checks, and why STATE reads mode 0 after a decoder row

Agent: pmr171-dev, Opus high (settings and mode code, one device row). Call budget 40, hard: 6 for reading, 14 for the fixes and host tests, 8 for the device row, 12 for checks and the report. Run times on this busy machine: a build 3-6 min, `make -C firmware check test` 30-45 min, panelsim about 20 min; run each long one detached with a summary file and wait on it yourself in calls of at most 280 s. Past about 150k tokens of context with work left: commit, push, write what's left and stop. Never guess (a hard rule since 8 Dec 2026). Written 10 Dec 2026 by the coordinator.

## Why
`docs/reports/usb-control.md` § usb-control-2 (read it whole): two checks failed on this branch, and the decoder rows read STATE mode 0 where the row asked 5 or 1 (the RTTY row's 7 held). Branches `pa-panel` and `dead-settings` are based on this one, so the failures reach them too.

## Start
Same worktree and branch: `/home/user/Work/pmr171-wt/usb-control`, `usb-control` in both repositories. Read by search: `firmware/test/test_fmapp.c:100-120`, the settings id that took 817, `tools/panelsim/` scenes `setbeacon` and `setkoch` and how a scene counts rows, the Mode row (0x1031) and its decoder choices, and what a STATE_SET mode and the Mode row each write.

## What to do
1. **test_fmapp**: check that id 817 is this branch's new setting, then expect 818 with the comment saying why. Then run every test after it (`make -k`), and fix any other failure this branch caused.
2. **Panelsim**: find which change of this branch moved the rows under `setbeacon` and `setkoch`, and fix the scenes, or the code if a row moved by mistake. All 126 scenes pass.
3. **Mode 0**: find why STATE reads mode 0 after a STATE_SET mode with a decoder chosen in the Mode row. Settle it first with one device row: STATE_SET mode 1, then 5, with the Mode row on LSB, then with a decoder chosen, reading STATE after each. If this branch's Mode row overrides the mode it shouldn't, fix it with a host test that fails with the fix out; if the runner reads the wrong field, fix the runner and its test; if it's neither, say what's known.

## The radio
Before the row, check it's free (no `openocd`, `fuser /dev/ttyACM0` empty); if not, wait up to 15 minutes, then report it as not run. Receive only, no key-up of any kind; frequencies inside the ham bands. If the fix changes firmware, install the build with `tools/swd/run.py flash-boot-test <elf> --write` (never sectors 0, 14, 15 or the serial EEPROM; the store stays) and run the row again. Leave "USB control" on Allow and the store valid.

## Leave alone
TX code, `firmware/txswitch/`, `firmware/txcarrier/`, the calibration code, `STATUS.md`, `README.md`, `CHANGELOG.md`, `docs/public/`. Counts only in anything committed. Scratch under `$CLAUDE_JOB_DIR/tmp/usbc3-*`.

## Checks and report
On your final code: `tools/build-uhsdr.sh firmware-pmr171` and `firmware-pmr171-rx` (rc 0, warnings at most 36, guards ok), panelsim, `node --test web/test/`, `make -s -C firmware check test FLASH_SRC=/nonexistent`: rc 0 with counts. Commit and push after each item, in both repositories where both change. Add `## usb-control-3` to `docs/reports/usb-control.md`, at most 20 lines. Hand back at most 4 lines.
