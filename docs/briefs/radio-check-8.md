# radio-check-8: where the dial goes across a restart, merge 21 on the radio, receive only

Agent: pmr171-dev, Opus high (device rows and judging what fails). Call budget 40, hard: 6 for reading, 6 for the script, 20 for device rows, 8 for the report. Past about 150k tokens of context with work left: commit, push, write what's left and stop. Never guess (a hard rule since 8 Dec 2026): each result with its evidence; what a row can't show is said to be not known. Written 11 Dec 2026 by the coordinator.

## Why
radio-check-7 (`docs/reports/radio-check-7.md`) row 3: after the install's restart the radio came back in USB but on the VFO frequency it had before row 1, not row 1's last in-band USB dial change, though an autosave ran 14 s after it. The report gave no frequencies, so where it was lost isn't known. The save copies `df.tune_new` into `vfo[active].band[ts.band->band_mode].dial_value` unless the band is generic or a CAT band sandbox is up (fork `ui_configuration.c:1590`-`:1596`), and the hash that starts it covers `df.tune_new`, `ts.dmod_mode` and `ts.band` (`:1302`). Merge 21 adds vfo-keep (`docs/reports/vfo-keep.md`): a band memory's dial outside its band (general coverage) is now kept at load when the radio can tune it; and STATE now ends with RIT and XIT. The radio runs merge 20. The new ELF: `/home/user/.claude/jobs/8d7d82b5/tmp/rc8/merge21-0920cabd.elf` (master ce36c819, fork 0920cabd).

## Start
Worktree `/home/user/Work/pmr171-wt/radio-check-8`, branch `radio-check-8` (main only). Read by search: `docs/device-runs.md` § Guards and the `symbol` row; `docs/reports/radio-check-7.md` and its scripts in `/home/user/.claude/jobs/8d7d82b5/tmp/rc7/` (reuse them); `docs/reports/vfo-keep.md`; the fork's `pmr171_uikeys_glue.c` (`band_to`: how a dial tuned out of a band is kept).

## Rows, in one script under `$CLAUDE_JOB_DIR/tmp/rc8/`
At each read point take, read only: the link STATE (frequency, mode, RIT/XIT after the install), the symbols `df` (tune_new), `ts` band pointer and `dmod_mode`, the active VFO, the 40 m and 20 m entries of `vfo[]`, and `pmr171_autosave`; and the stored band-dial values if a read-only tool reads the settings store (say which, or that none does).
1. **Before the install** (merge 20): on 20 m, tune just outside the band into general coverage (G), wait until the autosave count rises, read. Then 40 m; USB to FT8 by the mode row, back to USB by the mode row (radio-check-7's path), tune within 40 m to a frequency that isn't its usual one (X), wait until the autosave count rises, read.
2. **Install** merge 21's ELF: the radio is free (no `openocd`, `fuser /dev/ttyACM0` empty); `tools/swd/run.py flash-boot-test <elf> --write` (never sectors 0, 14, 15 or the serial EEPROM; the store stays); `pmr171_calib_imported` reads 1; `diag` no problems; `store-check` valid.
3. **After the restart**, read before any key: the radio on 40 m at X (pass or fail); 20 m's band memory at G (pass or fail, from `vfo[]`; then go to 20 m and see the dial at G). On a fail, say where the value was last seen (RAM before, the store, RAM after).
4. **RIT and XIT** in STATE: both 0 (or the field absent, as vfo-keep sends it only when non-zero); say which.
5. **End state**: 3.503 MHz LSB, Hop off, VFO mode, split off, "USB control" Allow, `store-check` valid, `diag`.

Receive only: never press PTT, long 1-4, TUNE or hold `.`; no CAT 0x00, 0x07, 0x0C, 0x21, 0x50, 0x51 or 0x65; no key-up of any kind. No flash write but the install; no SWD write at all. The report may give the frequencies you chose (G, X); no channel content.

## Leave alone
Code, `uhsdr/`, `STATUS.md`, `README.md`, `CHANGELOG.md`, `docs/public/`, `vendor/`, `swd/`. Scratch only under `$CLAUDE_JOB_DIR/tmp/rc8/`.

## Report
`docs/reports/radio-check-8.md`, at most 25 lines: each row pass or fail with its evidence, and for row 3 the values at each read point. Commit and push branch `radio-check-8`. Hand back at most 3 lines: the failures first.
