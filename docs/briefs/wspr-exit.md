# wspr-exit: the owner is stuck in WSPR; the mode list won't change mode and the frequency can't be changed

Agent: pmr171-dev, Opus high (the radio's keys and modes on the owner's unit). Call budget 30, hard: 4 for reading, 12 for the fix and its tests, 10 for the checks and their waits, 4 for the report. Run times: a build takes 3-6 min (longer while another job holds the lock), panelsim about 5 min, and `make check test` 5-15 min. Run each one detached and wait in calls of at most 280 s; those waits count in the budget. Written 4 Dec 2026 00:21 UTC by the coordinator. If you pass about 150k tokens of context with work left: commit, push, write what's left at the end of the report and stop.

## What we know

The owner, 4 Dec 2026 about 00:18 UTC, on image AB (master 1a251eb5, fork f049ff69):
- "i went to wspr, tried to leave to change the frequency, now the screen is stuck on usb and wspr and i cant get out of it";
- "when i try to open mode and select a different one it doesnt allow me".

An SWD `diag` at 00:19 UTC read problems none: the main loop, the keys' polling and the panel were all running. So this is the UI's logic, not a hang.

The WSPR screen is on while `pmr171_ft8_mode == WSPR_MODE` (`drivers/pmr171/pmr171_wspr_ui.c` 77). The radio's mode reads WSPR when the base is USB and v523 is 7 (`firmware/uikeys/uikeys.c` 308-316). Mode choice and the home screens are in `drivers/pmr171/pmr171_uimodes_glue.c`, and the SET row "FT8" sets `pmr171_ft8_mode` (`ui_menu.c` 2919).

## What to do

1. **Find why choosing another mode in the mode list does nothing while WSPR is on**, and why the frequency can't be changed. Quote the lines.
2. **Fix it the way an operator expects.**
   - Choosing any other mode leaves WSPR: the decoder off (`pmr171_ft8_mode` back to what that mode uses), the mode set, and the screen redrawn.
   - Turning the dial in WSPR must also work. If you judge WSPR needs a fixed dial, the first turn leaves WSPR instead, and you say so in the report.
   - Check the same trap in FT8, FT4, JS8 and Olivia and in DIGI, and fix it everywhere.
   - Find what is saved at power-off, and say whether a power cycle brings the owner back into WSPR today.
3. **Host tests** in `test_uimodes` or `test_uikeys`: from WSPR, the mode list to LSB, USB, CM and FM each leaves WSPR; the dial turn; the same for FT8 and JS8.
4. **Panelsim**: a scene of WSPR, then a mode change, if the sim can drive it.
5. **For the owner now**: write down the key presses that get out of WSPR on AB, as it is, if any work. For example: SET, then the "FT8" row set to OFF; or the web app; or a power cycle. Put them at the top of the report.

## Leave alone

`web/`, the store's format, `tools/swd/`, the expander's band select, the clocks, the panel draw path. Sectors 0, 14 and 15 and the serial EEPROM: never erased or written. No device, no `openocd`, no USB, no key-up. Don't touch `STATUS.md`. Scratch under `$CLAUDE_JOB_DIR/tmp/we-*`, never `/tmp`. Before you hand back, check by process list that nothing you started is still running.

## Checks

Run every test and simulator through the memory cap. A run the cap kills is a failure to report; don't raise the cap.
- `/home/user/Work/pmr171-open-source/tools/capped.sh make -s -C firmware check test`: rc 0, with the names of any failing;
- `/home/user/Work/pmr171-open-source/tools/capped.sh ~/Work/.venv/bin/python -I tools/panelsim/check.py`: rc 0, with the count;
- `tools/build-uhsdr.sh firmware-pmr171`, then `firmware-pmr171-rx`, then `both`, once each: warnings 37, 37 and 38. Never start two;
- `tools/check-pmr171-layout.sh` on each pmr171 ELF: quote the result lines and bank 1 free.

Commit and push after each item, in both repositories where both change (`git push -q -u origin wspr-exit` the first time in each).

## Report

`docs/reports/wspr-exit.md`, at most 20 lines:
- the way out on AB today, first;
- the cause, with file and line;
- the fix and its tests;
- the same trap in the other modes;
- what a power cycle does;
- the checks;
- Next.

Commit the report alone. Push the branch in both repositories. Hand back at most 4 lines, the way out first.
