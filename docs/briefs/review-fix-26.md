# review-fix-26: review-26's findings (an armed SSTV send, the pass search in TX, TUNE, the sets' age) and codec-sync's C checks

Agent: pmr171-dev, Opus high (TX audio, the main loop, the protocol). Call budget 44, hard: about 4 for reading, 12 for item 1, 9 for item 2, 4 for item 3, 4 for item 4, 7 for item 5, the last 4 for the report. Items in this order; stop an item that grows past its share plus 3 and put it in Next. Written 3 Dec 2026 09:50 UTC by the coordinator. Past about 150k tokens of context with work left: commit, push, write what's left at the end of the report and stop.

## Start

Worktree `/home/user/Work/pmr171-wt/review-fix-26`, branch `review-fix-26` in main (from `codec-sync` with `review-26` merged, 9cc4e76) and the fork (`uhsdr/`, from `pmr171`, 8379b3b8). Read `docs/reports/review-26.md` (findings 1-4, each names its file, line and fix) and `docs/reports/codec-sync.md` (its doc and C mismatches). Search, don't read whole files: how the oproto glue ends a session (HELLO on a claimed port, DTR falling, the Bluetooth link's loss) and what it already stops there (JS8's or FT8's send, if any), `Pmr171Sstv_TxAudio` and the arming in `pmr171_dec_glue.c`, `list_tick` in `pmr171_sat_glue.c`, how the main loop knows TX is keyed.

## What to do

1. **Finding 1, high:** an armed SSTV send ends, with SSTV_TX saying so, when its session ends (HELLO again on that port, DTR falling, the link lost) and when it stays armed with no key-up for a time limit you pick and justify (as short as a slow operator allows). A key-up while armed still sends; nothing here keys TX. A host test of the disarm paths where the glue has one (`test_send_glue` or a new one), else say how the device run checks it.
2. **Finding 2, medium:** the pass search never runs while TX is keyed, and each tick does a bounded slice of the 24 h search (a step count you justify), carrying on next tick; the pass list it ends with is the same as today's. A `test_sat` case that the sliced search gives the one-shot result.
3. **Finding 3, low:** TUNE leaves an armed SSTV send untouched (no render, no `t_keyed`), in `Pmr171Ft8_TxAudio` or wherever is smallest.
4. **Finding 4, low:** the sat page's age comes from each listed set's epoch (line 1, columns 19-32), the oldest shown; a `web/test/` case.
5. **codec-sync's mismatches:** for each one (KEY_SET's net name "printable ASCII", HOP_STATE's rate list, KEY_LIST's slot count), make the C decoder do what `docs/protocol.md` says, unless the doc is the one that's wrong (say which and why); bad vectors in `firmware/oproto/vectors.json` for each, the Python codec matching; C test, pytest and node pass.

## Leave alone

The TX range check, the SWR trip and every protection (none loosened), the store's format, sectors 0, 14 and 15, the serial EEPROM, `tools/swd/`. No device, no `openocd`, no USB serial port, no key-up. Don't touch `STATUS.md` or `docs/status-archive.md`. Scratch files under `$CLAUDE_JOB_DIR/tmp/f26-*`.

## Checks

By-name host tests any time (`test_send_glue`, `test_sat`, `test_oproto`, any you touch; `make -s -C firmware check test` is allowed, host only) and `node --test web/test/` and `(cd pmr171 && ~/Work/.venv/bin/python -m pytest -q)`. The coordinator's merge checks hold the build lock: don't run `tools/build-uhsdr.sh`, `merge-check.sh` or panelsim. A syntax check of the changed fork files is allowed without the lock: each file's compile command from the image's `make -B -n` (as `tools/check-boolorder.py` gets them; its `main` shows how) with `-fsyntax-only`, with the full, the RX-only and the generic image's flags, all files in one script call, never a full make. A syntax check can't see a link error: a shared UHSDR file that calls a PMR-171 symbol keeps the call inside `#ifdef PMR171_BOARD` with UHSDR's code in the `#else`, a new fork symbol the panel shows needs a stub in `tools/panelsim/main/stubs.c`, and a new firmware `.c` file the image links needs its line in the fork's `Makefile` (`docs/working.md`). Hand back the build commands as not run. Commit and push after each item, the fork first (`git push -q -u origin review-fix-26` the first time in each). One commit per change: never a test file in the report's commit.

## Report

Add a "Fixed" section to `docs/reports/review-26.md`, keeping the file at most 40 lines: each finding and mismatch with its commit and tests (by name, with counts), or why not. Next: the ARM builds and panelsim, not run; the device checks. Branches pushed (the fork first). Hand back at most 4 lines.
