# settings-trace-5: OUT-BAND-EN, VOX and the VSWR scan's drive

Agent: pmr171-dev, Opus high. Call budget 38, hard: about 8 for OUT-BAND-EN, 9 for VOX, 7 for the scan's drive and `ts+0x128`, 6 for GPS_TRANS, 1 for the doc, the last 7 for the checks and the report. Items are in priority order: if calls run short, the last ones go undone. Written 29 Nov 2026 19:29 UTC by the coordinator. Owner's decisions: `STATUS.md` § Decisions in force. Roadmap items 21, 23, 26 and 50 (`docs/roadmap.md`), `docs/reports/settings-trace-4.md` § Next, `docs/reports/gps-trace.md` § Next.

## Why

settings-trace-4 found the stock's region gate and TX-EN but not what OUT-BAND-EN changes, and ran out of room for VOX and the scan's drive power. A fork job carrying the stock's TX settings as ours (each off by default, inside the filter and PA bound) needs all three described. This job changes no code.

## Read only

- `docs/reports/settings-trace-4.md` (all of it, 46 lines: its addresses are your starting points), `docs/reports/settings-trace-3.md` § 3 and § 4 (the VSWR scan, the PA steps), `docs/reports/tx-policy.md` (our TX lock and region rule), `docs/reports/gps-trace.md` § 5 (GPS_TRANS, 2 lines).
- Stock image: `~/Work/pmr171-re/swd/dump-*/flash_2M.bin` from offset `0x20000`, linked at `0x08020000`, with `tools/stock-ana.sh` (STOCK_ANA_DIR as the coordinator names it; the folder is yours alone). Its header lists the call-graph queries: `reach`, `path` and `listing` (written under STOCK_ANA_DIR only). Use them; don't write your own.

## What to change

Worktree `~/Work/pmr171-wt/settings-trace-5`, branch `settings-trace-5` here; the fork is not changed and nothing is built (the coordinator makes the worktree and sets the commit identity).

1. OUT-BAND-EN: the row's step code in `0x08043ce0`, the flag it writes, and every reader: does it lift the region gate, widen it, or do nothing; its default and where it is saved.
2. VOX: from the readers of `0x2405d23c` (`+0x70` and the audio path's users): the audio source, the threshold's units and range, the hang time, what keys TX and what drops it, saved where. Name the UHSDR setting each matches.
3. The VSWR scan's drive: the power level it keys at (the writers of `ts+0x128`, which settings-trace-4 found looks like UHSDR's `power_level`), and whether it restores the user's level after.
4. GPS_TRANS: is `S`+0x5E2 this row's flag, or a "GPS in use" flag that hop start sets? Trace the SET screen's write for the row (`0x080919FA`, rows 0x12 and 0x13) and the reader `0x0804D20A`: the default, where it is saved, and what turning it on forwards on which port. gps-trace left a full listing at `$STOCK_ANA_DIR/gps-listing.txt` (22 MB: search it, never read it whole).
5. `docs/stock-firmware.md` § 3: fill the cells these settle, in our own words.

TX side throughout: describe only. Change and recommend nothing beyond naming the UHSDR setting each matches.

## Leave alone

No device, no `openocd`, no flashing, no builds. `firmware/`, `pmr171/`, the fork, `docs/hardware-reference.md`, `docs/install.md`. Commit nothing from `vendor/` or `swd/`, no stock disassembly or byte dumps, no copied tables, no values from this unit (no saved settings from the flash backup; defaults from the code are fine).

## Checks

- `make -C firmware check test` unchanged.
- Run anything that can loop under `timeout`. Before handing back, list the processes in your worktree and stop yours by pid.
- Small commits, plain one-line messages, no trailers; push each (`git push -u origin settings-trace-5` the first time).
- Context: past about 150k tokens with work left, commit, push, list what's left in the report and stop.
- Running record: write `docs/reports/settings-trace-5.md` at your first commit and keep it current (findings with evidence and confidence, a Next line with the exact next step). Commit it docs-only and push it in the same command as each commit, inside a command you run anyway, never a call of its own. A usage limit can stop you without warning, and the next job carries on from your last push.

## Done when

The checks pass on the final commit. Report at `docs/reports/settings-trace-5.md` (at most 40 lines): commits, each item with confidence, the fork's change list for these items, what a device run would confirm, Next.

## After

The coordinator merges `settings-trace-5`, adds its change list to the fork job it names, then the next item in `STATUS.md` § Pick up here.
