# apps-join: RADIO joined to A-CALL, the settings table past 256 rows, A-CALL's texts settable

Agent: pmr171-dev, Opus high (settings core and a transmitting app). Call budget 70, hard: 6 for reading, 44 for the work, 20 for the checks and the report. Run times on this busy machine: a build 3-6 min (builds queue on a lock), panelsim 15-25 min, `make -C firmware check test` 30-45 min. Run each long one detached with a summary file (as `/home/user/.claude/jobs/8d7d82b5/tmp/sv-chain/chain.sh` does) and wait in calls of at most 280 s; the waits count in the budget. Never hand back with a run going. Past about 150k tokens of context with work left: commit, push, write what's left at the end of the report and stop. Never guess (a hard rule since 8 Dec 2026). Written 8 Dec 2026 22:15 UTC by the coordinator.

## Why

Two app jobs ran side by side and clash. `acall` (`docs/reports/acall.md`, read it whole) built A-CALL but can't add its 8 text rows and 8 enables: the settings table holds 256 rows (8-bit row indices), 254 used, so no text can be set and the app sends nothing. `fmapp` (`git show origin/fmapp:docs/reports/fmapp.md`) built RADIO and took store ids 675-676 (acall's range is 675-813) and settings group 12 (acall's too).

## Start

Worktree `/home/user/Work/pmr171-wt/apps-join`, branch `apps-join` in both repositories (main ff0ea9bc, fork f1060f2d: acall's last commits).

## Do

1. **Join**: merge `origin/fmapp` in both repositories. Its two store ids move to 814-815 (`EEPROM_FIRST_UNUSED` 816) and its settings group to the next number after A-CALL's; every test, the web app and the docs follow. Nothing of either job lost: list each conflict and how it was joined.
2. **Rows past 256**: widen the settings row index to 16 bits everywhere it's held (settings, uiapps' `ua_menu_rows`, menuwalk, the glue, the link's item ids, the web app if it assumes 8 bits), with a host test that a row above 255 is found, shown, stepped, saved and reached over the link.
3. **A-CALL's texts**: the 8 enables (678-685) and the 8 texts (686 + 16 n) as rows in the A-CALL group, settable over the link (SET_TEXT) as other text rows; remove them from `development/hidden-settings.md` once they're rows. Host test that a text set over the link is what the run sends.

TX Lock's default and the TX range's default stay exactly as they are; every TX check and protection holds. Not in this job: t9 entry on the A-CALL screen, the web presets reading the slots, the A-CALL panelsim scene (the next job).

## Leave alone

Calibration data, the EEPROM, `tools/swd/`, `firmware/txswitch/`, `firmware/eepromcal/`. Sectors 0, 14 and 15 and the serial EEPROM: never erased or written. No device, no `openocd`, no USB serial port, no key-up. Leave `STATUS.md`, `README.md`, `CHANGELOG.md`, `docs/public/` alone. Scratch under `$CLAUDE_JOB_DIR/tmp/aj-*`. Every run through `tools/capped.sh`.

## Checks

On your final code: `tools/build-uhsdr.sh firmware-pmr171` and `firmware-pmr171-rx` (rc 0, warnings at most 36, layout ok, pins ok, bank 1 free stated, floor 65,536 B; ELF to `/home/user/Work/pmr171-open-source/build/flash/apps-join-<fork hash>.elf`, checked to exist), panelsim (neither job ran it: say any scene that changed and why), `node --test web/test/`, `make -s -C firmware check test FLASH_SRC=/nonexistent`: rc 0 with counts. Master's `test_txswitch` was updated after your base (6d72d712): if it fails on lines 24-28, 71, 119 or 304, that's why: say so, don't change it. Commit and push after each item, in both repositories where both change. Report `docs/reports/apps-join.md`, at most 30 lines: the joins, the widening with file:line, the rows, tests and whether each failed before, checks with counts, the ELF, Next. Hand back at most 4 lines.
