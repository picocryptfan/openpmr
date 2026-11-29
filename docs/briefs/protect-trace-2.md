# protect-trace-2: where the stock's SWR trip clears, how fast SWR results come, and the per-band trims

Agent: pmr171-dev, Opus high. Call budget 18, hard: about 4 per item, the last 6 for the doc, the report, the commit and the process check. Items are in priority order: if calls run short, the last ones go undone. Written 29 Nov 2026 20:21 UTC by the coordinator. Owner's decisions: `STATUS.md` § Decisions in force. `docs/reports/protect-trace.md` § Not found.

## Why

protect-trace left three things open that the protection code needs: when the stock's high-SWR latch clears, how often a new SWR result is made while keyed (so "25 in a row" becomes a time), and the config ids of the per-band SWR and forward power trims. tx-protect is being built with its own choices for the first two; this sets them against the stock.

## Read only

- `docs/reports/protect-trace.md` (all of it), `docs/reports/adc-meters.md` (the SWR input and its ADC set-up), `docs/reports/eeprom-import.md` (how config ids are named).
- `tools/stock-ana.sh` and `tools/stockana/graph.py` headers (`STOCK_ANA_DIR` is set for you). Case and row numbers from `stock-ana.sh cases`, never from `jt`.

## What to do

Worktree `~/Work/pmr171-wt/protect-trace-2`, branch `protect-trace-2` here (the coordinator makes it and sets the commit identity). Docs only, no builds.

1. The high-SWR latch: every place it is cleared (key-up, PTT release, a timer, a menu, a mode or band change), and whether TX keys again while it is set.
2. The SWR result rate while keyed: what starts each SWR result (a timer, the ADC's DMA, the main loop) and its period, so 25 results is a time in milliseconds.
3. The per-band SWR and forward power trims: their config ids in the stock's store, their defaults and ranges, and the menu or calibration screen that sets them, if any.
4. The TX timer: after it unkeys, whether a PTT still held keys again, and whether the timer warns first.
5. `docs/stock-firmware.md`: the facts in our own words with confidences.

## Leave alone

No device, no `openocd`, no fork, no `firmware/` code, no builds. `~/Work/pmr171-re`. Commit nothing from `vendor/` or `swd/`, no stock disassembly or byte dumps, no listings in the repository, no values from this unit (ids, defaults and ranges are the stock's, fine).

## Checks

- `make -s -C firmware check test` passes (nothing in it should change).
- Run anything that can loop under `timeout`. Before handing back, list the processes in your worktree and stop yours by pid.
- Small commits, plain one-line messages, no trailers; push each (`git push -u origin protect-trace-2` the first time).
- Context: past about 150k tokens with work left, commit, push, list what's left in the report and stop.
- Running record: write `docs/reports/protect-trace-2.md` at your first commit and keep it current. Commit it with each docs commit, never in a call of its own.

## Done when

Each item is answered with a confidence or named as not found. Report at `docs/reports/protect-trace-2.md` (at most 35 lines): per item what the stock does, where tx-protect's choices differ (read `docs/reports/tx-protect.md` on `origin/tx-protect` if it exists), Next. Hand back at most 15 lines.

## After

The coordinator merges `protect-trace-2` and puts any change to tx-protect's limits in the next building job that touches it.
