# afx-3: the compressor's soft knee, the receive passband edges, the settings map

Agent: pmr171-dev, Opus high (the receive and TX audio paths in the audio interrupt). Call budget 42, hard: about 5 for reading, 6 for item 1, 20 for item 2, 4 for item 3, the last 4 for the report. Items in this order; stop an item that grows past its share plus 3 and put it in Next. Written 3 Dec 2026 08:25 UTC by the coordinator. Past about 150k tokens of context with work left: commit, push, write what's left at the end of the report and stop.

## Start

Worktree `/home/user/Work/pmr171-wt/afx-3`, branch `afx-3` in main (from `review-fix-25`, 1ecd9c6) and the fork (`uhsdr/`, from `review-fix-25`, 1eb25ea1). Read `docs/reports/review-25.md` item 6 of its Fixed section (search "Finding 5": the soft knee's formula and test) and `docs/reports/audio-eq.md` section 3 and its Next line "Passband edges" (the design: rows 656-659, labels, the filter cycle's "custom" entry, `arm_fir_f32` in place of the pre-filter). Search, don't read whole files: `afx_comp_process` in `firmware/audiofx/afx_comp.c`; `afx_bp_design` in `afx_bp.c`; `IIR_PreFilter` and `IIR_AntiAlias` in the fork's `audio/audio_driver.c`; how the filter cycle picks a path (`AudioFilter_` and `FilterPathInfo`); `EEPROM_FIRST_UNUSED` and rows 649-655 in `ui/ui_configuration.c`; how audio-eq-2 added its rows and menu items; `docs/settings-map.md` and the "EQ and compressor" page in `web/settings.js`.

## What to do

1. **Finding 5, the soft knee:** in `afx_comp_process` as the report's formula says, `audiofx.h`'s note updated, and the `test_afxcomp` onset case: peak under the ceiling, no sample within 0.1 percent of it; the other cases still pass.
2. **The receive passband edges:** rows 656-659 with the labels and bounds the design gives (`EEPROM_FIRST_UNUSED` to 660, a store from before them reads the defaults), menu items, "custom" in the filter cycle for SSB and CW, the taps designed in the main loop into an idle set and flipped as the EQ does, the FIR in place of the pre-filter only while "custom" is chosen: with any other path chosen, the receive path does exactly what it does now. State the interrupt's cost at the widest and narrowest edges against the block time. Widths under 200 Hz: refuse or clamp, and say which. `test_menuwalk` cases for the rows; the app reaches them by label (add them to the "EQ and compressor" page or a page of their own in `web/settings.js`, with a `web/test/` case).
3. **The settings map:** `docs/settings-map.md` lists rows 649-659 and the app's page for each.

## Leave alone

The TX range check, the SWR trip and every protection, the store's existing rows, sectors 0, 14 and 15, the serial EEPROM, `tools/swd/`. No device, no `openocd`, no USB serial port, no key-up. Other jobs: wefax-core works in `firmware/wefax/`, proto-14 in the protocol's version and the Python codec: add beside theirs. Don't touch `STATUS.md` or `docs/status-archive.md`. Scratch files under `$CLAUDE_JOB_DIR/tmp/a3-*`.

## Checks

By-name host tests any time (`test_afxcomp`, `test_afxbp`, `test_audiofx`, `test_menuwalk`, `test_oproto`, any you touch; `make -s -C firmware check` once at the end) and `node --test web/test/`. The coordinator's merge checks hold the build lock: don't run `tools/build-uhsdr.sh`, `merge-check.sh` or panelsim. A syntax check of the changed fork files is allowed without the lock: each file's compile command from the image's `make -B -n` (as `tools/check-boolorder.py` gets them; its `main` shows how) with `-fsyntax-only`, with the full, the RX-only and the generic image's flags, all files in one script call, never a full make. A syntax check can't see a link error: a shared UHSDR file that calls a PMR-171 symbol keeps the call inside `#ifdef PMR171_BOARD` with UHSDR's code in the `#else`, and a new fork symbol the panel shows needs a stub in `tools/panelsim/main/stubs.c` (`docs/working.md`). Hand back the build commands as not run. Commit and push after each item, the fork first (`git push -q -u origin afx-3` the first time in each). One commit per change: never a test file in the report's commit.

## Report

Rewrite `docs/reports/audio-eq.md`'s Next and add an "afx-3" section, keeping the file at most 45 lines: each item with commits and tests (by name, with counts), the FIR's cost; Next (the ARM builds, panelsim, the owner's listen). Branches pushed (the fork first). Hand back at most 4 lines.
