# tx-vu-3: tx-review-7's must-fix and two should-fixes; nothing restricts TX outside the ham bands

Agent: pmr171-dev, Opus high (the TX path and its protections). Call budget 85, hard: 15 for reading, 42 for the changes and their tests, 28 for the checks and the report. Run times on this busy machine: a build 3-6 min (builds queue on a lock), panelsim 15-25 min, `make -C firmware check test` 30-45 min. Run each long one detached with a summary file and wait on it yourself in calls of at most 280 s (`timeout 280 tail --pid=PID -f /dev/null`); the waits count. Never end a turn or hand back with a run going. Past about 150k tokens of context with work left: commit, push, write what's left and stop. Never guess (a hard rule since 8 Dec 2026). Written 9 Dec 2026 by the coordinator.

## Why
`tx-review-7` (`/home/user/Work/pmr171-wt/tx-review-7/docs/reports/tx-review-7.md`, read it whole) found one must-fix before 1.0-beta1-test.9 and four should-fixes in `tx-vu-2`. And the owner, 9 Dec 2026: "Don't mention anything about tx outside ham bands and don't restrict it either."

## Start
Worktree `/home/user/Work/pmr171-wt/tx-vu-3`, branch `tx-vu-3` in both repositories (main 8baf099d, fork a6daab40: everything for test.9, merged). Read by search and ranges: the review's file:line for each item below, `docs/reports/tx-vu.md` § tx-vu-2, `RadioManagement_ToggleVfoAB`, the CAT dispatcher (0x0A, 0x1B, 0x1C), the link's key messages, `uhsdr_main.c:405-430`, the coupling band choice (`radio_management.c` near 1768-1800) and refusal 59's check, `Pmr171EepromCal_HfFactor`, `txsw_cal_refused`, `txp_hw_bound`.

## What to do
1. **Must fix**: no VFO swap changes the mode, frequency or path while keyed, by any route (CAT 0x1B, the A/B key, the link's key messages, CAT 0x1C split): refused in TX the way CAT 0x0A now is, or checked again by the TX policy and refusals before it applies. The review's breaking input as a host test, failing with the fix out; each other route tested or shown unreachable in TX (file:line).
2. **Should fix (a)**: at start-up the store's coupling factor wins over UHSDR's saved value (`uhsdr_main.c:426` after `:414`), kept to 50-150; a test.
3. **Should fix (b)**: refusal 59 and the meter use the same frequency to pick the coupling band (the review: the meter uses the LO, 59 the dial); a test at a band edge.
4. **Nothing restricts TX outside the ham bands** (the owner's words above): at the default TX range, every frequency inside the hardware bound below 60 MHz keys or refuses exactly as a ham-band frequency with the same mode would. Check each per-band lookup on the key path (the coupling band for 59, `HfFactor` and the TX values for 45, the filter and switch rows, the power factor): a frequency between ham bands takes the band it falls in or the neighbouring band's value, as `menu-out-fix-6` did for the power factor, never a refusal for being outside a ham band. A host test sweeping the HF bound at 5 kHz steps in USB and AM at the default range: no refusal a ham-band frequency of the same mode doesn't get. If a lookup refuses there, fix it the same way and say so. The TX range's three choices, TX Lock and every protection stay as they are. Don't add any text about this to docs or comments meant for users.
5. If the budget allows, the review's (d): a host test of the refusal chain in `radio_management.c`. Leave (c) (the link's SET and CAT dropping AM, the link dropping NFM) for a later job: say so in the report.

TX Lock's default, the TX range's default, the power steps, the watt limit, the SWR trip and every protection stay as they are.

## Leave alone
Calibration data, the EEPROM, `tools/swd/`, `firmware/dmr/`, `firmware/dmrboot/`, the channel record. Sectors 0, 14 and 15 and the serial EEPROM: never erased or written. No device, no `openocd`, no USB serial port, no key-up. Leave `STATUS.md`, `README.md`, `CHANGELOG.md`, `docs/public/` alone. Scratch under `$CLAUDE_JOB_DIR/tmp/txvu3-*`. Every run through `tools/capped.sh`.

## Checks
On your final code: `tools/build-uhsdr.sh firmware-pmr171` and `firmware-pmr171-rx` (rc 0, warnings at most 36, layout ok, pins ok, legacy guard ok, bank 1 free stated, floor 65,536 B; ELF to `/home/user/Work/pmr171-open-source/build/flash/tx-vu-3-<fork hash>.elf`, checked to exist), panelsim, `node --test web/test/`, `make -s -C firmware check test FLASH_SRC=/nonexistent`: rc 0 with counts. Commit and push after each item, in both repositories where both change. Report `docs/reports/tx-vu-3.md`, at most 25 lines: per item what changed with file:line, the tests and which failed with their edit out, item 4's sweep result, checks with counts, the ELF, what's left. Hand back at most 4 lines.
