# expander-audit: which chip each stock expander access reaches, and every bit's receive level

Agent: pmr171-dev, Opus high (the TX path's lines). Call budget 32, hard: about 6 for reading, 20 for the four items, the last 6 for the docs, the report, the commit and the process check. Items are in priority order: if calls run short, the last ones go undone. Written 1 Dec 2026 01:30 UTC by the coordinator. Trace lane, docs only.

## Why

The black screen came from our expander table: row n sat at 7-bit 0x20 + n, but the stock's eight objects at `0x24000b20` (4 bytes each, first half-word the 8-bit bus address, second the cached output) hold 0x26, 0x25, 0x22, 0x23, 0x24, 0x20, 0x21, 0x27 in memory order (`docs/reports/panel-diag-run.md`). Rows are now the objects in memory order. But some earlier traces wrote an address by formula from the object number, or a number from an address: `rx-switch.md` reads the board variant from "expander 6 (0x4C)", and 0x4C is object 0. Our image D lit the screen but is silent, never sets the band path on tuning, and holds many bits at the stock's start-up outputs instead of its receive levels. Before the band path is wired to tuning and before any TX image, every reference has to name the right chip and every bit its right level.

## Read only

- `docs/reports/panel-diag-run.md` (whole, short: the receive copy compared with ours), `docs/reports/rx-switch.md`, `docs/reports/rf-switch.md`, `docs/reports/radio-trace.md`, `docs/reports/power-trace.md` (by section), `docs/hardware-reference.md` (search `expander`).
- `firmware/expander/expander.c` (the table), `firmware/rfpath/` (by function), the fork's `uhsdr/mchf-eclipse/drivers/pmr171/pmr171_rfpath_glue.c` (`Pmr171RfPath_Variant`), `pmr171_expander_glue.c`.
- `tools/stock-ana.sh` and `tools/stockana/graph.py` headers (`STOCK_ANA_DIR` is set for you). Case and row numbers from `stock-ana.sh cases`, never from `jt`.
- The stock's receive copies: `~/Work/pmr171-re/swd/runs/*-tune-*.txt`, the line starting `0x24000b20:` (seven reads, every band).

## What to do

Worktree `~/Work/pmr171-wt/expander-audit`, branch `expander-audit` here (the coordinator makes it and sets the commit identity). Docs only, no builds.

1. **Each stock expander access:** every function that writes or reads an expander, and whether it reaches the chip through an object (which index) or a bus address constant (which). The board variant read named in `rx-switch.md` first: which chip, which port, which bits.
2. **Our references:** every "expander n" or bus address in `docs/` and `firmware/` (and the fork's PMR-171 glue, read only) checked against item 1. A table in the report: place, what it says, right or wrong, the fix. Fix the docs here; for code, the fix goes in the report as the change to make (the coordinator or a later job makes it).
3. **Receive levels:** for each bit `panel-diag-run.md` lists as held the same on every band by the stock but not by us, which stock function sets it, when (start-up, receive entry, mode change, TX entry or exit, the FM radio), and its role where the code or the docs show it, with confidence. Also the stock's start-up order: any bit written high then low (a pulse, a latch) that our table must not hold at its receive level from the first write.
4. **TX-side bits:** row 1 bits 2, 3, 7; row 5 bits 9, 10, 13, 14; row 6 bits 12-14; row 4 bits 8, 15; row 2 bits 1-4. Their levels in receive, at key-up and after unkey in the stock, and the order the stock moves them in. Our `tx_side` masks say "set on key"; say where that's wrong.
5. **Report** `docs/reports/expander-audit.md`, at most 60 lines: each item with confidences, the proposed start-up table (address, output, configuration, `tx_side` per row) with the reason for each change, Next. One line in `docs/findings.md`.

## Leave alone

No device, no `openocd`, no fork commits, no `firmware/` code, no builds, `~/Work/pmr171-re`. Commit nothing from `vendor/` or `swd/`, no stock disassembly or byte dumps, no listings in the repository, no values from this unit beyond the expander levels already in `panel-diag-run.md`.

## Checks

- `make -s -C firmware check test` passes (nothing in it should change).
- Run anything that can loop under `timeout`. Before handing back, list the processes in your worktree and stop yours by pid.

## Done when

Branch `expander-audit` is pushed with the report. Hand back at most 8 lines.
