# tuner-3: what keys the stock's tune carrier, and TUNER_STATE

Agent: pmr171-dev, Opus high (TX keying and protections). Call budget 30, hard: about 4 for reading, 12 for item 1, 9 for item 2, the last 5 for the report. Items in priority order; stop an item that grows past its share plus 4 and put it in Next. Written 3 Dec 2026 03:36 UTC by the coordinator. Past about 150k tokens of context with work left: commit, push, write what's left at the end of the report and stop.

## Start

Worktree `/home/user/Work/pmr171-wt/tuner-3`, branch `tuner-3` (main only; the fork is read, never changed), from master a733699 (tuner-2, board-check and keys-screen merged; local commits not yet on origin's master, your branch push carries them). Read `docs/reports/tuner.md` (all, about 30 lines: its Next is this job) and `docs/briefs/tuner.md`'s Leave alone. Search, don't read whole files: `tools/stock-ana.sh`'s header, `firmware/oproto/oproto.h` and `oproto.c` around HOP_STATE (0xA4), its test in `firmware/test/`, `web/oproto.js` (search `HOP_STATE`), `docs/protocol.md` (search "HOP_STATE"), `firmware/tuner/tuner.h` (the state and end reasons).

## What to do

1. **What keys the stock's tune carrier** (static, `tools/stock-ana.sh`, a `STOCK_ANA_DIR` of your own, no device): the readers of the tuner state byte not yet read and the tune step's caller, as `docs/reports/tuner.md`'s Next lists them. For each: a key call, a power or mode write, a timer, a write to the scan byte that holds off the SWR trip. Say what keys the carrier, its power, mode and time limit, and whether the SWR trip acts during a tune, each with how sure. `docs/stock-firmware.md`'s tuner bullet gets it in our own words.
2. **TUNER_STATE** in `firmware/oproto/`: id 0xA8, capability bit 23 (both kept for this job), additive, a push like HOP_STATE: state 0/1/2, the band, the last SWR x100, the readings used, the end reason. Its encode and decode test; `web/oproto.js` decodes it, with a `web/test/` case; `docs/protocol.md` in the same words as the other pushes. Who sends it on the radio is the fork glue's job later: say so in Next.

The SWR trip during a tune stays as built (it ends a tune) until the owner answers (`STATUS.md` Waiting on me 23): put item 1's finding beside it in the report.

## Leave alone

As `docs/briefs/tuner.md` says, and `firmware/txpolicy/`, `firmware/txprotect/` and `firmware/tuner/`'s search (read only). No device, no USB serial port. No stock disassembly or byte dumps committed, no values from this unit. Another job, release-checklist, works in `docs/` and `tools/`: don't touch its files. Don't touch `STATUS.md` or `docs/status-archive.md`. Scratch files under `$CLAUDE_JOB_DIR/tmp/t3-*`.

## Checks

The build lock is held by the coordinator's merge check: run no build that takes it, no `make check test`, no panelsim. By-name host tests only (`test_oproto`, `test_tuner`, any you touch) and `node --test web/test/`, each in the foreground with a `timeout` above its length. The coordinator's next merge check runs the rest. Commit and push after each item (`git push -u origin tuner-3` the first time).

## Report

Rewrite `docs/reports/tuner.md` in place, at most 30 lines: keep its trace and core sections, update item 3 with this job's findings and how sure, TUNER_STATE's fields and tests (by name, with counts), commits, Next (the fork glue: relay writes, menu rows, the tune key, the trim gate, sending TUNER_STATE; the store record; the device test with the owner there for each key-up). Branch pushed. Hand back at most 4 lines.
