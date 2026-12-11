# radio-check-13: the review's fixes on the radio, merge 26, receive only

Agent: pmr171-dev, Opus high (device rows and judging what fails). Call budget 40, hard: 6 for reading, 6 for the script, 20 for device rows, 8 for the report. Past about 150k tokens of context with work left: commit, push, write what's left and stop. Never guess (a hard rule since 8 Dec 2026): each result with its evidence; what a row can't show is said to be not known. Written 11 Dec 2026 by the coordinator.

## Why
Merge 26 adds `review-fixes` and `review-fixes-2` (`docs/reports/review-fixes.md`, `review-fixes-2.md`: read both whole): CAT 0x09 ignored in TX (can't be shown receive only: say so), `run.py` cleans its temp folder on a signal, the saved model answer applied before the dial loads, KEY_DONE only after the scan and the queue have acted, and three link fixes. The radio runs merge 25. Merge 26's ELF: `/home/user/.claude/jobs/8d7d82b5/tmp/rc13/merge26-9ea087d6.elf` (master 55de0680, fork 9ea087d6).

## Start
Worktree `/home/user/Work/pmr171-wt/radio-check-13`, branch `radio-check-13` (main only; its `tools/` lack merge 26's run.py: run `settings-read` and the kill row with `python3 /home/user/Work/pmr171-wt/review-fixes-2/tools/swd/run.py`, never from `/home/user/Work/pmr171-open-source`, where a merge check runs). Read by search: `docs/device-runs.md` § Guards and § Audio muted; radio-check-12's report and scripts in `/home/user/.claude/jobs/8d7d82b5/tmp/rc12/` (reuse them).

## Rows, in one script under `$CLAUDE_JOB_DIR/tmp/rc13/`
1. **Install** merge 26: the radio is free (no `openocd`, `fuser /dev/ttyACM0` empty); `flash-boot-test <elf> --write` (never sectors 0, 14, 15 or the serial EEPROM; the store stays); `pmr171_calib_imported` 1; `diag` no problems; `store-check` valid; speaker volume read.
2. **Dials after the restart**: `settings-read --dials` against `vfo[]` in RAM (80, 40, 20 m, VFO A): equal; the radio on its pre-install frequency and mode.
3. **KEY_DONE after the act**: KEY MODE press and release; a STATE_GET or `st.panel` read sent right after each KEY_DONE shows the press's effect (the panel open after the press); MODE again to close. Then link turns 4, 4, 1 after a 0.3 s gap: each moves its count.
4. **A RELEASE of a key not held** (finding 5): KEY release of UP without a press: answered at once (say the time).
5. **A killed read leaves nothing**: `timeout -s TERM 2 ... settings-read --dials` (stopped mid-read): no `/tmp/pmr171-swd-*` folder holding a file afterwards; the next `settings-read` runs clean.
6. **End state**: 3.503 MHz LSB, Hop off, VFO mode, split off, RIT/XIT absent or 0, "USB control" Allow, `store-check` valid, `diag`, **speaker volume 0** (`docs/device-runs.md` § Audio muted).

Receive only: never press PTT, long 1-4, TUNE or hold `.`; no KEY HOLD at all; no CAT 0x00, 0x07, 0x0C, 0x1C, 0x21, 0x50, 0x51 or 0x65; no key-up of any kind. No flash write but the install; no SWD write at all. Never print, copy or keep key slot bytes.

## Leave alone
Code, `uhsdr/`, `STATUS.md`, `README.md`, `CHANGELOG.md`, `docs/public/`, `vendor/`, `swd/`. Scratch only under `$CLAUDE_JOB_DIR/tmp/rc13/`.

## Report
`docs/reports/radio-check-13.md`, at most 20 lines: each row pass or fail with its values. Commit and push branch `radio-check-13`. Hand back at most 3 lines: the failures first.
