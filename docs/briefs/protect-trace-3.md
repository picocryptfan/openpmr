# protect-trace-3: the stock's SWR averaging, the per-band trims and the TX timer with PTT held

Agent: pmr171-dev, Opus high. Call budget 16, hard: about 4 per item, the last 4 for the doc, the report, the commit and the process check. Items are in priority order: if calls run short, the last ones go undone. Written 29 Nov 2026 20:26 UTC by the coordinator. Owner's decisions: `STATUS.md` § Decisions in force. `docs/reports/protect-trace-2.md` § Next.

## Why

protect-trace-2 found the SWR trip takes 25 results at one per 70-80 ms main-loop pass or slower, so between about 2 s and 10 s, depending on how many passes the stock averages into one result (`swrm+0x24`). That time matters on this radio: the owner tunes through an ATU, which shows a high SWR for a moment, and a trip much faster than the stock's would cut the tuner off. The per-band SWR and forward power trims and the TX timer with PTT held were left undone.

## Read only

- `docs/reports/protect-trace-2.md` and `docs/reports/protect-trace.md` (both whole, short), `docs/reports/adc-meters.md` (the SWR input), `docs/reports/eeprom-import.md` (how config ids are named).
- `tools/stock-ana.sh` and `tools/stockana/graph.py` headers (`STOCK_ANA_DIR` is set for you). Case and row numbers from `stock-ana.sh cases`, never from `jt`.

## What to do

Worktree `~/Work/pmr171-wt/protect-trace-3`, branch `protect-trace-3` here (the coordinator makes it and sets the commit identity). Docs only, no builds.

1. The SWR averaging at `swrm+0x24`: how many meter passes make one SWR result, so the trip's time is one number in milliseconds (with its confidence).
2. The per-band SWR and forward power trims: their config ids in the stock's store, defaults and ranges, and the menu or calibration screen that sets them, if any.
3. The TX timer: after it unkeys, whether a PTT still held keys again, and whether it warns first.
4. `docs/stock-firmware.md`: the facts in our own words with confidences.

## Leave alone

No device, no `openocd`, no fork, no `firmware/` code, no builds. `~/Work/pmr171-re`. Commit nothing from `vendor/` or `swd/`, no stock disassembly or byte dumps, no listings in the repository, no values from this unit (the stock's ids, defaults and ranges are fine).

## Checks

- `make -s -C firmware check test` passes (nothing in it should change).
- Run anything that can loop under `timeout`. Before handing back, list the processes in your worktree and stop yours by pid.
- Small commits, plain one-line messages, no trailers; push each (`git push -u origin protect-trace-3` the first time).
- Running record: write `docs/reports/protect-trace-3.md` at your first commit and keep it current. Commit it with each docs commit, never in a call of its own.

## Done when

Each item is answered with a confidence or named as not found. Report at `docs/reports/protect-trace-3.md` (at most 30 lines): per item what the stock does, where tx-protect's choices differ (read `docs/reports/tx-protect.md` on `origin/tx-protect` if it exists), Next. Hand back at most 12 lines.

## After

The coordinator merges `protect-trace-3` and puts any change to tx-protect's limits in the next building job that touches it.
