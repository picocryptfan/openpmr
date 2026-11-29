# cat-trace: the stock's own CAT handler, traced and set against ours

Agent: pmr171-dev, Opus high. Call budget 55, hard: about 12 for the receive path and the CRC, 20 for the command table, 8 for the bands, 4 for the doc, the last 8 for the checks and the report. Written 29 Nov 2026 17:10 UTC by the coordinator. Owner's decisions: `STATUS.md` § Decisions in force. Roadmap item for CAT (`docs/roadmap.md`, search "CAT"). This is item 1 of `docs/briefs/cat-stock.md`, split off by size; its fixes follow as a later job built from your report.

## Why

The goal says the stock PC software works unchanged over USB-C. `firmware/cat` speaks the stock's framed protocol (A5 A5 A5 A5, length, command, data, CRC), but it was rebuilt from the app side, not from the radio's own handler, and cat-glue left gaps (`docs/reports/cat-glue.md` § Stubbed). This job reads the radio's handler and says, command by command, where ours matches and where it doesn't. It changes no code.

## Read only

- `docs/reports/cat-glue.md` § Hook mapping, § Stubbed, § Next.
- `firmware/cat/` (`cat_proto.h` whole; `cat_dispatch.c`, `cat_status.c` by function); `pmr171/` (the host side of the same protocol), open by function.
- `docs/stock-firmware.md`: search "CAT", "USB-C", "band"; read those ranges only.
- Stock image: `~/Work/pmr171-re/swd/dump-*/flash_2M.bin` from offset `0x20000`, linked at `0x08020000` (not `vendor/.../FW-NEW.bin`, which differs). Trace it with `tools/stock-ana.sh` (STOCK_ANA_DIR=~/Work/pmr171-ana; its header says how).

## What to change

Worktree `~/Work/pmr171-wt/cat-trace`, branch `cat-trace` here; the fork is not changed and nothing is built (the coordinator makes the worktree and sets the commit identity).

1. From the stock image, with evidence and confidence per fact ("unknown" is an answer):
   - the receive path: which port and buffer, where frames are parsed, the CRC (polynomial, initial value, byte order, what it covers) and what a bad frame or a bad length does;
   - for each command 0x00-0x67 the stock handles: its data layout and its reply, against `firmware/cat` (match, mismatch, missing in ours, missing in the stock), as one table in the report;
   - the band numbers and their edges, and the 0x2E parameter block, 0x2D meter, 0x39 spectrum, 0x27 device type and 0x67 model id replies, if the budget reaches them; what's left goes in Next.
2. `docs/stock-firmware.md`: the CAT command table in our own words, no stock bytes.

## Leave alone

No device, no `openocd`, no flashing, no builds. `firmware/`, `pmr171/`, the fork, `docs/hardware-reference.md` (another job is editing it). Channels and USB (later jobs). No channel, calibration or user-store values from this unit in any file, commit or message. Commit nothing from `vendor/` or `swd/`, no stock disassembly or byte dumps.

## Checks

- `make -C firmware check test` and `~/Work/.venv/bin/python -m pytest -q` in `pmr171/`, both unchanged.
- Small commits, plain one-line messages, no trailers; push each (`git push -u origin cat-trace` the first time).
- Context: past about 150k tokens with work left, commit, push, list what's left in the report and stop.
- Running record: write `docs/reports/cat-trace.md` at your first commit and keep it current (findings with evidence and confidence, the command table, a Next line with the exact next step). Commit it docs-only and push it in the same command as each commit, inside a command you run anyway, never a call of its own. A usage limit can stop you without warning, and the next job carries on from your last push.

## Done when

The checks pass on the final commit. Report at `docs/reports/cat-trace.md` (at most 70 lines): commits, the receive path and CRC with confidence, the command table with each verdict, the bands, the fixes `firmware/cat` needs as a list the next job can take whole, Next.

## After

The coordinator merges `cat-trace`, writes the fix job from its list, then the next item in `STATUS.md` § Pick up here.
