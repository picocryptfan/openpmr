# wefax-glue: weather fax on the radio, over the protocol and in the app

Agent: pmr171-dev, Opus high (the decoder glue, the screen, the protocol and the app). Call budget 44, hard: about 5 for reading, 15 for item 1, 10 for item 2, 10 for item 3, the last 4 for the report. Items in this order; stop an item that grows past its share plus 3 and put it in Next. Written 3 Dec 2026 08:40 UTC by the coordinator. Past about 150k tokens of context with work left: commit, push, write what's left at the end of the report and stop.

## Start

Worktree `/home/user/Work/pmr171-wt/wefax-glue`, branch `wefax-glue` in main (from master, 44256f6) and the fork (`uhsdr/`, from `pmr171`, 8a2cbc46). Read `docs/reports/wefax.md` (30 lines: the core's API and its plan) and `docs/reports/sstv.md` from "# SSTV glue" to the end: SSTV's glue, arena slot, messages and app page are the pattern; follow them. Search, don't read whole files: `ARENA_SSTV` and `decrx_open_sstv` across the fork and `firmware/`; SSTV_ROW in `firmware/oproto/oproto.h` and `docs/protocol.md`; `web/sstv-ui.js` and `web/sstv.js` (how the page builds a picture and saves a PNG).

## What to do

1. **Receive on the radio:** WeFax as decoder 7 "WEFAX" in the DECODER menu beside SSTV, with lines a minute (60, 90, 120, 240; default 120) and IOC (576, 288) as menu items; its RAM from the mode arena as `ARENA_WEFAX`, refusing and refused by the other arena modes as SSTV is; each line box-averaged to the screen's width and drawn as lines arrive, as the report's plan says; the state (waiting, phasing, receiving, stopped) on the screen.
2. **Lines over the protocol:** cap bit 27, a WEFAX_LINE message (radio) for each line at the core's width (in parts as SSTV_ROW does, or 4-bit packed; say which and its rate against Bluetooth's 8 KB/s), and WEFAX_STATE (state, lpm, IOC, offset, line count); `test_oproto` cases; `docs/protocol.md` rows, with WeFax added to the version line's 1.4 entry (another job, proto-14, raises the minor to 4 for SAT and SSTV in the same line: add beside it).
3. **The app's fax page:** `web/wefax.js` and `web/wefax-ui.js` and their section in `index.html`, laid out like the SSTV page: the chart building as lines arrive, save as PNG with the station and time, lpm and IOC set by menu label, and a schedule list (station, frequency, time in UTC, lpm, IOC) the operator enters and keeps in the browser, with a tune button that sets the radio's frequency at the listed time if the page is open. With cap bit 27 absent, the section says the radio doesn't send it. The demo mode answers with a made-up chart. `web/test/` cases for the decode and the schedule.

## Leave alone

The TX path (WeFax is receive only), the store's existing rows, sectors 0, 14 and 15, the serial EEPROM, `tools/swd/`, `firmware/wefax/` and `firmware/sstv/` but reading (a shared discriminator piece goes in Next). No device, no `openocd`, no USB serial port. Another job, proto-14, works in the protocol's version and `pmr171/pmr171/oproto.py`: add beside theirs, and leave the Python codec's WeFax entries to Next. Don't touch `STATUS.md` or `docs/status-archive.md`. Scratch files under `$CLAUDE_JOB_DIR/tmp/wg-*`.

## Checks

By-name host tests any time (`test_wefax`, `test_decrx`, `test_oproto`, `test_menuwalk`, any you touch; `make -s -C firmware check` once at the end) and `node --test web/test/`. The coordinator's merge checks hold the build lock: don't run `tools/build-uhsdr.sh`, `merge-check.sh` or panelsim. A syntax check of the changed fork files is allowed without the lock: each file's compile command from the image's `make -B -n` (as `tools/check-boolorder.py` gets them; its `main` shows how) with `-fsyntax-only`, with the full, the RX-only and the generic image's flags, all files in one script call, never a full make. A syntax check can't see a link error: a shared UHSDR file that calls a PMR-171 symbol keeps the call inside `#ifdef PMR171_BOARD` with UHSDR's code in the `#else`, a new source file goes in the Makefile's list for every image that calls it, and a new fork symbol the panel shows needs a stub in `tools/panelsim/main/stubs.c` (`docs/working.md`). Hand back the build commands as not run. Commit and push after each item, the fork first (`git push -q -u origin wefax-glue` the first time in each). One commit per change: never a test file in the report's commit.

## Report

Add a "# WeFax glue (wefax-glue, 3 Dec 2026)" section to `docs/reports/wefax.md`, keeping that section at most 16 lines: each item with commits and tests (by name, with counts); Next (the ARM builds, panelsim, the owner's receive test on a fax station, the Python codec's entries). Set the coverage row's status. Branches pushed (the fork first). Hand back at most 4 lines.
