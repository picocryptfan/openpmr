# fan-quiet-1: no fan noise at start-up, the PA still cooled

Agent: pmr171-dev, Opus high (fan control keeps the PA cool: safety). Call budget 30, hard: 6 for reading, 12 for the fix and its test, 12 for the checks and the report. Run times: each build 3-6 min (builds queue on a lock; another job or a merge check may be building), panelsim about 5 min, `make check test` 5-15 min. Run each long one detached and wait in calls of at most 280 s; the waits count in the budget. Written 5 Dec 2026 04:30 UTC by the coordinator. Past about 150k tokens of context with work left: commit, push, write what's left at the end of the report and stop.

The owner (5 Dec 2026), on our firmware: "The fan noise at startup needs to go."

## Start

Worktree `/home/user/Work/pmr171-wt/fan-quiet`, branch `fan-quiet` in both repositories (main 17c07b95, fork e013b29d). Read by grepping and reading ranges only:
- `uhsdr/mchf-eclipse/drivers/pmr171/pmr171_lights_glue.c`: `fan_level` starts at `LIGHTS_FAN_FULL` "full until a reading", PG12 set up on the first pass of `Pmr171Lights_Poll`;
- the fan rule in `firmware/` (`struct lights_fan`, FAN-EN-TEMP id 498, FAN-AUTO id 499) and where the PA temperature comes from, and when its first reading arrives;
- `docs/hardware-reference.md` § "Lights and fan as our firmware drives them" and line 159, `docs/pin-map.md` PG12 row, `docs/stock-firmware.md` FAN-EN-TEMP and FAN-AUTO rows.

## What to do

1. **Find why it is loud**: how long the fan runs full after power-on and why (no temperature reading yet, a reading that never arrives, PG12's state before our first pass, or the stock bootloader's handover). Give the times from the code; say what is read from code and what is a guess.
2. **What the stock does at start-up**, if the docs say; if not, read the stock fan routine in `~/Work/pmr171-re/swd/dump-*/flash_2M.bin` (local only, never committed or quoted; describe it in your own words with addresses) only if the budget allows.
3. **The fix**: the fan stays off (or at the stock's start-up level) from power-on until the fan rule has a real temperature, and the first reading comes as early as it safely can. The PA must never go uncooled: during TX the fan runs as the rule says, and if the temperature can't be read (a failed or missing sensor, not just "not yet") it runs full, as now. Keep the setting ids and their defaults. A host test for the rule's start-up: off before the first reading, the rule after it, full on a failed sensor, full or per the rule in TX.

Don't change the release name, TX Lock's default or the TX range's default.

## Leave alone

`web/`, the store's format, `tools/swd/`, the expander's band select and the clocks. Sectors 0, 14 and 15 and the serial EEPROM: never erased or written, and the flash guard's checks must still pass. No device, no `openocd`, no USB serial port, no key-up. Don't touch `STATUS.md`, `docs/status-archive.md` or `docs/tester-guide.md`. Another job (menu-quiet) is changing `drivers/ui/menu/ui_menu.c` and `pmr171_menu_glue.c`: don't touch them. Scratch goes under `$CLAUDE_JOB_DIR/tmp/fq-*`, never `/tmp`. Every test, simulator and runner goes through `tools/capped.sh`. Stop every run you start; never hand back with one going.

## Checks

- `make -s -C firmware check test` through `tools/capped.sh`: rc 0, with the names of any failing;
- `tools/build-uhsdr.sh firmware-pmr171`, then `firmware-pmr171-rx`, then `both`, once each and never two at a time: warnings 37, 37 and 38, no bool order FAIL; `tools/check-pmr171-layout.sh` on each pmr171 ELF, with bank 1 free;
- `~/Work/.venv/bin/python -I tools/panelsim/check.py` through `tools/capped.sh`, only if a file it builds changed: rc 0, every scene passing, with the count.

Commit and push after each step, in both repositories where both change.

## Report

`docs/reports/fan-quiet.md`, at most 20 lines: the cause with its times, what the stock does, the fix, how the PA stays cooled (TX, failed sensor), the checks with their results, and a one-line device check for the coordinator (what to listen for and which SWD symbol to read). Next goes at the end. Commit it alone. Push the branch in both repositories. Hand back at most 4 lines.
