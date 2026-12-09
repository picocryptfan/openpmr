# tx-carrier-3: tx-review-5's findings fixed before the release

Agent: pmr171-dev, Opus high (the TX path, the PA, keying into a real antenna through the ATU: there is no dummy load). Call budget 80, hard: 8 for reading, 47 for the fixes, 25 for the checks and the report. Run times on this busy machine: a build 3-6 min (builds queue on a lock; a merge check is running in the main checkout), panelsim 15-25 min, `make -C firmware check test` 30-45 min. Run each long one detached with a summary file (your `$CLAUDE_JOB_DIR/tmp/tc-carrier/chain.sh` with a new log folder) and wait in calls of at most 280 s; the waits count in the budget. Never hand back with a run going: if the budget runs short, stop the run yourself. Past about 150k tokens of context with work left: commit, push, write what's left at the end of the report and stop. Never guess (a hard rule since 8 Dec 2026). Written 9 Dec 2026 by the coordinator, after 04:21 UTC.

## Why

`tx-review-5` (`$CLAUDE_JOB_DIR/tmp/tx-review-5.md`, 18 lines: read it whole and commit it as `docs/reports/tx-review-5.md` first, with this brief) found these before TX near a band or range edge or any CAT or app power control. The step-1 test key-up on 14.200 MHz goes ahead on the current merge; your fixes go into the release.

## Start

Worktree `/home/user/Work/pmr171-wt/tx-carrier`, branch `tx-carrier` in both repositories (main c3f1f794, fork 27e13768). It is already merged into master locally (main 2960c46c, fork bd17f714); don't merge master in, the coordinator merges your branch again.

## What to do

1. **Finding 1, the sideband and the dial**: from the stock (its TX I/Q swap for this radio, the sign of its CLK2 offset, how its BK4819 mixing mirrors) work out what puts the carrier on the dial and SSB on the sideband the mode names, and do the same (the Si5351 offset sign and UHSDR's TX I/Q swap for the PMR-171, kept in the model table). Host test with the mirror modelled. Say what a receiver check on the radio would confirm (hardware-unknowns row 9) and what stays not known.
2. **Finding 3**: a failed keyed retune unkeys at once (the full unkey, as an off-band move does), not at the next PTT pass. Host test.
3. **Finding 4**: the unkey's Si5351 receive state and exp 7 code get the same bounded retry and latch as the BK4819 writes. Host test.
4. **Finding 5**: "in steps" is decided by the power levels table, not `PowerStepSet()==0`; the TX level is held to steps 1-25 in steps; a CAT or link power request on a radio in steps maps to a step and never to a UHSDR level. Host tests: a stored level 25, a CAT minimal request and a link watts request each key at step 1-25 by the step rule, never at step 21 by a level.
5. **Finding 2, exp 2 bit 3**: raise it at an HF key-up only where the stock does: read stock id 485 at load as id 546 is read (u8, the stock's range), and follow the stock's branches at `0x0806cfcc`-`0x0806d01e` (model id 63 is 3; model <= 2 with id 485 <= 1 to `0x0806d0f0`; id 485 <= 1 to `0x0806d03a`; f over 174 MHz). Decode `0x0806d03a` and `0x0806d0f0` with `tools/stock-ana.sh`; any branch still not known refuses the key-up as not known. Host tests for each branch. Never copy a unit value into the repository.

TX Lock's default and the TX range's default stay exactly as they are; every TX check and protection holds; the power factor rule stays as it is. Each fix with a host test shown failing with it taken out (say which edit).

## Leave alone

Calibration data, the EEPROM, `tools/swd/`. Sectors 0, 14 and 15 and the serial EEPROM: never erased or written. No device, no `openocd`, no USB serial port, no key-up. Leave `STATUS.md`, `README.md`, `CHANGELOG.md`, `docs/public/` alone. Scratch under `$CLAUDE_JOB_DIR/tmp/tc3-*`. Every run through `tools/capped.sh`.

## Checks

On your final code: `tools/build-uhsdr.sh firmware-pmr171` and `firmware-pmr171-rx` (rc 0, warnings at most 36, layout ok, pins ok, bank 1 free stated, floor 65,536 B; ELF to `/home/user/Work/pmr171-open-source/build/flash/tx-carrier-<fork hash>.elf`, checked to exist), panelsim, `node --test web/test/`, `make -s -C firmware check test FLASH_SRC=/nonexistent`: rc 0 with counts. Commit and push after each item, in both repositories where both change. Add § Review 5 fixes to `docs/reports/tx-carrier.md`, at most 25 lines: per finding what changed with file:line, tests and whether each failed before, what stays not known with its check, checks with counts, the ELF, Next. Hand back at most 4 lines.
