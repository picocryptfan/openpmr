# setup-trace-2: the stock's per-band TX calibration ids, what each one drives, and the PTT press after the timer

Agent: pmr171-dev, Opus high. Call budget 16, hard: about 8 for item 1, 3 each for items 2 and 3, the last 2 for the doc, the report, the commit and the process check. Items are in priority order: if calls run short, the last ones go undone. Written 29 Nov 2026 20:37 UTC by the coordinator. Owner's decisions: `STATUS.md` § Decisions in force. `docs/reports/setup-trace.md` § Next, `docs/reports/protect-trace-4.md` § Next.

## Why

Our firmware will need this unit's own TX calibration before it drives the PA: the per-band levels the stock saves and the trims that scale its forward power and SWR readings. protect-trace-3 found the SWR and forward trims' readers (the forward default reads power at 0.4 x until calibrated); setup-trace left the other per-band rows next to them unknown, and treated them as TX-side until traced. The EEPROM import can carry only what is named.

## Read only

- `docs/reports/setup-trace.md` (whole, 49 lines), `docs/reports/protect-trace-3.md` § 2 and `docs/reports/protect-trace-4.md` (both short), `docs/reports/eeprom-import.md` (how ids are named and the band index).
- `tools/stock-ana.sh` and `tools/stockana/graph.py` headers (`STOCK_ANA_DIR` is set for you). Case and row numbers from `stock-ana.sh cases`, never from `jt`.

## What to do

Worktree `~/Work/pmr171-wt/setup-trace-2`, branch `setup-trace-2` here (the coordinator makes it and sets the commit identity). Docs only, no builds.

1. The per-band rows of the store struct at `0x24017014`: ids 510-520 and 524-526 (`+0x286`), 547-562 (a per-band level up to 250) and `+0x2a8`. For each: its reader, what it feeds (the PA bias DAC and which channel, the drive level, a meter scale, the BK4819, the PLL), and the band index it uses. Confirm the band for each id of protect-trace-4's list from the reader, or say it stays assumed.
2. The PTT press: which of the 9 callers of `0x080460e0` is it, and so whether a held PTT needs a release and a new press to key again after the timer.
3. The byte at `0x24017014` that stops the TX timer counting when non-zero: what sets it (a setting id, a mode, the VSWR scan).
4. `docs/stock-firmware.md` and `docs/reports/setup-trace.md`'s table rows: the facts in our own words with confidences (edit setup-trace's rows in place, no new table).

## Leave alone

No device, no `openocd`, no fork, no `firmware/` code, no builds. `~/Work/pmr171-re`. Commit nothing from `vendor/` or `swd/`, no stock disassembly or byte dumps, no listings in the repository, no values from this unit (the stock's ids, defaults and ranges are fine).

## Checks

- `make -s -C firmware check test 2>&1 | tail -3` passes (nothing in it should change).
- Run anything that can loop under `timeout`; keep any listing outside every repository and delete it at the end. Before handing back, list the processes in your worktree and stop yours by pid.
- Small commits, plain one-line messages, no trailers; push each (`git push -u origin setup-trace-2` the first time).
- Running record: write `docs/reports/setup-trace-2.md` at your first commit and keep it current. Commit it with each docs commit, never in a call of its own.

## Done when

Each item is answered with a confidence or named as not found. Report at `docs/reports/setup-trace-2.md` (at most 30 lines): per id range what it drives and its band index; which ids the import should carry for TX (and to what in UHSDR, if a match is plain: its per-band power levels or the SWR meter's coupling adjust); items 2 and 3; Next. Hand back at most 10 lines.

## After

The coordinator merges `setup-trace-2` and writes the building job that imports the TX calibration ids, before the job that drives TX.
