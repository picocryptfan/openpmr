# audio-eq-2: the EQ, the TX compressor and the passband edges on the radio

Agent: pmr171-dev, Opus high (the receive and TX audio paths in the audio interrupt). Call budget 45, hard: about 6 for reading, 14 for item 1, 12 for item 2, 9 for item 3, the last 4 for the report. Items in this order; stop an item that grows past its share plus 3 and put it in Next. Written 3 Dec 2026 07:45 UTC by the coordinator. Past about 150k tokens of context with work left: commit, push, write what's left at the end of the report and stop.

## Start

Worktree `/home/user/Work/pmr171-wt/audio-eq-2`, branch `audio-eq-2` in main (from `audio-eq`, 3b43ee8) and the fork (`uhsdr/`, from the coordinator's local pmr171, 36af983c). The owner's goal: the stock radio's features kept and heavily improved, and every setting reachable from a phone or laptop. Read `docs/reports/audio-eq.md` (29 lines; its "Into the fork" section is this job). Search, don't read whole files: the lines that section names in `audio_driver.c` and `tx_processor.c`; how the noise-tools jobs added a PMR-171 core to the fork's build (`pmr171_notch.c` and `SRC +=` in `mchf-eclipse/Makefile`, compiled in place from `firmware/` the way the CAT glue's sources are); how row 648 (`EEPROM_PMR171_NOTCH_BW`) was added in `ui_configuration.h` and `.c` and its menu item in `ui_menu.c` and the menu's tables; `EEPROM_FIRST_UNUSED` (649 on pmr171).

## What to do

1. **The EQ:** receive and TX, five bands each, bands 0 and 1 being UHSDR's bass and treble with the same rows, so the stock's BAS and TRB still read right; new rows from 649 for bands 2 to 4 (receive and TX), with menu items beside bass and treble. Coefficients only on a change, never in the interrupt.
2. **The TX compressor:** where the report says, its level a row (0 off, 1 to 10), a menu item beside UHSDR's compressor; UHSDR's `tx_comp_level` held at its gentlest while ours is on, and nothing different while ours is off. No key-up: say what the owner should listen for on the first TX test.
3. **The passband edges:** a low and a high edge in 50 Hz steps (two rows, one pair for SSB and one for CW if it fits, else one pair and say so), used through `arm_fir_f32` in place of the audio filter when the user picks "custom" in the filter list; UHSDR's fixed filters unchanged otherwise. If it doesn't fit its share, its design in the report and the code in Next.

Every new row goes in the store's table with its range and default, and through a menu item, so the app reaches it by SET_VALUE on the label as it does the others: say each label. PMR-171 code inside `#ifdef PMR171_BOARD`; wherever a shared UHSDR file changes, UHSDR's own code stays in the `#else`, so the generic image (`fw-i40h7`) still links: a syntax check can't see a link error, so check by name that every new symbol a shared file calls is defined in a file the generic image builds, or is guarded.

## Leave alone

The TX path beyond the audio processing above, PTT, the store's format (rows are added, not moved), sectors 0, 14 and 15, the serial EEPROM, `tools/swd/`, `web/`. No device, no `openocd`, no USB serial port, no key-up. Another job, sat-track, works in the fork's oproto glue, the main loop, a satellite menu item and `web/`: add beside theirs; it adds no rows. Don't touch `STATUS.md` or `docs/status-archive.md`. Scratch files under `$CLAUDE_JOB_DIR/tmp/a2-*`.

## Checks

By-name host tests any time (`test_audiofx`, `test_afxcomp`, `test_afxbp`, `test_menuwalk`, `test_oproto`, any you touch); skip `make test` (test_flash_store is slow). The coordinator's merge checks hold the build lock: don't run `tools/build-uhsdr.sh`, `merge-check.sh` or panelsim. A syntax check of the changed fork files is allowed without the lock: each file's compile command from the image's `make -B -n` (as `tools/check-boolorder.py` gets them; its `main` shows how) with `-fsyntax-only`, with the full, the RX-only and the generic image's flags, all files in one script call, never a full make. PMR-171 includes inside `#ifdef PMR171_BOARD`, UHSDR headers before any firmware header that takes `<stdbool.h>`. Hand back the build commands as not run. Commit and push after each item, the fork first (`git push -q -u origin audio-eq-2` the first time in each). One commit per change: never a test file in the report's commit.

## Report

Add to `docs/reports/audio-eq.md` in place, keeping it at most 40 lines: the rows (ids, ranges, defaults), the menu labels, where each core runs and its cost per block, commits and tests (by name, with counts), what to listen for, and Next (the ARM builds, panelsim and the device listen, not run). Branches pushed (the fork first). Hand back at most 4 lines.
