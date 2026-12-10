# radio-check-2: dead-keys on the radio, receive only (split, RIT, XIT, the panels)

Agent: pmr171-dev, Sonnet (a scripted device run). Call budget 35, hard: 6 for reading, 8 for the script, 14 for the device rows, 7 for the report. Past about 150k tokens of context with work left: commit, push, write what's left and stop. Never guess (a hard rule since 8 Dec 2026): each result with its evidence; what a row can't show is said to be not known. Written 10 Dec 2026 by the coordinator.

## Why
`docs/reports/dead-keys.md` (read it whole): the keys were pressed on the radio but the state read didn't reach the split flag or the RIT value, so nothing showed they change. The merged build is `/home/user/Work/pmr171-open-source/build/flash/merge4-71379178.elf` (master d944c89c, fork 71379178; merge check pass).

## Start
Worktree `/home/user/Work/pmr171-wt/radio-check-2`, branch `radio-check-2` (main only). Read by search: `docs/device-runs.md` § Guards and § Key row; `tools/swd/run.py` (`keys`, `symbol`); the fork's `pmr171_uikeys_glue.c` for what R/X and SPLIT change (the split flag, `ts.rit_value`, the XIT value) and where; the addresses from the ELF by `arm-none-eabi-nm` or `gdb -batch -nx -ex 'print &ts.<field>'`, never by hand.

## Rows, in one script under `$CLAUDE_JOB_DIR/tmp/rc2/`
1. **Install**: the radio is free (no `openocd`, `fuser /dev/ttyACM0` empty); `tools/swd/run.py flash-boot-test <elf> --write` (never sectors 0, 14, 15 or the serial EEPROM; the store stays); calibration imported (`symbol --sym pmr171_calib_imported` reads 1).
2. **SPLIT short**: read the split flag, press, read, press, read: off, on, off.
3. **R/X short**: each press steps RIT, XIT, off as dead-keys made it; read the mode and the RIT and XIT values after each; set an offset as the report says (knob or panel) and read it back; end with both off and zero.
4. **Panels**: open and close SPLIT long (CTCSS), RF long (USB audio) and R/X long; read back one setting each panel is bound to before and after a change made in the panel, then put it back.

Receive only: never press PTT, long 1-4, TUNE or hold `.`; no CAT 0x07; no key-up of any kind. At the end: split off, RIT and XIT off, "USB control" Allow, the store valid, the radio left on this build.

## Leave alone
Code, `uhsdr/`, `STATUS.md`, `README.md`, `CHANGELOG.md`, `docs/public/`, `vendor/`, `swd/`. Scratch only under `$CLAUDE_JOB_DIR/tmp/rc2/`.

## Report
`docs/reports/radio-check-2.md`, at most 25 lines: each row pass or fail with its evidence. Commit and push branch `radio-check-2`. Hand back at most 4 lines: the failures first.
