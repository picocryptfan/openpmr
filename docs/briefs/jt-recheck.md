# jt-recheck: every switch case and menu row number in the stock docs, checked in table order

Agent: pmr171-dev, Opus high. Call budget 30, hard: about 6 to list the numbers to check, 4 for the `cases` runs, 12 for the comparisons and fixes, the last 8 for the report, the commit and the process check. Items are in priority order: if calls run short, the last ones go undone. Written 29 Nov 2026 19:54 UTC by the coordinator. Owner's decisions: `STATUS.md` § Decisions in force.

## Why

settings-trace-5 found that `stock-ana.sh jt` (ana.py's jump-table decoder) sorts a switch's targets by address and drops repeats, so a case number counted off its output is wrong: settings-trace-4 read TX-EN as case 3 when it is SET row 2. It also reads past the table into the code after it: on 190 of the image's 317 switches it lists targets beyond the `cmp` bound. `stock-ana.sh cases ADDR...` (new, `tools/stockana/graph.py`) prints each switch in table order with its bound. Every case, row or index number earlier jobs took from `jt` needs a recheck before a fork job builds on it.

## Read only

- `tools/stock-ana.sh` and `tools/stockana/graph.py` headers (the commands; `STOCK_ANA_DIR` is set for you).
- The reports that cite switch numbers, by search, not whole: `grep -nE "\bjt\b|case [0-9]|cases? 0x|row [0-9]|rows? 0x|index [0-9]|tb[bh]\b"` over `docs/stock-firmware.md`, `docs/findings.md` and `docs/reports/*-trace*.md` (settings-trace to settings-trace-5, setup-trace, start-trace, apps-trace, radio-trace, cat-trace, bw-cat-trace, dmr-trace, uart-trace, usb-trace, spectrum-trace, gps-trace), then the lines around each hit.

## What to do

Worktree `~/Work/pmr171-wt/jt-recheck`, branch `jt-recheck` here (the coordinator makes it and sets the commit identity). Docs only, no builds.

1. List each number that came from a TBB/TBH switch: the switch's address (from the report, or found again with `xref`, `around` or `listing`), what it dispatches (a menu's rows, a CAT command, a mode), and each case or row number cited with the code the report says it reaches.
2. Run `tools/stock-ana.sh cases` on all the addresses in one call. For each cited number, check that its case in table order reaches the code the report describes. A switch whose index is offset first (a `sub` or `add` before the `cmp`) or bounded by a 32-bit `cmp` (`cases` says "no 16-bit cmp found"): work out the mapping from the listing and say so.
3. Fix each wrong number in `docs/stock-firmware.md` and `docs/findings.md`. Leave the old reports as they are except for one line under each one's title: "Corrected 29 Nov 2026 by jt-recheck: ..." with the old and new numbers. Name any pending brief (`docs/briefs/` for serial-glue, rx-config, cw-cat, cat-spectrum, settings-fork, broadcast-fm) that cites a wrong number; the coordinator edits briefs.
4. If `cases` gives a wrong answer on a switch, fix it in `tools/stockana/graph.py`, check it against the listing, and say what was wrong.

## Leave alone

No device, no `openocd`, no fork, no `firmware/` code, no builds. `~/Work/pmr171-re` (its tools are the stock analysis's own: our fix lives in `tools/stockana/`). Commit nothing from `vendor/` or `swd/`, no stock disassembly or byte dumps (addresses, case numbers and what a case does are fine), no listings in the repository, no values from this unit.

## Checks

- `make -s -C firmware check test` passes (nothing in it should change).
- Run anything that can loop under `timeout`. Before handing back, list the processes in your worktree and stop yours by pid.
- Small commits, plain one-line messages, no trailers; push each (`git push -u origin jt-recheck` the first time).
- Context: past about 150k tokens with work left, commit, push, list what's left in the report and stop.
- Running record: write `docs/reports/jt-recheck.md` at your first commit and keep it current (switches checked, numbers fixed, a Next line with the exact next step). Commit it with each docs commit, never in a call of its own.

## Done when

Every listed number is checked or named as unchecked. Report at `docs/reports/jt-recheck.md` (at most 40 lines): a table of the switches (address, what it dispatches, numbers checked, wrong ones old to new), the pending briefs to fix, anything left unchecked, Next. Hand back at most 15 lines.

## After

The coordinator merges `jt-recheck`, fixes the briefs it names, then the next item in `STATUS.md` § Pick up here.
