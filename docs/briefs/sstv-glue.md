# sstv-glue: SSTV on the radio's screen, pictures to and from the web app

Agent: pmr171-dev, Opus high (the decoder glue, the screen, the protocol and the TX audio source). Call budget 45, hard: about 6 for reading, 15 for item 1, 12 for item 2, 8 for item 3, the last 4 for the report. Items in this order; stop an item that grows past its share plus 3 and put it in Next. Written 3 Dec 2026 08:03 UTC by the coordinator. Past about 150k tokens of context with work left: commit, push, write what's left at the end of the report and stop.

## Start

Worktree `/home/user/Work/pmr171-wt/sstv-glue`, branch `sstv-glue` in main (master f54e7ad with `sstv-core` merged, ed13d3e) and the fork (`uhsdr/`, pmr171 a9506df4). The owner's goal: every ham need met by the radio and a phone or laptop, with no other software. Read `docs/reports/sstv.md` (its plan is this job). The coordinator's call on storage: no picture region in the SPI flash yet (its size and the stock's use of it are unknown until a device read); the web app keeps the pictures, the radio holds a line ring only. Search, don't read whole files: how `firmware/decrx/` adds a mode and its union, and `firmware/arena/` (whether the 13.6 KB goes in the union or an arena slot); how the fork shows a decoder's output on the screen (the NAVTEX or Hell glue's text view, the spidma calls the panel uses to draw a rectangle); how Hell's send feeds the TX audio and passes the TX policy (`firmware/hell/`, its fork glue, `txpolicy`); in `firmware/oproto/oproto.h` the free type ids after 0xAE and cap bits after 25, and how a stream (the spectrum's or GPS's stream id) is sent; how `web/` adds a section and stores records (the logbook's IndexedDB in `web/log.js`).

## What to do

1. **Receive to the screen:** SSTV as a decoder mode beside the others (a menu or decoder-list choice, "SSTV", auto mode by VIS): rows drawn to the screen as they arrive, scaled to fit (say how: drop or blend lines), with the mode's name and a progress line; the receive RAM taken only while SSTV is on.
2. **Pictures over the protocol:** received rows streamed to the app as they arrive (a stream id or a message per row; say which, with its rate against the link's), a cap bit; the app's SSTV section shows the picture building, saves each one (IndexedDB, as the logbook does) and lets the user download it as PNG. To send: the app turns a picture the user picks into the mode's size in RGB565 and streams rows to the radio ahead of the TX audio, with a small ring on the radio; a row late is a repeated row, said in the report. `docs/protocol.md` rows, `test_oproto` cases, `web/test/` cases.
3. **Send on the radio:** the SSTV encoder as a TX audio source the way Hell's send is, through the TX policy and every protection; the key-up is the operator's, never the code's on its own, and with Crypt on it is refused as the other clear senders are. No key-up in this job: say what the owner's first SSTV send test should check.

PMR-171 code inside `#ifdef PMR171_BOARD`; a shared UHSDR file keeps UHSDR's code in the `#else` (`docs/working.md`, Builds and tests): the generic image must still link. A new fork symbol the panel shows needs a stub in `tools/panelsim/main/stubs.c`.

## Leave alone

The store's format, the SPI flash, sectors 0, 14 and 15, the serial EEPROM, `tools/swd/`, the TX path beyond adding a TX audio source as Hell does. No device, no `openocd`, no USB serial port, no key-up. A review job reads the fork; no other job changes it now. Don't touch `STATUS.md` or `docs/status-archive.md`. Scratch files under `$CLAUDE_JOB_DIR/tmp/sg-*`.

## Checks

By-name host tests any time (`test_sstv`, `test_oproto`, `test_menuwalk`, `test_decrx` if there is one, any you touch) and `node --test web/test/`; skip `make test` (test_flash_store is slow). The coordinator's merge checks hold the build lock: don't run `tools/build-uhsdr.sh`, `merge-check.sh` or panelsim. A syntax check of the changed fork files is allowed without the lock: each file's compile command from the image's `make -B -n` (as `tools/check-boolorder.py` gets them; its `main` shows how) with `-fsyntax-only`, with the full, the RX-only and the generic image's flags, all files in one script call, never a full make. Hand back the build commands as not run. Commit and push after each item, the fork first (`git push -q -u origin sstv-glue` the first time in each). One commit per change: never a test file in the report's commit.

## Report

Add to `docs/reports/sstv.md` in place, keeping it at most 45 lines: the glue, the messages and the cap bit, the web section, the send path and its refusals, commits and tests (by name, with counts), what the owner's first receive and send tests check, and Next (the ARM builds, panelsim and the device runs, not run; a picture area in the SPI flash after its id is read). Branches pushed (the fork first). Hand back at most 4 lines.
