# chansets-1: CB, marine VHF, and 2 m and 70 cm channels ready in the tester build

Agent: pmr171-dev, Opus high (code in the tester image that writes the channel store). Call budget 40, hard: 5 for reading, 15 for the tables and their tests, 8 for the glue and the menu, 12 for the checks and the report. Run times: each build 3-6 min (builds queue on a lock; a merge check may be building when you start), panelsim about 5 min, `make check test` 5-15 min. Run each long one detached and wait in calls of at most 280 s; the waits count in the budget. Written 5 Dec 2026 02:42 UTC by the coordinator. Past about 150k tokens of context with work left: commit, push, write what's left at the end of the report and stop.

The owner (5 Dec 2026): "It would be nice actually to have the cb channels pre programmed. Marine channels, and 70cm and 2m handy frequencies pre programmed", then "I'd like it loaded at default for this build".

## Start

Worktree `/home/user/Work/pmr171-wt/chansets`, branch `chansets` in both repositories (main a9ee5d0a, fork b7e1a214). Read by grepping and reading ranges only: `firmware/channel/channel_manager.h` (the record, the backend, `chan_write_record`), `firmware/chanstore/chanstore.h` (1000 channels), `uhsdr/mchf-eclipse/drivers/pmr171/pmr171_chan_glue.c` (`Pmr171Chan_Init`: the first-start stock import; `Pmr171Chan_ImportStock`: the menu's import, asked first), `pmr171_txpolicy_glue.h` (the region setting, `txp_region_t`), and how the channel import's menu row is built.

## What to do

1. **The tables**, in a new host-testable module `firmware/chansets/` (plain C, no UHSDR headers), keyed by the region setting:
   - **CB**, 40 channels, 26.965-27.405 MHz, the standard plan with 23, 24 and 25 out of order. AM for ITU 2, Canada and US; FM for ITU 1; AM for ITU 3 and none. Names like `CB 01`.
   - **Marine VHF**, ITU channels 01-28 and 60-88: duplex ones with the ship's TX 4.6 MHz below the coast's, simplex ones on the ship's frequency; Canada and US use their simplex "A" channels where they differ (for example 22A, 157.100 MHz). Channel 70 (DSC), 87B and 88B (AIS) and the weather channels WX1-WX7 (Canada and US, 162.400-162.550 MHz) are receive only: if the record or the TX policy has a way to mark a channel receive only, use it; if not, leave them out and say so. FM, the channel model's wide setting.
   - **2 m and 70 cm**, by region: the FM calling and a few simplex frequencies, the SSB calling frequency, APRS, and the ISS downlink (receive). ITU 2, Canada, US: for example 146.520 and 446.000 FM, 144.200 and 432.100 SSB, 144.390 APRS. ITU 1: 145.500 and 433.500 FM, 144.300 and 432.200 SSB, 144.800 APRS. None: both lists.
   - Each set in a fixed block of channel numbers near the top of the 1000 (pick blocks clear of the stock import's numbers, and write them in the module's header), so a set is easy to find and reload. Names at most 12 ASCII characters.
   Frequencies only from well-known channel plans; mark any you are less than sure of in the report rather than guess.
2. **Loading.** On the first start, after the stock import (or when there is nothing to import), write the sets for the current region into their blocks, skipping any slot already in use. Add a menu row by the channel import, "Load channel sets", asked first like the import: it writes the sets for the current region into their blocks, replacing what is in those blocks only. The owner's radio already has a store, so it gets the sets through this row. All writes go through the channel manager; the store's format does not change.
3. **Tests**: host tests for the tables: anchors (CB 1 26.965, 19 27.185, 23 27.255, 24 27.235, 40 27.405; marine 16 156.800 simplex, 06 156.300, 26 ship 157.300 and coast 161.900, 22A 157.100 in Canada and US; WX1 162.550), no two entries on one slot, names fit, every frequency in the radio's receive range, and the blocks don't overlap. A panelsim scene for the new menu row if the menu changes the screen.

Don't change the release name, TX Lock's default or the TX range's default. TX on these channels follows the TX range setting as any frequency does.

## Leave alone

`web/`, the store's format, `tools/swd/`, the expander's band select and the clocks. Sectors 0, 14 and 15 and the serial EEPROM: never erased or written, and the flash guard's checks must still pass. No device, no `openocd`, no USB serial port, no key-up. Don't touch `STATUS.md`, `docs/status-archive.md` or `docs/tester-guide.md`. Scratch under `$CLAUDE_JOB_DIR/tmp/cs-*`, never `/tmp`. Every test, simulator and runner through `tools/capped.sh`. Stop every run you start; never hand back with one going.

## Checks

- `make -s -C firmware check test` through `tools/capped.sh`: rc 0, with the names of any failing;
- `tools/build-uhsdr.sh firmware-pmr171`, then `firmware-pmr171-rx`, then `both`, once each and never two at a time: warnings 37, 37 and 38, no bool order FAIL; `tools/check-pmr171-layout.sh` on each pmr171 ELF, with bank 1 free;
- `~/Work/.venv/bin/python -I tools/panelsim/check.py` through `tools/capped.sh`: rc 0, every scene passing, with the count.

Commit and push after each step, in both repositories where both change.

## Report

`docs/reports/chansets.md`, at most 30 lines: the blocks and how many channels each region gets, how receive-only channels are handled, any frequency you are less than sure of, the checks with their results, Next. Commit it alone. Push the branch in both repositories. Hand back at most 4 lines.
