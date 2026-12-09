# apps-fix-2: apps-review's findings fixed, and the apps' redraws kept off the key line

Agent: pmr171-dev, Opus high. Call budget 55, hard: 5 for reading, 26 for the fixes, 24 for the checks and the report. Run times on this busy machine: a build 3-6 min (builds queue on a lock), panelsim 15-25 min, `make -C firmware check test` 30-45 min. Run each long one detached with a summary file (as `/home/user/.claude/jobs/8d7d82b5/tmp/sv-chain/chain.sh` does) and wait in calls of at most 280 s; the waits count in the budget. Never hand back with a run going. Past about 150k tokens of context with work left: commit, push, write what's left at the end of the report and stop. Never guess (a hard rule since 8 Dec 2026). Written 9 Dec 2026 00:26 UTC by the coordinator.

## Why

`docs/reports/apps-review.md` (read it whole) says fix first. `docs/reports/apps-fix.md` names MUSIC, GPS, APRS and HFSS redrawing over the key line as A-CALL and RADIO did.

## Start

Worktree `/home/user/Work/pmr171-wt/apps-fix`, branch `apps-fix` in both repositories (main 5011e31d, fork 354fc286), carrying on from it.

## Do

1. **Finding 1**: the web app's Settings pages show every group the radio sends, A-CALL (0xD00C) and Broadcast FM (0xD00D) included, with no fixed upper bound on the table's groups. The coordinator's decision on the test: the demo and `pages.test.js` take the radio's real ids (the demo's A-CALL at 0xD00A is out of date); add a test that fails with the old bound.
2. **Finding 2**: `Request_TxOn`'s expander write gets the same guard as the TX switch's other expander writes (the review names the path). Host test if it can be shown on the host; else say why not.
3. **Finding 3**: A-CALL's keypad entry stops at what a slot saves (32 characters), with a host test.
4. **The key line**: MUSIC, GPS, APRS and HFSS redraw above y 216 as A-CALL and RADIO now do, each with a panelsim scene that fails with the old redraw.

TX Lock's default and the TX range's default stay exactly as they are; every TX check and protection holds.

## Leave alone

Calibration data, the EEPROM, `tools/swd/`, `firmware/txswitch/`'s DAC rules, `firmware/eepromcal/`. Sectors 0, 14 and 15 and the serial EEPROM: never erased or written. No device, no `openocd`, no USB serial port, no key-up. Leave `STATUS.md`, `README.md`, `CHANGELOG.md`, `docs/public/` alone. Scratch under `$CLAUDE_JOB_DIR/tmp/af2-*`. Every run through `tools/capped.sh`.

## Checks

On your final code: `tools/build-uhsdr.sh firmware-pmr171` and `firmware-pmr171-rx` (rc 0, warnings at most 36, layout ok, pins ok, bank 1 free stated, floor 65,536 B; ELF to `/home/user/Work/pmr171-open-source/build/flash/apps-fix-2-<fork hash>.elf`, checked to exist), panelsim, `node --test web/test/`, `make -s -C firmware check test FLASH_SRC=/nonexistent` (the rows check now stops make on a failure): rc 0 with counts. Commit and push after each item, in both repositories where both change. Report `docs/reports/apps-fix-2.md`, at most 25 lines: per finding what changed with file:line, tests and whether each failed before, checks with counts, bank 1 free, the ELF, Next. Hand back at most 4 lines.
