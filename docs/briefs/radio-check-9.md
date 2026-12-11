# radio-check-9: the dial across two restarts with dial-fix, merge 22 on the radio, receive only

Agent: pmr171-dev, Opus high (device rows and judging what fails). Call budget 40, hard: 6 for reading, 6 for the script, 20 for device rows, 8 for the report. Past about 150k tokens of context with work left: commit, push, write what's left and stop. Never guess (a hard rule since 8 Dec 2026): each result with its evidence; what a row can't show is said to be not known. Written 11 Dec 2026 by the coordinator.

## Why
radio-check-8 (`docs/reports/radio-check-8.md`) found every stored band dial quartered at each start; `dial-fix` (`docs/reports/dial-fix.md`) skips that on the PMR-171, and the link's STATE_SET now moves the band memory with the frequency. The radio runs merge 21, so its store now holds the quarters radio-check-8 read after its restart (the saves since wrote them). Merge 22's ELF: `ELFPATH` (master MAIN, fork FORK).

## Start
Worktree `/home/user/Work/pmr171-wt/radio-check-9`, branch `radio-check-9` (main only). Read by search: `docs/device-runs.md` § Guards and the `symbol` row; `docs/reports/radio-check-8.md` and its scripts and evidence in `/home/user/.claude/jobs/8d7d82b5/tmp/rc8/` (reuse them; its after-restart `vfo[]` values are row 1's reference); `docs/reports/dial-fix.md` (its radio rows).

## Rows, in one script under `$CLAUDE_JOB_DIR/tmp/rc9/`
At each read point, read only: the link STATE, the symbols `df` (tune_new), `ts` band and `dmod_mode`, the 40 m, 20 m and 60 m entries of `vfo[]`, and `pmr171_autosave`.
1. **Install** merge 22 (restart 1): the radio is free (no `openocd`, `fuser /dev/ttyACM0` empty); `tools/swd/run.py flash-boot-test <elf> --write` (never sectors 0, 14, 15 or the serial EEPROM; the store stays); `pmr171_calib_imported` 1; `diag` no problems; `store-check` valid. Then read: each band memory equals what radio-check-8 read after its restart (stored as is, not a further quarter): pass or fail.
2. **Set**, by STATE_SET: 40 m USB on X, a frequency in 40 m that isn't its usual one; wait until the autosave count rises; read (40 m's memory at X). Then G, just above 20 m (general coverage); wait for the save; read (the band follows, 20 m's memory at G).
3. **Restart 2**: the same ELF again by `flash-boot-test --write` (say whether it rewrote the sectors). Read before any key: the radio on G (pass or fail), 40 m's memory at X (pass or fail).
4. **End state**: put 40 m, 20 m and 60 m's memories on their usual frequencies by STATE_SET, then 3.503 MHz LSB, Hop off, VFO mode, split off, RIT/XIT absent or 0, "USB control" Allow, `store-check` valid, `diag`.

Receive only: never press PTT, long 1-4, TUNE or hold `.`; no CAT 0x00, 0x07, 0x0C, 0x21, 0x50, 0x51 or 0x65; no key-up of any kind. No flash write but the two installs; no SWD write at all. The report gives the frequencies chosen and read; no channel content.

## Leave alone
Code, `uhsdr/`, `STATUS.md`, `README.md`, `CHANGELOG.md`, `docs/public/`, `vendor/`, `swd/`. Scratch only under `$CLAUDE_JOB_DIR/tmp/rc9/`.

## Report
`docs/reports/radio-check-9.md`, at most 25 lines: each row pass or fail with its values. Commit and push branch `radio-check-9`. Hand back at most 3 lines: the failures first.
