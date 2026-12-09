# legacy-startup: start-up checks, EEPROM type and PA bias from our own tables (purge job 3: S1, T2, E2, the B1 trace)

Agent: pmr171-dev, Opus high (the calibration read and the PA bias path; an Opus xhigh review follows). Call budget 85, hard: 12 for reading, 45 for the change and its tests, 28 for the checks and the report. Run times on this busy machine: a build 3-6 min (builds queue on a lock), panelsim 15-25 min, `make -C firmware check test` 30-45 min. Run each long one detached with a summary file and wait on it yourself in calls of at most 280 s (`timeout 280 tail --pid=PID -f /dev/null`); the waits count in the budget. Never end a turn or hand back with a run going. Past about 150k tokens of context with work left: commit, push, write what's left at the end of the report and stop. Never guess (a hard rule since 8 Dec 2026). Written 9 Dec 2026 by the coordinator.

## Why
The owner, 8 Dec 2026: "we really need to purge or rewrite every piece of the old firmware so it doesnt keep coming up and giving us problems", and 9 Dec: "Do the code cleanup jobs as well". `docs/legacy-purge-plan.md` § 3 job 3 and rows S1, T2, E2, B1. Jobs 4, 5 and 7 are merged (`legacy-draws`, `menu-out`, `legacy-fonts`); `txif-import` (the calibration path) is merged.

## Start
Worktree `/home/user/Work/pmr171-wt/legacy-startup`, branch `legacy-startup` in both repositories (main 30fd2657, fork 6b2686b0: master and pmr171 with `legacy-fonts` merged, its merge check still to run). Read by search and ranges: the plan's rows S1, T2, E2, B1 and § 2 (the guard: `tools/check-legacy-symbols.sh`, `tools/legacy-symbols.txt`), `docs/reports/legacy-fonts.md` (what it left for this job), `Pmr171_StartupSet`, `StartUpScreenFinish`, `serial_eeprom.c:371-463`, `RadioManagement_SetPaBias`, `RadioManagement_ValidateFrequencyForTX`, the model table (`rfp_board.c`, `eepromcal_power_steps`).

## What to do
1. **S1**: the start-up rows come from a table of checks keyed by model id and board variant (PMR-171 now; TBR-119 and Q900 rows present and marked not known where they are). UHSDR's checks that don't apply to this hardware (oscillator, MCP9801, the SWR bridge mod, `ts.pa_bias == 0`, the firmware version update) go; any that does apply is kept as our row. No red PA line on a PMR-171 whose calibration read is ok.
2. **E2**: the serial EEPROM type fixed per model id from that table instead of UHSDR's probe; keep `ReadBulk`; nothing writes, ever (the EEPROM check and its negative test must still pass).
3. **T2**: UHSDR's `ts.pa_bias` and `RadioManagement_SetPaBias` out of the PMR-171 build; the bias comes from our power glue as now. The DAC values and the order of every write at a key-up stay exactly as they are: prove it with a host test of the key-up ops (before and after equal), and say in the report which file:line sets each DAC channel.
4. **B1 trace**: whether `RadioManagement_ValidateFrequencyForTX` defers to `Pmr171TxPolicy` on every TX path (VFO, CAT, link, channels, apps), file:line each. If any path skips the policy, fix it (the TX range and TX lock decide, never UHSDR's band table) with a test; if all defer, say so.
5. Removed symbols on `tools/legacy-symbols.txt` (§ 2's rules); show the guard failing with one put back (say which). Tests for the table per model.

TX Lock's default, the TX range's default, the power steps, the watt limit and every protection stay as they are.

## Leave alone
Calibration data, the EEPROM contents, `tools/swd/`, `firmware/dmr/`, `firmware/dmrboot/`, the channel record (`chan-steps` is changing it). Sectors 0, 14 and 15 and the serial EEPROM: never erased or written. No device, no `openocd`, no USB serial port, no key-up. Leave `STATUS.md`, `README.md`, `CHANGELOG.md`, `docs/public/` alone. Scratch under `$CLAUDE_JOB_DIR/tmp/lstart-*`. Every run through `tools/capped.sh`.

## Checks
On your final code: `tools/build-uhsdr.sh firmware-pmr171` and `firmware-pmr171-rx` (rc 0, warnings at most 36, layout ok, pins ok, legacy guard ok, EEPROM check ok, bank 1 free stated, floor 65,536 B; ELF to `/home/user/Work/pmr171-open-source/build/flash/legacy-startup-<fork hash>.elf`, checked to exist), panelsim (any scene that changes: say why), `node --test web/test/`, `make -s -C firmware check test FLASH_SRC=/nonexistent`: rc 0 with counts. Commit and push after each item, in both repositories where both change. Report `docs/reports/legacy-startup.md`, at most 25 lines: per item what changed with file:line, the key-up ops test, the B1 answer, symbols listed, bytes freed, checks with counts, the ELF, what's left. Hand back at most 4 lines.
