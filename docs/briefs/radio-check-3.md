# radio-check-3: master's build on the radio, receive only (after dead-keys, the CAT fill, CW, sub-tones and the FM loop)

Agent: pmr171-dev, Sonnet (a scripted device run). Call budget 35, hard: 6 for reading, 8 for the script, 14 for the device rows, 7 for the report. Past about 150k tokens of context with work left: commit, push, write what's left and stop. Never guess (a hard rule since 8 Dec 2026): each result with its evidence; what a row can't show is said to be not known. Written 10 Dec 2026 by the coordinator.

## Why
Since radio-check-2, master gained cat-fill and -2, txc-cw-tone and -2, txc-fm-digi and -2, -3. Each was checked on a computer; this is their one receive-only check on the radio. The ELF: `/home/user/Work/pmr171-open-source/build/flash/merge10-57cc9424.elf` (master 6ebaf4bf, fork 57cc9424; merge check pass).

## Start
Worktree `/home/user/Work/pmr171-wt/radio-check-3`, branch `radio-check-3` (main only). Read by search: `docs/device-runs.md` § Guards; `docs/reports/radio-check-1.md` and `radio-check-2.md` (their rows and scripts' form; the scripts are in `$CLAUDE_JOB_DIR/tmp/rc1/` and `rc2/`: reuse them); `docs/reports/cat-fill.md` (the CAT rows and the A=B timing row).

## Rows, in one script under `$CLAUDE_JOB_DIR/tmp/rc3/`
1. **Install**: the radio is free (no `openocd`, `fuser /dev/ttyACM0` empty); `tools/swd/run.py flash-boot-test <elf> --write` (never sectors 0, 14, 15 or the serial EEPROM; the store stays); `symbol --sym pmr171_calib_imported` reads 1; `diag` no problems.
2. **radio-check-1's rows 2-5** (modes by CAT and link, power step, settings, USB control restart) and **radio-check-2's rows 2-4** (split, R/X, panels), as they ran.
3. **CAT**: 0x0B and 0x2D on a received signal (S-meter not 0), the cat-fill controls set and read back, A=B then 0x0B ten times (each answered within 50 ms).
4. **Receive on 10 m and 15 m in FM and USB** (the FM path edge moved to 28 MHz): tune by CAT, read the S-meter and `diag`.

Receive only: never press PTT, long 1-4, TUNE or hold `.`; no CAT 0x00, 0x07, 0x0C or 0x21; no key-up of any kind. At the end: 3.503 MHz LSB, split, RIT and XIT off, "USB control" Allow, the store valid, the radio left on this build.

## Leave alone
Code, `uhsdr/`, `STATUS.md`, `README.md`, `CHANGELOG.md`, `docs/public/`, `vendor/`, `swd/`. Scratch only under `$CLAUDE_JOB_DIR/tmp/rc3/`.

## Report
`docs/reports/radio-check-3.md`, at most 30 lines: each row pass or fail with its evidence. Commit and push branch `radio-check-3`. Hand back at most 4 lines: the failures first.
