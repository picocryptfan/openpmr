# setup-trace-4: the stock's band edges, the trims' readers and whether its SWR trip sees the trimmed SWR

Agent: pmr171-dev, Opus high. Call budget 16, hard: about 4 for item 1, 5 for item 2, 3 for item 3, 2 for item 4, the last 2 for the doc, the report, the commit and the process check. Items are in priority order: if calls run short, the last ones go undone. Written 29 Nov 2026 20:53 UTC by the coordinator. Owner's decisions: `STATUS.md` § Decisions in force. `docs/reports/setup-trace-3.md` § Next.

## Why

The building job `tx-cal-import` (brief written) carries the stock's per-band forward and SWR trims and TX bias into our meters and SWR trip. It has to guess three things the traces left open: the frequency edges of the stock's band index `ts+0xab`, which band each trim id belongs to (assumed: slot k is band index k), and whether the stock's SWR trip compares the SWR before or after the trim. A wrong guess puts this unit's calibration on the wrong band or trips at the wrong SWR.

## Read only

- `docs/reports/setup-trace-3.md` (all), `docs/reports/setup-trace-2.md`, `docs/reports/protect-trace-3.md` and `-4.md` (all short), `docs/reports/adc-meters.md` (the SWR meter struct `0x24016fc0`, the trip rule), `docs/briefs/tx-cal-import.md` items 2 and 4 (what the building job needs).
- `tools/stock-ana.sh` and `tools/stockana/graph.py` headers (`STOCK_ANA_DIR` is set for you). Case and row numbers from `stock-ana.sh cases`, never from `jt`.

## What to do

Worktree `~/Work/pmr171-wt/setup-trace-4`, branch `setup-trace-4` here (the coordinator makes it and sets the commit identity). Docs only, no builds.

1. The band index `ts+0xab`: its writer and the table it reads, so each index 0-15 gets its lower and upper frequency (or the rule, if it is computed), with a confidence. Say whether it is the same index the receive filters use.
2. The trims' readers: find the halfword loads of the SWR trims (45-55, 496-498) and the forward trims (499-509, 527-531) another way than setup-trace-3 tried (the config table's base plus the id's offset, a copy into RAM at start-up, or the meter code at `0x08046638` and `0x0805cf90` and what it multiplies by), so each id gets its band with a confidence, or name it as not found.
3. The SWR trip: whether the 25-result count (adc-meters) compares the SWR before or after the SWR trim, and whether the meter shows the same value.
4. If calls remain: `0x080427d6`, `0x0805ce0e`, `0x080731b8` (does the TX bias re-apply while keyed, on a band or power change?), the consumer of `0x0807ee40`, and what writes `0x2405d2d0`.
5. `docs/stock-firmware.md` and `docs/reports/setup-trace.md`'s rows: the facts in our own words with confidences, edited in place.

## Leave alone

No device, no `openocd`, no fork, no `firmware/` code, no builds. `~/Work/pmr171-re`. Commit nothing from `vendor/` or `swd/`, no stock disassembly or byte dumps, no listings in the repository, no values from this unit (the stock's ids, defaults, ranges and band edges are fine).

## Checks

- `make -s -C firmware check test 2>&1 | tail -3` passes (nothing in it should change).
- Run anything that can loop under `timeout`; keep any listing outside every repository and delete it at the end. Before handing back, list the processes in your worktree and stop yours by pid.
- Small commits, plain one-line messages, no trailers; push each (`git push -u origin setup-trace-4` the first time).
- Running record: write `docs/reports/setup-trace-4.md` at your first commit and keep it current. Commit it with each docs commit, never in a call of its own.

## Done when

Each item is answered with a confidence or named as not found. Report at `docs/reports/setup-trace-4.md` (at most 30 lines): per item what the stock does; the band table (index, edges); each trim id's band; which SWR the trip sees; what changes in `tx-cal-import`'s items 2 and 4; Next. Hand back at most 10 lines.

## After

The coordinator merges `setup-trace-4`; `tx-cal-import` reads its report.
