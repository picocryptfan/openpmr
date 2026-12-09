# scope-fix: the spectrum and waterfall faults the owner saw on the radio

Agent: pmr171-dev, Opus high. Call budget 65, hard: 15 for finding the cause, 25 for the fix, 25 for the checks and the report. Run times on this busy machine: a build 3-6 min (builds queue on a lock), panelsim 15-25 min, `make -C firmware check test` 30-45 min. Run each long one detached with a summary file (as `/home/user/.claude/jobs/8d7d82b5/tmp/sv-chain/chain.sh` does) and wait in calls of at most 280 s; the waits count in the budget. Never hand back with a run going. Past about 150k tokens of context with work left: commit, push, write what is left at the end of the report and stop. Never guess (a hard rule since 8 Dec 2026). Written 9 Dec 2026 02:02 UTC by the coordinator.

## Why

The owner, 9 Dec 2026 02:02 UTC, on master e42f6058 (flashed 9 Dec 01:50 UTC): "Spectrum has some new problems", with two photos you can open with Read: `/home/user/.claude/uploads/8d7d82b5-9f75-4cd0-9e47-6a4934651816/69bfe56d-image.jpg` (3.4605 MHz, scope 3.425-3.473) and `.../90741bf9-image.jpg` (7.8095 MHz LSB, 7.774-7.822). Never copy them into the repository. What the photos show (look yourself): above the live trace, dark boxes holding grey traces, as if earlier frames or a fill were never cleared, with the live trace pushed to the lower part; the waterfall one flat tan colour with faint vertical lines. panelsim passed all 116 scenes on that code, so the simulator doesn't show it.

## Start

Worktree `/home/user/Work/pmr171-wt/scope-fix`, branch `scope-fix` in both repositories (main 29306de1, fork 899e46e8: master). The scope and waterfall are drawn by our own code since test.8 (README). Find what changed in the scope, waterfall, their colour scale, levels or the main view's cover and uncover (apps opening over it) since the last build the owner saw a good spectrum on (`git log` on those paths; `docs/reports/apps-line.md` notes a cover/uncover race), and what differs between panelsim and the radio (real levels, timing, DMA, stored settings). Reproduce it in panelsim if you can (real noise levels, an app opened and closed, a band change). If the cause needs a reading from the radio, name the exact SWD reads (symbol, length, in receive) in the report and stop there: the coordinator runs them.

## Do

Fix the cause, with a panelsim scene (or host test) that fails before the fix. TX Lock's default and the TX range's default stay exactly as they are.

## Leave alone

Calibration data, the EEPROM, `tools/swd/`, `firmware/txswitch/`, `firmware/eepromcal/`. Sectors 0, 14 and 15 and the serial EEPROM: never erased or written. No device, no `openocd`, no USB serial port, no key-up. Leave `STATUS.md`, `README.md`, `CHANGELOG.md`, `docs/public/` alone. Every run through `tools/capped.sh`. Scratch under `$CLAUDE_JOB_DIR/tmp/scf-*`.

## Checks

On your final code: `tools/build-uhsdr.sh firmware-pmr171` and `firmware-pmr171-rx` (rc 0, warnings at most 36, layout ok, pins ok, bank 1 free stated, floor 65,536 B; ELF to `/home/user/Work/pmr171-open-source/build/flash/scope-fix-<fork hash>.elf`, checked to exist), panelsim, `node --test web/test/`, `make -s -C firmware check test FLASH_SRC=/nonexistent`: rc 0 with counts. Commit and push after each item, in both repositories where both change. Report `docs/reports/scope-fix.md`, at most 25 lines: the cause with its evidence and the commit that brought it, the fix with file:line, tests and whether each failed before, checks with counts, the ELF, Next. Hand back at most 4 lines.
