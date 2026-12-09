# tx-vu: our rules decide TX above 32 MHz, not UHSDR's (6 m, VHF, UHF)

Agent: pmr171-dev, Opus high (the TX path and the PA; keying goes into a real antenna: there is no dummy load). Call budget 85, hard: 15 for reading, 42 for the change and its tests, 28 for the checks and the report. Run times on this busy machine: a build 3-6 min (builds queue on a lock), panelsim 15-25 min, `make -C firmware check test` 30-45 min. Run each long one detached with a summary file and wait on it yourself in calls of at most 280 s (`timeout 280 tail --pid=PID -f /dev/null`); the waits count. Never end a turn or hand back with a run going. Past about 150k tokens of context with work left: commit, push, write what's left and stop. Never guess (a hard rule since 8 Dec 2026). Written 9 Dec 2026 by the coordinator.

## Why
The owner, 9 Dec 2026: "Well remove the uhsdr rule.. Its our radio. We need to continue tx tests." `legacy-startup`'s B1 trace: every TX path goes through `Pmr171TxPolicy_Check`, but fork `drivers/ui/radio_management.c:1112` (`RadioManagement_ValidateFrequencyForTX`) still applies UHSDR's PA range (`mchf_pa.min_freq`-`max_freq`, 1.8-32 MHz), so every key-up above 32 MHz is refused whatever the TX range setting says (`CLAUDE.md`: regional, filters (the default), wide open). The coordinator will self-test 6 m, 2 m and 70 cm at the lowest power step once this is built.

## Start
Worktree `/home/user/Work/pmr171-wt/tx-vu`, branch `tx-vu` in both repositories (main 32af0985, fork 6b2686b0: master and pmr171 with `legacy-fonts` merged locally). Read by search and ranges: `RadioManagement_ValidateFrequencyForTX` and its callers, `firmware/txpolicy/` (the hardware bound by model and the TX range), `firmware/txswitch/` (the VHF/UHF row, PA9), `firmware/txcarrier/` (FM from 17 MHz goes to the BK4819 direct), the watt limit (`docs/reports/power-limit.md`: 6 W VHF/UHF), the SWR trip and meters by band, `docs/reports/tx-static.md`, `docs/hardware-reference.md` (TX/RX sequence, the antenna ports).

## What to do
1. **The rule**: on `PMR171_BOARD`, `ValidateFrequencyForTX` no longer uses `mchf_pa`'s range; the bound is ours: the TX range setting and the hardware bound by model id and board variant from our tables (as the receive filters do). Other UHSDR boards keep theirs.
2. **The oscillator check** in the same function (`osc->prepareNextFrequency(...)`): what it does on the PMR-171 above 32 MHz and whether it refuses there. If it does, on `PMR171_BOARD` the check is our own TX plan's (txcarrier's refusal reasons), never a silent refusal.
3. **Every other gate above 32 MHz** on the key path, file:line each: txswitch's VHF/UHF row and its DAC values, txcarrier's BK4819 direct path, the watt limit, the SWR trip and its coupling factors per band, the forward/reflected meters there. Any value not known refuses with its own reason (in the refusal list and the panel's words), never a guessed value. Fix only what is plainly a leftover UHSDR bound; leave a protection that is ours.
4. **A table in the report**: on this radio (PMR-171, variant A 2), for 50.2, 52.525, 146.52, 147.42, 446.0 and 445.95 MHz in FM, and USB on 50.125 and 144.2: keys, or refused with which reason; with the TX range at filters and at wide open.
5. **CAT mode set**: on master (9 Dec 12:12 UTC), CAT 0x0A with (USB, USB) was echoed but the mode stayed FM. Find why (`glue_set_mode`, `mode_from_cat`, `RadioManagement_IsApplicableDemodMode`); if it's a bug, fix it with a test. The coordinator's SSB self-tests need it.
6. **Tests**, host: the validate path above 32 MHz at each TX range choice and past the hardware bound; each new refusal; the CAT mode set. Show three failing with their edit taken out (say which).

TX Lock's default, the TX range's default, the power steps, the watt limit, the SWR trip and every protection stay as they are.

## Leave alone
Calibration data, the EEPROM, `tools/swd/`, `firmware/dmr/`, `firmware/dmrboot/`, the channel record. Sectors 0, 14 and 15 and the serial EEPROM: never erased or written. No device, no `openocd`, no USB serial port, no key-up. Leave `STATUS.md`, `README.md`, `CHANGELOG.md`, `docs/public/` alone. Scratch under `$CLAUDE_JOB_DIR/tmp/txvu-*`. Every run through `tools/capped.sh`.

## Checks
On your final code: `tools/build-uhsdr.sh firmware-pmr171` and `firmware-pmr171-rx` (rc 0, warnings at most 36, layout ok, pins ok, legacy guard ok, bank 1 free stated, floor 65,536 B; ELF to `/home/user/Work/pmr171-open-source/build/flash/tx-vu-<fork hash>.elf`, checked to exist), panelsim, `node --test web/test/`, `make -s -C firmware check test FLASH_SRC=/nonexistent`: rc 0 with counts. Commit and push after each item, in both repositories where both change. Report `docs/reports/tx-vu.md`, at most 30 lines: per item what changed with file:line, item 4's table, tests and which failed with their edit out, checks with counts, the ELF, Next. Hand back at most 4 lines.
