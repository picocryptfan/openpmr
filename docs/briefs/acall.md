# acall: the A-CALL app, the stock's auto-call messages kept and improved

Agent: pmr171-dev, Opus high (it keys the transmitter through the existing send path). Call budget 70, hard: 8 for reading, 42 for the build, 20 for the checks and the report. Run times on this busy machine: a build 3-6 min (builds queue on a lock), panelsim 15-25 min, `make -C firmware check test` 30-45 min. Run each long one detached with a summary file (as `/home/user/.claude/jobs/8d7d82b5/tmp/sv-chain/chain.sh` does) and wait in calls of at most 280 s; the waits count in the budget. Never hand back with a run going. Past about 150k tokens of context with work left: commit, push, write what's left at the end of the report and stop. Never guess (a hard rule since 8 Dec 2026). Written 8 Dec 2026 21:32 UTC by the coordinator.

## Why

The owner, 8 Dec 2026 21:32 UTC: "Can you keep working on built in apps for now?" A-CALL is a tile on the Apps grid that opens the "not built" page (`firmware/uiapps/uiapps.c:13`). The stock's A-CALL sends CW or RTTY texts from the radio: four texts, each with its own enable, a repeat count and a delay (`docs/reports/apps-trace.md`, search A-CALL). Roadmap item 37 (`docs/roadmap.md`): more slots, fields for callsign, grid and time.

## Start

Worktree `/home/user/Work/pmr171-wt/acall`, branch `acall` in both repositories (main 17209222, fork 09f524e1: master with today's TX work). Read by search and ranges: the stock's A-CALL in `apps-trace.md` (its screen, fields, ranges, what the keys do, what ends a run: use the stock's where it's known), `docs/reports/cw-text.md`, `firmware/cwtext/` (the presets and the {CALL}, {GRID}, {UTC}, {NR} fields), how the TEXT tile sends CW, RTTY and PSK31 (`UA_K_TEXT` and its glue), `firmware/t9/` (text entry on the keypad), the Settings table (`firmware/settings/settings.c`, `EEPROM_FIRST_UNUSED` is 675).

## Build

1. **The app**: the A-CALL tile opens its own screen: the slots (the stock's four first, with their enables; up to 8, keys 1-8 send a slot), the mode (CW and RTTY as the stock; PSK31 too if the TEXT screen's sender already does it), COUNT and DELAY with the stock's ranges and defaults (from the image; say where each came from), the run's state (slot, repeat n of COUNT, the wait left). One store for the texts, shared with the web app's preset buttons (cw-text) so a text set in either shows in both.
2. **Sending**: only through the existing send queue and the same TX checks and protections as the TEXT screen, never around them; a refusal shows its reason from `firmware/txrefuse`'s table. Between repeats the radio is in receive for DELAY. Any key, PTT, a protection trip, the TX timer, a mode or band change, or leaving the screen ends the run and unkeys. Fields filled at send time; an empty {CALL} or {GRID} refuses that slot with a plain message.
3. **Editing**: texts on the radio with the keypad (t9), and over the link (SET_TEXT) as other text rows; the rows in the Settings app under an A-CALL group, store ids from 675, the web app showing them as it shows other rows. A setting hidden from the screen goes in `development/hidden-settings.md` with why.
4. **Tests**: host tests for the run (count, delay, the end on each cause, the field fill, an empty field refused, the TX check refusing) and a panelsim screen of the app, each shown failing with its code taken out (say which edit).

TX Lock's default and the TX range's default stay exactly as they are; every TX check and protection holds. `PMR171_DAC_VU` and `PMR171_VU_CONFIRM` stay 0.

## Leave alone

Calibration data, the EEPROM, `tools/swd/`, `firmware/txswitch/`, `firmware/eepromcal/`. Sectors 0, 14 and 15 and the serial EEPROM: never erased or written. No device, no `openocd`, no USB serial port, no key-up. Leave `STATUS.md`, `README.md`, `CHANGELOG.md`, `docs/public/` alone. Scratch under `$CLAUDE_JOB_DIR/tmp/acl-*`. Every run through `tools/capped.sh`.

## Checks

On your final code: `tools/build-uhsdr.sh firmware-pmr171` and `firmware-pmr171-rx` (rc 0, warnings at most 36, layout ok, pins ok, bank 1 free stated, floor 65,536 B; ELF to `/home/user/Work/pmr171-open-source/build/flash/acall-<fork hash>.elf`, checked to exist), panelsim, `node --test web/test/`, `make -s -C firmware check test FLASH_SRC=/nonexistent`: rc 0 with counts. Note: master's `test_txswitch` was updated after your base for HF being filled (6d72d712); if it fails in your run on lines 24-28, 71, 119 or 304, that's why: say so, don't change it. Commit and push after each item, in both repositories where both change. Report `docs/reports/acall.md`, at most 30 lines: what was built with file:line, the stock's values and their source, tests and whether each failed before, checks with counts, the ELF, Next. Hand back at most 4 lines.
