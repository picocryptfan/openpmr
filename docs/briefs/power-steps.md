# power-steps: the power setting as steps 1-20, the owner's choice

Agent: pmr171-dev, Opus high (the PA's output). Call budget 60, hard: 6 for reading, 30 for the work, 24 for the checks and the report. Run times on this busy machine: a build 3-6 min (builds queue on a lock), panelsim 15-25 min, `make -C firmware check test` 30-45 min. Run each long one detached with a summary file (as `/home/user/.claude/jobs/8d7d82b5/tmp/sv-chain/chain.sh` does) and wait in calls of at most 280 s; the waits count in the budget. Never hand back with a run going. Past about 150k tokens of context with work left: commit, push, write what's left at the end of the report and stop. Never guess (a hard rule since 8 Dec 2026). Written 9 Dec 2026 01:18 UTC by the coordinator.

## Why

`docs/reports/hf-review.md` finding 2: the power levels read FULL, 5W, 2W, 1W, 0.5W, none measured, and 0.5W gives the same drive as 1W. The owner, 9 Dec 2026 01:18 UTC: "Yeah do 1-20" (show the stock's step, 1-20, instead of watts, until measured).

## Start

Worktree `/home/user/Work/pmr171-wt/power-steps`, branch `power-steps` in both repositories (main 61296726, fork 899e46e8: master with hf-power and the apps). Read by search and ranges: `docs/reports/hf-power.md` (with its Fixes), `hf-review.md`, `eepromcal.c` near the step mapping, `radio_management.c` near :303-308 and `RadioManagement_SetPowerLevel`, the power row in `firmware/settings`, the fold-back (`pmr171_txprotect_glue.c`), CAT 0x28 and 0x2C (`docs/stock-firmware.md` line 194, 199), the link's STATE and STATE_SET power (`docs/protocol.md`), the web app's power control.

## Do

1. **The setting**: on the PMR-171, TX power is a step 1-20 (20 the most), shown as "1"-"20" on the screen, in Settings and in the web app, never as watts. HF factor = row/100 x 0.55 x step/20, capped at 0.55, with the step capped at 20 on range 0 and at 10 on range 1 (the stock's top there, S1 5 of /10, is the same factor): say what the screen shows when range 1 caps it. Nothing ever asks more than the stock's top on either range. The fold-back goes to step 1. Other models keep UHSDR's levels.
2. **CAT and the link**: CAT 0x28 as the stock reads and writes it (d0/10 or d0/5 by range: decode which step that is from the stock, say so); STATE and STATE_SET carry the step in a way that doesn't change what an old client reads as 0.1 W (a new field or a flag, by `docs/protocol.md`'s versioning rule; say which); the web app shows the step.
3. **VHF/UHF**: still refused; the step is stored and shown the same, and the VHF/UHF path's own rule is for its own job: say what the step does there (nothing until confirmed).
4. **Tests**: host tests for the mapping on both ranges, the caps, the fold-back, CAT 0x28 both ways, STATE and STATE_SET; a web test; a panelsim scene showing a step; each shown failing with its code taken out (say which edit). The check struct's `hf_pf` holds steps 1, 5, 10, 15 and 20 at 14.2 MHz (say its layout).
5. **Docs**: the settings help text says steps aren't watts; `development/hidden-settings.md` lists UHSDR's watt levels as hidden on the PMR-171, with why.

TX Lock's default and the TX range's default stay exactly as they are; every TX check and protection holds, the watt limit included. No calibration value of this radio goes in the repository.

## Leave alone

`tools/swd/`, `firmware/txswitch/`'s DAC rules. Sectors 0, 14 and 15 and the serial EEPROM: never erased or written. No device, no `openocd`, no USB serial port, no key-up. Leave `STATUS.md`, `README.md`, `CHANGELOG.md`, `docs/public/` alone. Scratch under `$CLAUDE_JOB_DIR/tmp/pst-*`. Every run through `tools/capped.sh`.

## Checks

On your final code: `tools/build-uhsdr.sh firmware-pmr171` and `firmware-pmr171-rx` (rc 0, warnings at most 36, layout ok, pins ok, bank 1 free stated, floor 65,536 B; ELF to `/home/user/Work/pmr171-open-source/build/flash/power-steps-<fork hash>.elf`, checked to exist, with `pmr171_txcal_check`'s address), panelsim, `node --test web/test/`, `make -s -C firmware check test FLASH_SRC=/nonexistent`: rc 0 with counts. Commit and push after each item, in both repositories where both change. Report `docs/reports/power-steps.md`, at most 30 lines: what changed with file:line, the CAT decode and its source, the protocol choice, tests and whether each failed before, checks with counts, the ELF, Next. Hand back at most 4 lines.
