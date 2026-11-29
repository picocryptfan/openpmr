# setup-trace-3: when the stock's per-band TX level applies, what DAC1 channel 2 drives, and each trim's band

Agent: pmr171-dev, Opus high. Call budget 14, hard: about 5 for item 1, 4 for item 2, 3 for item 3, the last 2 for the doc, the report, the commit and the process check. Items are in priority order: if calls run short, the last ones go undone. Written 29 Nov 2026 20:42 UTC by the coordinator. Owner's decisions: `STATUS.md` § Decisions in force. `docs/reports/setup-trace-2.md` § Next.

## Why

The building job that imports this unit's TX calibration comes before the job that drives TX, and it can carry an id only with its band and its use known. setup-trace-2 found ids 547-562 are a per-band TX level written to DAC1 channel 2 at key-up, but not whether that is drive or bias, nor when it applies; the SWR and forward trims' bands are still assumed from the band index.

## Read only

- `docs/reports/setup-trace-2.md`, `docs/reports/protect-trace-3.md` § 2 and `docs/reports/protect-trace-4.md` (all short), `docs/hardware-reference.md` (search "DAC", "PA4", "PA5", "bias"), `docs/reports/eeprom-import.md` (the band index).
- `tools/stock-ana.sh` and `tools/stockana/graph.py` headers (`STOCK_ANA_DIR` is set for you). Case and row numbers from `stock-ana.sh cases`, never from `jt`.

## What to do

Worktree `~/Work/pmr171-wt/setup-trace-3`, branch `setup-trace-3` here (the coordinator makes it and sets the commit identity). Docs only, no builds.

1. Ids 547-562: when the value applies (`0x0804ee70`, `0x2405d2d0`): each key-up or also while keyed, in which modes, and how it combines with the power setting's steps. What DAC1 channel 2 drives on this board (the pin, and from the hardware reference and the code around it: PA bias, drive level or another), and what channel 1 carries at the same time.
2. The SWR trims (45-55, 496-498) and forward trims (499-509, 527-531): which index each reader uses (`ts+0xab` or the frequency-to-band index), so each id gets a band with a confidence.
3. Ids 563-578 and `0x0804d6d2`: what they feed.
4. `docs/stock-firmware.md` and `docs/reports/setup-trace.md`'s rows: the facts in our own words with confidences, edited in place.

## Leave alone

No device, no `openocd`, no fork, no `firmware/` code, no builds. `~/Work/pmr171-re`. Commit nothing from `vendor/` or `swd/`, no stock disassembly or byte dumps, no listings in the repository, no values from this unit (the stock's ids, defaults and ranges are fine).

## Checks

- `make -s -C firmware check test 2>&1 | tail -3` passes (nothing in it should change).
- Run anything that can loop under `timeout`; keep any listing outside every repository and delete it at the end. Before handing back, list the processes in your worktree and stop yours by pid.
- Small commits, plain one-line messages, no trailers; push each (`git push -u origin setup-trace-3` the first time).
- Running record: write `docs/reports/setup-trace-3.md` at your first commit and keep it current. Commit it with each docs commit, never in a call of its own.

## Done when

Each item is answered with a confidence or named as not found. Report at `docs/reports/setup-trace-3.md` (at most 30 lines): per item what the stock does; the import table the next building job should add (id range, band per id, what it scales or drives, its default and range, and the UHSDR setting it maps to, or stock-only); Next. Hand back at most 10 lines.

## After

The coordinator merges `setup-trace-3` and writes the building job that imports the TX calibration ids, before the job that drives TX.
