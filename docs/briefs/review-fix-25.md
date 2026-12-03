# review-fix-25: review-25's findings (the LMS Gain row, the TX EQ's headroom, the satellite glue, the compressor, the app's EQ controls)

Agent: pmr171-dev, Opus high (TX audio and the menu). Call budget 40, hard: about 4 for reading, 4 for item 1, 5 for item 2, 7 for item 3, 4 for item 4, 6 for item 5, 6 for item 6, the last 4 for the report. Items in this order; stop an item that grows past its share plus 3 and put it in Next. Written 3 Dec 2026 08:07 UTC by the coordinator. Past about 150k tokens of context with work left: commit, push, write what's left at the end of the report and stop.

## Start

Worktree `/home/user/Work/pmr171-wt/review-fix-25`, branch `review-fix-25` in main (from `review-25`, 53bed6d) and the fork (`uhsdr/`, from the coordinator's local `pmr171`, a9506df4). Read `docs/reports/review-25.md` (26 lines): each finding names its file, line and fix. Search, don't read whole files.

## What to do

1. **Finding 1:** `case MENU_PMR171_LMS_GAIN:` back beside `case MENU_PMR171_NB_TC:`, so the row edits LMS gain and the EQ cases stand alone. A `test_menuwalk` case that steps "DSP LMS Gain" and checks no EQ band moved.
2. **Finding 2:** while any TX EQ band is above 0 dB and both compressors are off, the ALC runs as a limiter (the fix the report names, or a smaller one; say which). With every band at 0 dB nothing differs. A host test if `pmr171_afx` has one, else say how the device listen checks it.
3. **Findings 3 and 4:** a satellite started while keyed defers split and the first retune to receive (Hop's `pend_rx` pattern); tracking stops when `ts.band` changes. A `test_sat` or glue case where the sat glue has a host test, else say why not.
4. **Findings 6 and 8:** the compressor level copy with IRQs off; the sat glue's sources into the CAT list and the afx calls under both `PMR171_BOARD` and the CAT define, so a BOARD image without CAT would link.
5. **Finding 7:** an EQ and compressor group in `web/settings.js` (RX EQ and TX EQ bands, TX Compressor), by menu label as its other controls are, its Compressor on "TX Compressor" rather than UHSDR's "TX Audio Compress"; a `web/test/` case for the sends.
6. **Finding 5:** a soft knee in `firmware/audiofx/afx_comp.c` in place of the hard clip, `test_afxcomp` updated with a case that an onset stays under the ceiling without a flat top. If a soft knee costs more than the interrupt can take, leave the peaks to UHSDR's ALC instead and say so.

## Leave alone

The TX range check, the SWR trip and every protection (none of these fixes loosens one), the store's format, sectors 0, 14 and 15, the serial EEPROM, `tools/swd/`. No device, no `openocd`, no USB serial port, no key-up. Another job, sstv-glue, works in the decoder glue, the oproto glue, the TX audio source and the app's pictures: add beside theirs. Don't touch `STATUS.md` or `docs/status-archive.md`. Scratch files under `$CLAUDE_JOB_DIR/tmp/rf-*`.

## Checks

By-name host tests any time (`test_menuwalk`, `test_sat`, `test_afxcomp`, `test_audiofx`, `test_oproto`, any you touch; `make -s -C firmware check test` is allowed, host only) and `node --test web/test/`. The coordinator's merge checks hold the build lock: don't run `tools/build-uhsdr.sh`, `merge-check.sh` or panelsim. A syntax check of the changed fork files is allowed without the lock: each file's compile command from the image's `make -B -n` (as `tools/check-boolorder.py` gets them; its `main` shows how) with `-fsyntax-only`, with the full, the RX-only and the generic image's flags, all files in one script call, never a full make. A syntax check can't see a link error: a shared UHSDR file that calls a PMR-171 symbol keeps the call inside `#ifdef PMR171_BOARD` with UHSDR's code in the `#else`, and a new fork symbol the panel shows needs a stub in `tools/panelsim/main/stubs.c` (`docs/working.md`). Hand back the build commands as not run. Commit and push after each item, the fork first (`git push -q -u origin review-fix-25` the first time in each). One commit per change: never a test file in the report's commit.

## Report

Add a "Fixed" section to `docs/reports/review-25.md`, keeping the file at most 40 lines: each finding with its commit and tests (by name, with counts), or why not. Next: the ARM builds and panelsim, not run; the owner's listen and TX test of the EQ and compressor. Branches pushed (the fork first). Hand back at most 4 lines.
