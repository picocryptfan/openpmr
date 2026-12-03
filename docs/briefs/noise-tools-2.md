# noise-tools-2: the NB at every filter width, the manual notch and PEAK, the noise state over the protocol

Agent: pmr171-dev, Opus high (DSP code). Call budget 42, hard: about 6 for reading, 12 for item 1, 10 for item 2, 7 for item 3, the last 7 for item 4 and the report. Items in priority order; stop an item that grows past its share plus 4 and put it in Next. Written 3 Dec 2026 06:15 UTC by the coordinator. Past about 150k tokens of context with work left: commit, push, write what's left at the end of the report and stop.

## Start

Worktree `/home/user/Work/pmr171-wt/noise-tools-2`, branch `noise-tools-2` in main (5e095eb) and the fork (`uhsdr/`, a488dd24). Beta 1 ships "the noise tools (both NRs, NB, manual notch)", tried by the owner's ear (`docs/release-1-roadmap.md` § What Beta 1 holds, item 3). Read `docs/reports/noise-tools.md` (all; its Next and item 3 are this job) and `docs/briefs/noise-tools.md` lines 11 and 17 (what the owner asked). Search, don't read whole files: the fork's `pmr171_nb.c` and where it's called (search `sampleRateDecim`, the NR frame loop in the audio driver), UHSDR's notch (search `notch` in `audio_driver.c` and the UI) and PEAK (search `PEAK` in the fork and `web/`), `firmware/oproto/oproto.h` (how a state push is laid out; ids 0xA0-0xA8 and capability bits to 23 are taken), `docs/protocol.md`'s message table, `docs/screen-mockup.html` (search "NB", "notch", "DSP").

## What to do

1. **The NB at every filter width:** today it runs only on 12 kHz NR frames (`sampleRateDecim == 12000`), so with wider filters it never runs (noise-tools' guess for "seems to do nothing"). Make it run at each rate the filters use, or say exactly why it can't and the smallest change that would; check the 1-in-8 missed pulses (the search starting 13 samples into each 128-sample frame) with `test_nb` at each rate. The pulse count must count at every width.
2. **Manual notch and PEAK** (noise-tools' item 3): a manual notch with a frequency and a width beside the automatic one, as rows with ids from 648 up to at most 663 (`EEPROM_FIRST_UNUSED` to the next free id), kept after power-off; host tests for its depth and width. PEAK renamed for what it does (a CW tone filter that follows the CW pitch) everywhere the screens, the menu and `web/` name it; the stored id stays.
3. **The noise state over the protocol** (additive, protocol 1.3): the NR type, the NB pulse count and the notch in the radio's state, in the smallest addition (a field in an existing push if the layout allows, or a new id after 0xA8 and a capability bit after 23), `docs/protocol.md` and `test_oproto` cases; the web app shows them on its DSP controls, with a `web/test/` case.
4. **The DSP panel** if calls remain: the NB count, the NR type and the notch where the mockup draws them; the panelsim scene written but not run (below).

## Leave alone

The TX path and PTT, the store's format, sectors 0, 14 and 15, the serial EEPROM, `tools/swd/`. No device, no `openocd`, no USB serial port. No code copied into our files from outside the fork; UHSDR's own code is ours to change. Another job, hop-glue, works in the fork's menu rows (ids 624-647), the crypt and a new hop glue, oproto's HOP_STATE and the status bar: add beside theirs so a merge keeps both. Don't touch `STATUS.md` or `docs/status-archive.md`. Scratch files under `$CLAUDE_JOB_DIR/tmp/n2-*`.

## Checks

By-name host tests any time (`test_nb`, `test_lmsnr`, `test_oproto`, `test_menuwalk`, a notch test, any you touch) and `node --test web/test/` if `web/` changes. The coordinator's merge check holds the build lock until about 07:05 UTC: don't run `tools/build-uhsdr.sh`, `merge-check.sh` or panelsim. A syntax check of the changed fork files is allowed without the lock: each file's compile command from the image's `make -B -n` (as `tools/check-boolorder.py` gets them; its `main` shows how) with `-fsyntax-only`, all files in one script call, never a full make. PMR-171 includes inside `#ifdef PMR171_BOARD`, UHSDR headers before any firmware header that takes `<stdbool.h>`. Hand back the build commands as not run. Commit and push after each item, the fork first (`git push -q -u origin noise-tools-2` the first time in each).

## Report

Rewrite `docs/reports/noise-tools.md` in place, at most 30 lines: keep its test figures and the Listen for paragraph (update it for the NB at wider filters and the notch); each item with commits and tests (by name, with counts); the rows' ids; the protocol addition; Next (the ARM builds and panelsim, not run; per-mode copies of the rows; the owner's ear in phase C). Branches pushed (the fork first). Hand back at most 4 lines.
