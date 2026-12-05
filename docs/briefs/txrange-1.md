# txrange-1: Regional TX range includes the region's CB, marine, MURS, FRS/GMRS and like services

Agent: pmr171-dev, Opus high (TX policy: what the radio may transmit on). Call budget 30, hard: 6 for reading, 12 for the tables and code, 4 for tests, 8 for the checks and the report. Build `firmware-pmr171` only (the merge check builds the other two); it takes 3-6 min and queues on a lock. `make check test` takes 5-15 min. Run each long one detached and wait in calls of at most 280 s. Written 5 Dec 2026 05:35 UTC by the coordinator. Past about 150k tokens of context with work left: commit, push, write what's left at the end of the report and stop.

The owner (5 Dec 2026, CLAUDE.md): the TX range has three choices, "regional, what's covered by the filters, and wide open". Regional is the selected region's bands inside the filter bound, and "on based on ham region + cb,marine, murs, etc.". No channel is TX-locked by default. The SWR trip and every other protection hold in all three. Filters stays the default.

## Start

Worktree `/home/user/Work/pmr171-wt/txrange`, branch `txrange` in both repositories (main a946cc15, fork 4e1701e7). Read by grepping and reading ranges only: `firmware/txpolicy/` (`txp_region_t`, `TXP_RANGE_REGIONAL`, the region tables), its host tests, `firmware/chansets/` (the CB, marine, MURS and FRS/GMRS channel plans by region), and `pmr171_txpolicy_glue.c`.

## What to do

1. **Regional adds the services**: for each region, its CB band, marine VHF (the ship transmit channels), MURS and FRS/GMRS (where the region has them), PMR446 for ITU 1, and any like service of the same kind the region tables hold. Use the edges from the chansets tables, so the two always agree, and only inside the filter and PA bound. Keep each service's mode and bandwidth rules where the policy has them. If the policy has no such rules, add none, and say so.
2. **Nothing else changes**: Filters (the default) and Wide open stay as they are, and so do TX Lock and its default, the SWR trip and every protection.
3. **Tests**: host tests that Regional allows a CB, a marine, a MURS and an FRS frequency in ITU 2/Canada/US; that it refuses one just outside each; that PMR446 is allowed in ITU 1; that the region "none" has nothing extra; and that Filters and Wide are unchanged.

## Leave alone

`web/` (unless the brief says), the store's format, `tools/swd/`, the expander's band select and the clocks. Sectors 0, 14 and 15, the option bytes and the serial EEPROM: never erased or written, and the flash guard's checks must still pass. No device, no `openocd`, no USB serial port, no key-up. Don't touch `STATUS.md`, `docs/status-archive.md` or `docs/tester-guide.md`. Every test, simulator and runner goes through `tools/capped.sh`. A program that crashes once is a finding: never run it in a loop. Stop every run you start; never hand back with one going. Another job (watchdog) is changing the main loop and flash timing. Scratch goes under `$CLAUDE_JOB_DIR/tmp/tr-*`, never `/tmp`.

## Checks

- `make -s -C firmware check test` through `tools/capped.sh`: rc 0, with the names of any failing;
- `tools/build-uhsdr.sh firmware-pmr171`: warnings 37, no bool order FAIL, flash guard passing; `tools/check-pmr171-layout.sh` on its ELF, with bank 1 free;
- panelsim only if the TX range menu text changed.

Commit and push after each step, in both repositories where both change.

## Report

`docs/reports/txrange.md`, at most 20 lines: the services added per region with their edges, what stayed the same, the tests and checks with their results, Next. Commit it alone. Push both repositories. Hand back at most 4 lines.
