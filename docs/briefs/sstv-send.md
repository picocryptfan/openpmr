# sstv-send: SSTV send on the radio, the app's picture page, protocol 1.4

Agent: pmr171-dev, Opus high (a TX audio source, the protocol and the app). Call budget 44, hard: about 5 for reading, 16 for item 1, 10 for item 2, 9 for item 3, the last 4 for the report. Items in this order; stop an item that grows past its share plus 3 and put it in Next. Written 3 Dec 2026 08:15 UTC by the coordinator. Past about 150k tokens of context with work left: commit, push, write what's left at the end of the report and stop.

## Start

Worktree `/home/user/Work/pmr171-wt/sstv-send`, branch `sstv-send` in main (from `sstv-glue`, 7312244) and the fork (`uhsdr/`, from `sstv-glue`, 2d897f6e). Read `docs/reports/sstv.md` from "# SSTV glue" to the end (about 17 lines): its Next is this job. Search, don't read whole files: `Pmr171Ft8_TxAudio` and its hook in the fork's `audio/tx_processor.c`, how JS8's send arms and refuses (`pmr171_js8_glue.c`), `Pmr171Crypt_ClearRefuse`, SSTV_SEND, SSTV_PUT and SSTV_TX in `firmware/oproto/oproto.h` and `docs/protocol.md`, how `web/js8-ui.js` or `web/ft8-ui.js` hooks the session's messages and draws its section, and how `pmr171/pmr171/oproto.py` lays out a message and its test.

## What to do

1. **Send on the radio:** the radio side of SSTV_SEND and SSTV_PUT as the report's Next says: an 8-row ring and `sstv_tx` in the mode arena, a late row sent twice and counted in SSTV_TX; the encoder as the TX audio source through the FT8 and JS8 hook only while the operator holds TX in USB with the digital source, never keying itself, ending the picture's audio at its last row; refused with Crypt on ("Crypt: no SSTV" through `Pmr171Crypt_ClearRefuse`, fitting the strip as the other reasons do), refused in the RX-only image, and every TX protection and the TX range check as for FT8. `test_oproto` cases for the messages; a host test of the ring if the glue has one, else say how the device run checks it.
2. **The app's picture page:** `web/sstv-ui.js` and its section in `index.html`, laid out like the app's other sections: the picture building as SSTV_ROW arrives, save as PNG, pick a picture from the phone or laptop, scaled to the mode and sent by SSTV_PUT in step with SSTV_TX's want, with arm and stop. With cap bit 26 absent, the section says the radio doesn't send it. The demo mode answers with a made-up picture. A `web/test/` case for the page's send pacing.
3. **Protocol 1.4:** the minor raised to 4 in the four places (`OPROTO_MINOR`, `web/oproto.js` VERSION, `pmr171/pmr171/oproto.py` MAJOR, MINOR, the doc's title and its version line, which names SAT, cap bit 25, and SSTV, cap bit 26); the Python codec's entries for the SAT messages (0xAA-0xAE) and the SSTV messages (0xB0-0xB3), with pytest round trips; `test_one_version` passes.

## Leave alone

The TX range check, the SWR trip and every protection (none loosened), the store's format, sectors 0, 14 and 15, the serial EEPROM, `tools/swd/`. No device, no `openocd`, no USB serial port, no key-up. Another job, wefax-core, works in `firmware/wefax/` and may reuse `firmware/sstv/`: don't move or rename what's there. Don't touch `STATUS.md` or `docs/status-archive.md`. Scratch files under `$CLAUDE_JOB_DIR/tmp/sd-*`.

## Checks

By-name host tests any time (`test_oproto`, `test_sstv`, `test_decrx`, `test_menuwalk`, any you touch; `make -s -C firmware check` once at the end) and `node --test web/test/` and `(cd pmr171 && ~/Work/.venv/bin/python -m pytest -q)`. The coordinator's merge checks hold the build lock: don't run `tools/build-uhsdr.sh`, `merge-check.sh` or panelsim. A syntax check of the changed fork files is allowed without the lock: each file's compile command from the image's `make -B -n` (as `tools/check-boolorder.py` gets them; its `main` shows how) with `-fsyntax-only`, with the full, the RX-only and the generic image's flags, all files in one script call, never a full make. A syntax check can't see a link error: a shared UHSDR file that calls a PMR-171 symbol keeps the call inside `#ifdef PMR171_BOARD` with UHSDR's code in the `#else`, and a new fork symbol the panel shows needs a stub in `tools/panelsim/main/stubs.c` (`docs/working.md`). Hand back the build commands as not run. Commit and push after each item, the fork first (`git push -q -u origin sstv-send` the first time in each). One commit per change: never a test file in the report's commit.

## Report

Add a "# SSTV send (sstv-send, 3 Dec 2026)" section to `docs/reports/sstv.md`, keeping that section at most 16 lines: each item with commits and tests (by name, with counts); Next (the ARM builds, panelsim, the owner's receive test and a TX test with the owner there, not run). Set the coverage row's status. Branches pushed (the fork first). Hand back at most 4 lines.
