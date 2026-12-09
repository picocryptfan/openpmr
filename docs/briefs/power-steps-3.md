# power-steps-3: steps 1-20 only, the watt limit beside the SWR protection, and power-steps' checks

Agent: pmr171-dev, Opus high (TX power). Call budget 70, hard: 6 for reading, 34 for the change, 30 for the checks and the report. Run times on this busy machine: a build 3-6 min, but builds queue on a lock (another TX job builds too: a 12-minute wait has happened), panelsim 15-25 min, `make -C firmware check test` 30-45 min. Run each long one detached with a summary file (`$CLAUDE_JOB_DIR/tmp/ps2-chain2/chain.sh` with a new log folder) and wait in calls of at most 280 s; the waits count in the budget. Never hand back with a run going. Past about 150k tokens of context with work left: commit, push, write what's left at the end of the report and stop. Never guess (a hard rule since 8 Dec 2026). Written 9 Dec 2026 by the coordinator, after 02:30 UTC.

## Why

The owner, 9 Dec 2026, between 02:29 and 02:31 UTC: "Yeah you have to restructure your power level system. Keep it simple. No full or half power, just 1-20 or 1 to 30 with the watt limiter in settings there as a safeguard like the swr protection is." Steps 1-20 (the stock's rule) are kept. `power-steps` and `power-steps-2` did the steps, the fold-back and the stored power (report `docs/reports/power-steps.md`, read § Stored power and both Next sections), but UHSDR's five levels and names (FULL, 5W, 2W, 1W, 0.5W) still show on the PMR-171, and where the watt limit settings sit wasn't checked.

## Start

Worktree `/home/user/Work/pmr171-wt/power-steps`, branch `power-steps` in both repositories (main 38b928a3, fork 810074a1). Read by search and ranges only.

## What to do

1. **Steps only on the PMR-171 family**: the power control is steps 1-20 everywhere the owner can see or set it: the main screen, the menus, the settings table and its link rows, the channel programmer, `docs/protocol.md` and the web app. No FULL, 5W, 2W, 1W or 0.5W name or level is shown or settable on these models. UHSDR's five levels stay only for other UHSDR boards, chosen by the model table (never hard-coded to the PMR-171). Range 1's cap at step 10 and the fold-back stay. Anything hidden or removed gets its line in `development/hidden-settings.md`.
2. **The watt limit beside the SWR protection**: the HF and VHF/UHF watt limit settings sit in the same settings group, next to the SWR trip's settings, on the radio and in the settings table's link rows (ids stay stable). Their meaning doesn't change: a trip that unkeys, as the SWR trip does.
3. Host tests or panelsim scenes for both, each shown failing with its code taken out (say which edit).

TX Lock's default and the TX range's default stay exactly as they are; every TX check and protection holds; the HF power factor rule stays as it is.

## Leave alone

Calibration data, the EEPROM, `tools/swd/`. Sectors 0, 14 and 15 and the serial EEPROM: never erased or written. No device, no `openocd`, no USB serial port, no key-up. Leave `STATUS.md`, `README.md`, `CHANGELOG.md`, `docs/public/` alone. Another job (`tx-carrier`) changes the TX switching and the BK4819 and Si5351 drivers: stay out of those files. Scratch under `$CLAUDE_JOB_DIR/tmp/ps3-*`. Every run through `tools/capped.sh`.

## Checks

On your final code: `tools/build-uhsdr.sh firmware-pmr171` and `firmware-pmr171-rx` (rc 0, warnings at most 36, layout ok, pins ok, bank 1 free stated, floor 65,536 B; ELF to `/home/user/Work/pmr171-open-source/build/flash/power-steps-<fork hash>.elf`, checked to exist), panelsim, `node --test web/test/`, `make -s -C firmware check test FLASH_SRC=/nonexistent`: rc 0 with counts. Commit and push after each item, in both repositories where both change (this brief first). Add § Steps only to `docs/reports/power-steps.md`, at most 20 lines: what changed with file:line, tests and whether each failed before, checks with counts, the ELF, Next. Hand back at most 4 lines.
