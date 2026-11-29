# setup-trace-5: the flag that gates the stock's SWR trim, the AIR band table, setup-trace-4's open item

Agent: pmr171-dev, Opus high. Call budget 16, hard, docs only: about 6 for item 1, 3 for item 2, 4 for item 3, the last 3 for the docs and the report. Items are in priority order. Written 29 Nov 2026 21:21 UTC by the coordinator. `docs/reports/setup-trace-4.md`.

## Why

setup-trace-4 found the stock applies its per-band SWR trim (which only lowers the SWR the trip sees) only when a flag at `ts+0x143` is set, and that flag is untraced. Until it is, our `tx-cal-import` trips on the untrimmed SWR. Whether the trim belongs in our trip depends on what sets the flag. The AIR region's band table and setup-trace-4's item 4 were not reached.

## Read only

`docs/reports/setup-trace-4.md` (all, 30 lines), `docs/briefs/setup-trace-4.md` § item 4 (the addresses still open), `docs/reports/setup-trace-3.md` § Import table, the stock analysis in `$STOCK_ANA_DIR` as the earlier trace jobs used it.

## What to find

1. `ts+0x143`: every writer and reader, what sets and clears it (a menu setting, a config id, a calibration mode, the tuner, a start-up value), and its value in normal use. If it is a setting, its id and default.
2. The AIR region's 17-band table, read the same way as the others.
3. setup-trace-4's item 4, as far as the calls allow.
4. `docs/stock-firmware.md` and `docs/reports/setup-trace.md`: the rows these change, in our own words.

## Leave alone

No device, no `openocd`, no builds, no fork. Commit nothing from `vendor/` or `swd/`, no stock disassembly or byte dumps, no values from this unit.

## Checks

`make -C firmware check test` passes. Small commits, plain one-line messages, no trailers; push each (`git push -u origin setup-trace-5` the first time). Worktree `~/Work/pmr171-wt/setup-trace-5`, branch `setup-trace-5` (the coordinator makes it). The report is the running record, pushed with each commit.

## Done when

Report at `docs/reports/setup-trace-5.md` (at most 30 lines): each item with how sure it is, and one line on whether our trip should apply the trim and when.

## After

The coordinator merges `setup-trace-5` and, if the trim belongs in the trip, adds it to the next TX job's brief.
