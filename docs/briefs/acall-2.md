# acall-2: A-CALL finished: panelsim linked, texts typed on the keypad, the web presets on the same slots

Agent: pmr171-dev, Opus high (a transmitting app). Call budget 70, hard: 6 for reading, 40 for the work, 24 for the checks and the report. Run times on this busy machine: a build 3-6 min (builds queue on a lock), panelsim 15-25 min, `make -C firmware check test` 30-45 min. Run each long one detached with a summary file (as `/home/user/.claude/jobs/8d7d82b5/tmp/sv-chain/chain.sh` does) and wait in calls of at most 280 s; the waits count in the budget. Never hand back with a run going. Past about 150k tokens of context with work left: commit, push, write what's left at the end of the report and stop. Never guess (a hard rule since 8 Dec 2026). Written 8 Dec 2026 22:45 UTC by the coordinator.

## Why

The owner asked for work on the built-in apps. `docs/reports/acall.md` and `docs/reports/apps-join.md` (read both whole) leave A-CALL and RADIO built and host-tested, but panelsim doesn't link (8 A-CALL glue functions undefined), so no screen test has run for either app, and A-CALL's texts can be set only over the link.

## Start

Worktree `/home/user/Work/pmr171-wt/acall-2`, branch `acall-2` in both repositories (main 0fa587c6, fork eea147a2: apps-join's last commits).

## Do

1. **panelsim first**: build `pmr171_acall_glue.c` and `acall/acall.c` into its main build (stubs only where the real code can't run on the host; say which). Run it; every scene passes or each change is explained (13 settings groups; A-CALL's page). Add scenes: the A-CALL screen (idle; a run in its delay) and the RADIO screen (a station, a preset list). Commit and push this item before the next.
2. **Typing texts on the radio**: on the A-CALL screen, a slot's text edited with the keypad through `firmware/t9` as other text entry on the radio does (find it; keep its keys), saved to the slot's row. Host test.
3. **The web app's presets**: the cw-text preset buttons (`docs/reports/cw-text.md`) read and write A-CALL's slot rows (one store), so a text set on the radio shows in the web app and the other way. `node --test` test.

TX Lock's default and the TX range's default stay exactly as they are; every TX check and protection holds.

## Leave alone

Calibration data, the EEPROM, `tools/swd/`, `firmware/txswitch/`, `firmware/eepromcal/`. Sectors 0, 14 and 15 and the serial EEPROM: never erased or written. No device, no `openocd`, no USB serial port, no key-up. Leave `STATUS.md`, `README.md`, `CHANGELOG.md`, `docs/public/` alone. Scratch under `$CLAUDE_JOB_DIR/tmp/ac2-*`. Every run through `tools/capped.sh`.

## Checks

On your final code: `tools/build-uhsdr.sh firmware-pmr171` and `firmware-pmr171-rx` (rc 0, warnings at most 36, layout ok, pins ok, bank 1 free stated, floor 65,536 B; ELF to `/home/user/Work/pmr171-open-source/build/flash/acall-2-<fork hash>.elf`, checked to exist), panelsim, `node --test web/test/`, `make -s -C firmware check test FLASH_SRC=/nonexistent`: rc 0 with counts. Master's `test_txswitch` was updated after your base (6d72d712): if it fails on lines 24-28, 71, 119 or 304, that's why: say so, don't change it. Commit and push after each item, in both repositories where both change. Report `docs/reports/acall-2.md`, at most 25 lines: what was built with file:line, the scenes, tests and whether each failed before, checks with counts, the ELF, Next. Hand back at most 4 lines.
