# proto-14: protocol 1.4, and the Python codec's SAT and SSTV messages

Agent: pmr171-dev, Sonnet (mechanical edits after a pattern). Call budget 22, hard: about 4 for reading, 5 for item 1, 9 for item 2, the last 4 for the report. Items in this order; stop an item that grows past its share plus 3 and put it in Next. Written 3 Dec 2026 08:25 UTC by the coordinator. Past about 150k tokens of context with work left: commit, push, write what's left at the end of the report and stop.

## Start

Worktree `/home/user/Work/pmr171-wt/proto-14`, branch `proto-14` in main (from `sstv-send`, c8e09ce). The fork is not changed. Search, don't read whole files: `OPROTO_MINOR` in `firmware/oproto/oproto.h`; `VERSION` in `web/oproto.js`; `MAJOR, MINOR` and how a message is laid out and tested in `pmr171/pmr171/oproto.py` and `pmr171/tests/` (copy the pattern of the nearest message, such as NOISE_STATE or HOP_STATE); `docs/protocol.md`: its title, its version line (search "Major 1, minor"), and the rows for 0xAA-0xAE (SAT) and 0xB0-0xB3 (SSTV), whose layouts are the source; `test_one_version`.

## What to do

1. **1.4:** the minor raised to 4 in the four places (`OPROTO_MINOR`, `web/oproto.js` VERSION, `pmr171/pmr171/oproto.py`, the doc's title and its version line, which adds "1.4 added the satellite messages (0xAA-0xAE, cap bit 25) and SSTV (0xB0-0xB3, cap bit 26)" in the line's own style).
2. **The Python codec:** encode and decode for SAT_LIST, SAT_SET, SAT_CTL, SAT_PASS and SAT_STATE (whatever the doc names 0xAA-0xAE) and SSTV_ROW, SSTV_SEND, SSTV_PUT and SSTV_TX, from the doc's layouts, beside the others; the cap bits 25 and 26 named where the others are; a pytest round trip for each message, and one check of each against the C codec's bytes if the tests already do that for other messages.

## Leave alone

The fork, `firmware/` but `oproto.h`'s one line, `web/` but `oproto.js`'s one line, the store's format, `tools/swd/`. No device, no USB serial port. Don't touch `STATUS.md` or `docs/status-archive.md`. Scratch files under `$CLAUDE_JOB_DIR/tmp/p4-*`.

## Checks

`(cd pmr171 && ~/Work/.venv/bin/python -m pytest -q)`, `node --test web/test/`, and `make -s -C firmware build/test_oproto && (cd firmware && ./build/test_oproto)`. Don't run `tools/build-uhsdr.sh`, `merge-check.sh` or panelsim. Commit and push after each item (`git push -q -u origin proto-14` the first time). One commit per change.

## Report

`docs/reports/proto-14.md`, at most 12 lines: the four places, the messages added to the Python codec, tests with counts. Branch pushed. Hand back at most 4 lines.
