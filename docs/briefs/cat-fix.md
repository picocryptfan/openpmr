# cat-fix: `firmware/cat` answers as the stock's handler does

Agent: pmr171-dev, Opus high. Call budget 55, hard: about 10 for item 1, 10 for item 2, 6 for item 3, 10 for item 4, 3 for item 5, 4 for item 6, the last 8 for the checks and the report. Written 29 Nov 2026 17:21 UTC by the coordinator. Owner's decisions: `STATUS.md` § Decisions in force. Roadmap item 17 (`docs/roadmap.md`), items 2-3 of `docs/briefs/cat-stock.md`, from `docs/reports/cat-trace.md`.

## Why

cat-trace (`docs/reports/cat-trace.md`) read the radio's own CAT handler. The CRC and framing match ours, but the stock echoes the request for nearly every set command and every command it has no handler for, where ours sends nothing; it remaps five commands by their first data byte; it maps the 0x1D band numbers its own way; and it answers 0x2D, 0x53, 0x54 and 0x66, which ours doesn't. Its § Fixes is the list for this job, taken whole. The stock PC software may wait for those echoes, so this is what "works unchanged" needs.

## Read only

- `docs/reports/cat-trace.md` (all of it, 67 lines), `docs/reports/cat-glue.md` § Hook mapping.
- `firmware/cat/` (`cat_proto.h` whole; `cat_dispatch.c`, `cat_status.c` by function), `firmware/channel/` only if a command needs it, the CAT tests in `firmware/test/`, `firmware/txpolicy/` (the check every TX request goes through).
- `pmr171/`: the host side of the same protocol, open by function, and its tests.
- Stock image, for item 1 only: `~/Work/pmr171-re/swd/dump-*/flash_2M.bin` from offset `0x20000`, linked at `0x08020000`, with `tools/stock-ana.sh` (STOCK_ANA_DIR=~/Work/pmr171-ana). The cat-trace scripts in `~/Work/pmr171-ana-cat-scripts/` rebuild its disassembly.

## What to change

Worktree `~/Work/pmr171-wt/cat-fix`, branch `cat-fix` here; the fork is not changed and nothing is built (the coordinator makes the worktree and sets the commit identity).

1. Trace first, from cat-trace's Next, with evidence and confidence: the 0x0B status field layout (`0x08052fb8`) against `cat_status.c`, and 0x00, 0x06 and 0x07 against `cat_dispatch.c` (lines 66-78 at cat-trace's commit). The 0x2E block, 0x39, 0x44 and 0x55-0x64 only if the budget allows; otherwise they go in Next.
2. Fixes 1 and 2 of cat-trace's list: the echo for every command the table marks echo, no-handler ones included (fresh CRC, its own length); the remaps by data byte. Every command that keys TX calls the existing TX hook only, so it still goes through the TX policy check; no new TX path and no power change.
3. Fix 3: the 0x1D band numbers as a table keyed by the model id (the TBR-119 and Q900 rule in `CLAUDE.md`), ignored in TX as the stock does.
4. Fix 4: the 0x2D, 0x53, 0x54 and 0x66 replies, and 0x67. 0x67 is stored and reported as the stock does, but it never changes the model id our filter tables, TX bound or tune limits are keyed by: those come from the board. Report what the stock switches with it.
5. Fixes 5 and 6: the stock addresses in the `cat_proto.h` and `cat_dispatch.c` comments corrected to this image's; our parser's better handling of split frames and bad lengths kept and said so in the code.
6. Host tests for each changed command: frame in, reply out, built in the test from cat-trace's layouts (no stock bytes); an echo; each remap; the band table's edges per model; a TX key over CAT refused by the TX policy check; a bad CRC still dropped with no reply. `pmr171/` changes only where the trace proves its layout wrong, with its tests passing.

## Leave alone

No device, no `openocd`, no flashing, no builds. The fork (its glue follows in a later job), `firmware/txpolicy/` and every TX-side bit, `docs/hardware-reference.md`. Channel flash backing and USB (other jobs). No channel, calibration or user-store values from this unit in any file, commit, test or message. Commit nothing from `vendor/` or `swd/`, no stock disassembly or byte dumps.

## Checks

- `make -C firmware check test`, the new tests included; `~/Work/.venv/bin/python -m pytest -q` in `pmr171/`.
- Small commits, plain one-line messages, no trailers; push each (`git push -u origin cat-fix` the first time).
- Context: past about 150k tokens with work left, commit, push, list what's left in the report and stop.
- Running record: write `docs/reports/cat-fix.md` at your first commit and keep it current (findings with evidence and confidence, items done with their commits, a Next line with the exact next step). Commit it docs-only and push it in the same command as each commit, inside a command you run anyway, never a call of its own. A usage limit can stop you without warning, and the next job carries on from your last push.

## Done when

All checks pass on the final commit. Report at `docs/reports/cat-fix.md` (at most 50 lines): commits, item 1's findings with confidence, each fix with its tests, what the fork glue needs next (the band mapping and the levels with a UHSDR equivalent), Next.

## After

The coordinator merges `cat-fix`, then the next item in `STATUS.md` § Pick up here.
