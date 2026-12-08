# tx-path: the mic PTT read and the TX switching as the stock does them, so OpenPMR can transmit

Agent: pmr171-dev, Opus high (TX code, the PA). Call budget 90, hard: 10 for reading, 25 for item 1, 40 for items 2-3, 15 for the checks and the report. Run times on this busy machine: a build 3-6 min (builds queue on a lock), panelsim 15-25 min, `make -C firmware check test` 30-45 min. Run each long one detached with a summary file (as `/home/user/.claude/jobs/8d7d82b5/tmp/sv-chain/chain.sh` does) and wait in calls of at most 280 s; the waits count in the budget. Never hand back with a run going. Past about 150k tokens of context with work left: commit, push, write what's left at the end of the report and stop. Never guess (a hard rule since 8 Dec 2026): what you can't check, say is not known and what would settle it. Written 8 Dec 2026 15:40 UTC by the coordinator.

## Why

No OpenPMR build has transmitted: the mic PTT isn't read (`git show origin/ptt-trace:docs/reports/ptt-trace.md`: `gpio.c:233-236`, `Board_PttDahLinePressed` and `Board_DitLinePressed` return false, `uhsdr_board.c:853-868`) and `Board_EnableTXSignalPath` has been a stub since 27 Nov (`uhsdr_board.c:817-823`). The owner, 8 Dec 2026: "today we need a release with everything we have done so far in it including working tx." `docs/reports/tx-static.md` (read it whole, 35 lines) has the stock's PTT pin and its key and unkey sequence step by step, with our matching function and what's missing per step.

## Start

Worktree `/home/user/Work/pmr171-wt/tx-path`, branch `tx-path` in both repositories (main dd10dabb: tx-static's docs on master d2678d2b's parent line; fork fc1e3ea8). Read by search and ranges only: `docs/reports/tx-static.md`, `docs/hardware-reference.md` § TX/RX sequence, `docs/pin-map.md` rows for PG10, PC2, PB8, PB1, PA9, PB12, PB9, the expander glue, that ptt-trace report, and the code each names.

## What to do

1. **ptt-pin**: PG10 as the mic PTT, EXTI falling with pull-up as `docs/pin-map.md` has it; PC2 and PB8 as the paddles in the CW-type modes as the stock does (dit and dah left as UHSDR has them if the stock's isn't decoded; say so). Pins in the model table keyed by model id and board variant, never hard-coded. A press goes to the existing PTT path (`Pmr171Ptt_Press` or what ptt-trace names); the release polled with the stock's 3-tick hold (tick length not known: take the stock's count in our own loop's ticks and name the unit in a comment and the report). Unlike the stock, nothing switches before the TX check passes (the stock sets PA9 high before its checks: we don't). Host tests.
2. **tx-switch**: tx-static's steps 1-11 and the unkey in `Board_EnableTXSignalPath` and its glue, in the stock's order, by band (HF: PB1; VHF/UHF: PA9; the tuner board's code 5 or 7 and back 6 then 4; expander 1 bits 8-10; the LEDs; the codec; the countdown wait). Read the stock's HF branch of step 10 to its end (`tools/stock-ana.sh` on the SWD dump, as tx-static did; any listing stays outside the repository). Every value the stock files can't settle (which DAC1 channel is PA bias and which is drive, the HF DAC values, anything else) goes in one table with a "not known" state, and while any entry the band needs is not known, the key-up is refused with its own reason through the existing refusal path and nothing switches. Check whether UHSDR uses DAC1 channel 1 for speaker volume (`codec.c:131`) on our board and, if the stock uses it for TX, take it off that job; say what the speaker volume uses instead. The unkey runs on every end of TX: PTT release, keep-alive lapse, link close, the TX timer, the SWR trip (the stock's SWR trip leaves the radio in TX with the DACs at 0; ours unkeys fully).
3. **One line to lift**: name in the report the table entries the owner's sitting fills (from tx-static's read list) and exactly where each goes.

TX Lock's default and the TX range's default stay exactly as they are. The SWR trip, the TX timer, the battery and temperature trips and every TX check hold on every path. Each behaviour with a host test or panelsim check shown failing with it taken out (say which edit).

## Leave alone

`tx-indicator` runs beside you (`firmware/txrefuse/`, the main view's TX mark, PTT_STATE to links, the refusal messages): stay out of those; use its refusal path as it is on master, and name in the report any reason you add so the merge joins them. Also `dev-folder`. Calibration data, the EEPROM, `tools/swd/`. Sectors 0, 14 and 15 and the serial EEPROM: never erased or written. No device, no `openocd`, no USB serial port, no key-up. Leave `STATUS.md`, `README.md`, `CHANGELOG.md` alone. Scratch under `$CLAUDE_JOB_DIR/tmp/tp-*`. Every run through `tools/capped.sh`.

## Checks

On your final code: `tools/build-uhsdr.sh firmware-pmr171` and `firmware-pmr171-rx` (rc 0, warnings at most 36, layout ok, bank 1 free stated, floor 65,536 B; ELF to `/home/user/Work/pmr171-open-source/build/flash/tx-path-<fork hash>.elf`, checked to exist), panelsim, `node --test web/test/`, `make -s -C firmware check test FLASH_SRC=/nonexistent`: rc 0 with counts. Commit and push after each item, in both repositories where both change. Report `docs/reports/tx-path.md`, at most 30 lines: per item what was built with file:line, the not-known table, tests and whether each failed before, checks with counts, the ELF, Next. Hand back at most 4 lines.
