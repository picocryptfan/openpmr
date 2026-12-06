# confirmlocal-1: only the radio's own keys answer the "update firmware?" questions

Agent: pmr171-dev, Opus high (security of the path that rewrites the firmware). Call budget 35, hard: 6 for reading, 14 for the code and tests, 11 for the checks, 4 for the report. Each build 3-6 min, panelsim about 5 min: run each detached and wait in calls of at most 280 s. Written 5 Dec 2026 19:55 UTC by the coordinator. Past about 150k tokens of context with work left: commit, push, write what's left at the end of the report and stop.

The coordinator found (5 Dec 2026): a KEY message from a link (`key_msg` in the fork's `pmr171_oproto_glue.c` about line 641) sets `lk_code`, which goes "down through the scan's own debounce", so a remote client with control can press ▶ and answer the radio's update question itself. The questions (the ROM updater's, `Pmr171Update_Key` in `pmr171_fwupdate_glue.c`, and the serial update's, `docs/reports/updglue.md`) exist so a person at the radio says yes; the design says "the cable means hands on the radio". Read `docs/serial-update.md` §2.

## Start

Worktree `/home/user/Work/pmr171-wt/confirmlocal`, branch `confirmlocal` in both repositories (main 0ce85018, fork 223c6533). Read by grepping and reading ranges only: `key_msg`, where `lk_code` and `lk_turn` join the key scan, `Pmr171Update_Key` and the serial confirm's key path, `firmware/fwupdate/` and its tests' hooks.

## What to do

1. **Only physical keys answer**: while either question is up, a link's KEY message reaches nothing (answered with ERROR 7, busy) and any link key already held is dropped, so neither question can be answered, cancelled or timed differently from a link. Physical keys work as now. When the question closes, link keys work again.
2. **A key for scripted device runs, by SWD only**: one RAM word at a fixed address (a magic in the top half, the key code and press or long press in the bottom), cleared at boot and after use, read once per main loop pass and fed in as a physical key would be. SWD access means the case is open and the probe is on the board, which already allows anything; say so in a comment. Add a `key` row to `tools/swd/run.py` (`--write`, a RAM word only, never flash; the row's guards as the other RAM row `rom-dfu`) and its line in `docs/device-runs.md`. If the address can't be fixed cheaply, take it from the ELF's symbol as `diag` does.
3. **Tests**: host tests that a link key is refused while each question is up and works after; that the SWD word is fed in once and cleared; a panelsim scene only if a screen changed.

## Leave alone

`web/`, the store and its format, the writer program, `fwwriter.c`, the release name, TX Lock's default and the TX range's default. Sectors 0 and 10-15, the option bytes and the serial EEPROM: never erased or written by anything this job adds, and the flash guard's checks must still pass. No device, no `openocd`, no USB serial port, no key-up. Don't touch `STATUS.md`, `docs/status-archive.md` or `docs/tester-guide.md`. Every test, simulator and runner goes through `tools/capped.sh`. A program that crashes once is a finding: fix the cause first, never in a loop. Stop every run you start, and check by working folder that nothing of yours is left. Scratch goes under `$CLAUDE_JOB_DIR/tmp/cl-*`, never `/tmp`.

## Checks

Found by searching the build files and check scripts for `oproto_glue`, `fwupdate` and `uikeys`:
- by name through `tools/capped.sh`: `test_fwupdate`, `test_serupd`, `test_uikeys`, `test_oproto` and any new test; `python3 -I -m pytest -q tools/swd` for the new row;
- `~/Work/.venv/bin/python -I tools/panelsim/check.py` if a scene or screen changed;
- `tools/build-uhsdr.sh firmware-pmr171`: warnings 37, bool order 0 failing, flash guard passing; `tools/check-pmr171-layout.sh` on its ELF.

Commit and push after each step, in both repositories where both change.

## Report

`docs/reports/confirmlocal.md`, at most 20 lines: the gap, the fix, the SWD key word and its row, the tests and checks with results, Next. Commit it alone. Push both repositories. Hand back at most 4 lines.
