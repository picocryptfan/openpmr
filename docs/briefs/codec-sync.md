# codec-sync: the Python codec and the shared vectors catch up with protocol 1.4

Agent: pmr171-dev, Sonnet (mechanical codec entries and test vectors). Call budget 30, hard: about 4 for reading, 12 for item 1, 10 for item 2, the last 4 for the report. Items in this order; stop an item that grows past its share plus 3 and put it in Next. Written 3 Dec 2026 09:34 UTC by the coordinator. Past about 150k tokens of context with work left: commit, push, write what's left at the end of the report and stop.

## Start

Worktree `/home/user/Work/pmr171-wt/codec-sync`, branch `codec-sync` in main (from master, 85b109c). The fork is not changed. Read `docs/reports/proto-14.md` items 2, 3 and 5 (11 lines). Search, don't read whole files: the 0xA0-0xA9 and 0xB4-0xB5 rows in `docs/protocol.md`; their encoders and decoders in `firmware/oproto/oproto.c` (the C codec is the reference: match it, and where the doc and the code differ, say so rather than pick); `SPECS_14` and its tests in `pmr171/tests/test_oproto.py`; how `firmware/test/test_oproto.c` and `web/test/oproto.test.js` read `firmware/oproto/vectors.json`.

## What to do

1. **The Python codec:** `pmr171/pmr171/oproto.py` gains every message 0xA0-0xA9 (key slots, HOP_STATE, NOISE_STATE and the rest the doc lists) and WEFAX_LINE (0xB4), WEFAX_STATE (0xB5), `CAP_WEFAX` (bit 27), with the C decoder's value checks and `needs_control` where the C side asks for control. pytest specs and round trips for each, as `SPECS_14` does.
2. **The shared vectors:** the SAT, SSTV and WeFax messages and the 0xA0-0xA9 ones in `firmware/oproto/vectors.json`, good and bad; `web/test/oproto.test.js` skips, by a named list of types, the ones the JS codec keeps as raw bytes (say which), so every other vector still runs through JS; the file's "protocol" field says 1.4; `web/test/crypthop.test.js`'s HELLO_ACK says minor 4. The C test, pytest and node all read the same file and pass.

## Leave alone

The fork (`uhsdr/`), `firmware/oproto/oproto.c` and `.h` (report a mismatch, don't fix the C side), the store's format, `tools/swd/`, the web app's pages. No device, no USB serial port. Don't touch `STATUS.md` or `docs/status-archive.md`. Scratch files under `$CLAUDE_JOB_DIR/tmp/cs-*`.

## Checks

`make -s -C firmware build/test_oproto && (cd firmware && ./build/test_oproto | tail -1)`, `(cd pmr171 && ~/Work/.venv/bin/python -m pytest -q | tail -1)`, `node --test web/test/ 2>&1 | grep -E '^. (tests|pass|fail) '`. The coordinator's merge check holds the build lock until about 10:15 UTC: no `tools/build-uhsdr.sh`, `merge-check.sh` or panelsim. Commit and push after each item (`git push -q -u origin codec-sync` the first time). One commit per change: never a test file in the report's commit.

## Report

`docs/reports/codec-sync.md`, at most 15 lines: the messages added, the vectors added (good and bad counts), the JS skip list, any doc and C mismatch found, tests by name with counts, Next. Branch pushed. Hand back at most 4 lines.
