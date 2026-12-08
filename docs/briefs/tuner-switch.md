# tuner-switch: the tuner on and off as the stock does it, its icon on the main screen, the stock's tuner settings; settings-g89's checks first

Agent: pmr171-dev, Opus high (TX-side code). Call budget 65, hard: 8 for reading, 12 for item 0, 30 for items 1-3, 15 for the checks and the report. Run times on this busy machine: a build 3-6 min (builds queue on a lock), panelsim 15-25 min, `make -C firmware check test` 30-45 min. Run each long one detached with a summary file (as `/home/user/.claude/jobs/8d7d82b5/tmp/sv-chain/chain.sh` does) and wait in calls of at most 280 s; the waits count in the budget. Never hand back with a run going. Written 8 Dec 2026 02:55 UTC by the coordinator. Past about 150k tokens of context with work left: commit, push, write what's left at the end of the report and stop.

## Why

The owner (8 Dec 2026): the radio's tuner "has to be turned on via the button press. And if someone uses an amplifier with a bigger tuner they will need this one to be off. So tuner needs an on and off switch, with a visual icon on the main screen showing tuner is on or off." And: "We do what stock did. For all tuner preferences and settings." Stock means Guohetec's firmware, never UHSDR's.

## Start

Worktree `/home/user/Work/pmr171-wt/tuner-switch`, branch `tuner-switch` in both repositories (main 430f5f88, fork 8a915088: `settings-g89`, which put the tuner rows 566-571 in the table). Read by search and ranges only: `docs/stock-firmware.md` (the TUNE key row, the Tuner line, SET › VSWR-TUNER and the other tuner rows), `docs/reports/tuner.md`, `docs/reports/tune-limits.md`, `docs/reports/settings-g89.md`, the tuner glue and `firmware/` tuner module, the key routing for TUNE (`uk_route`), the main view's status line.

## What to do

0. **settings-g89's Next 1-2**: panelsim and `make -s -C firmware check test` on 430f5f88/8a915088, fixing what fails; then show its new panelsim checks fail with their behaviour taken out (the low-voltage setter writing the whole byte; `ST_F_TX` off PTT by RTS), and put them back. Say the results in your report.
1. **TUNE short press: tuner on and off**, as the stock: off means bypassed (no relay pattern switched in, the antenna straight through), on means the band's stored match is used. The state is the tuner-on row (566), kept in the store as today, and settable from Settings and the link too. A short message on each press ("Tuner on" / "Tuner off").
2. **The icon on the main screen**: a "T" in the status line as the stock shows it: off dim grey, on white, matched (state 1 after a good tune) green, a failed tune grey with the stock's meaning. Drawn by the main view, never by UHSDR's draw code; a panelsim scene for each state, with a box manifest.
3. **The stock's tuner settings and behaviour**: SWR accepted (1.5-8.0 in steps of 0.1, default 3.0), auto, time, steps, with the stock's ranges and defaults; long TUNE recalls a stored match or starts a tune as the stock's handler does. During a tune the SWR trip is held off as the stock does; the TX timer still ends a tune that runs too long (the coordinator's recommendation to the owner, kept unless the owner says no). The tune itself stays held off in this build ("Tune held off: relays untested") until the relay test with the owner: long TUNE still says so and keys nothing; build the rest so lifting that hold is a one-line change, named in your report. Also: the SWR trip's lowest setting becomes 2, with no "off" (the owner, 8 Dec 2026), from the panel and the link.

Each behaviour with a host test or panelsim check, shown failing with it taken out (say which edit). TX Lock's default and the TX range's default stay exactly as they are; every other protection holds.

## Leave alone

Other jobs run beside you: `app-aprs`, `scope-draw`, `store-v2-tests` (the store, `uhsdr_flash.c`, `firmware/chanstore/`). Stay out of their files. Calibration data, the EEPROM, `tools/swd/`. Sectors 0, 14 and 15 and the serial EEPROM: never erased or written. No device, no `openocd`, no USB serial port, no key-up. Leave `STATUS.md`, `README.md`, `CHANGELOG.md` alone. Scratch under `$CLAUDE_JOB_DIR/tmp/ts-*`. Every run through `tools/capped.sh`.

## Checks

On your final code: `tools/build-uhsdr.sh firmware-pmr171` (rc 0, warnings at most 36, layout ok, bank 1 free stated, floor 65,536 B; ELF to `/home/user/Work/pmr171-open-source/build/flash/tuner-switch-<fork hash>.elf`, checked to exist), panelsim, `node --test web/test/`, `make -s -C firmware check test`: rc 0 with counts.

Commit and push after each step, in both repositories where both change. Report `docs/reports/tuner-switch.md`, at most 25 lines: item 0's results, what the stock does and what was built for each item, tests and whether each failed before, checks with counts, the ELF, the one-line change that lifts the tune hold, Next. Hand back at most 4 lines.
