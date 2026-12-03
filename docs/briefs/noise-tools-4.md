# noise-tools-4: the noise tools from the app, and the DSP panel on the radio

Agent: pmr171-dev, Opus high (protocol and UI code). Call budget 45, hard: about 5 for reading, 12 for item 1, 14 for item 2, 9 for item 3, the last 5 for the report. Items in priority order; stop an item that grows past its share plus 4 and put it in Next. Written 3 Dec 2026 06:51 UTC by the coordinator. Past about 150k tokens of context with work left: commit, push, write what's left at the end of the report and stop.

## Start

Worktree `/home/user/Work/pmr171-wt/noise-tools-4`, branch `noise-tools-4` in main and the fork (`uhsdr/`), both from `noise-tools-3` (main fc354bd, fork e483f34e). The owner's goal: control of the radio and every setting from a phone or laptop. Read `docs/reports/noise-tools.md` (all, short; its Next items 2 to 4 are this job). Search, don't read whole files: NOISE_STATE (0xA9) in `firmware/oproto/oproto.h` and `docs/protocol.md`; how the fork's DSP key and its states (NR on, NB on, auto notch, manual notch, TONE) are held (`ts.dsp.active` or the like) and how a menu item reaches them; how `web/oproto.js` decodes HOP_STATE (copy that pattern) and how `web/settings.js` sends SET_VALUE by menu label; `docs/screen-mockup.html` lines near 125, 180 and 273 (its DSP pop-up), and how panelsim draws a scene (`tools/panelsim/`, its README or `check.py`'s scene list).

## What to do

1. **The on/off states from the app:** NR, NB, auto notch, manual notch and TONE each on or off from the app, through menu items SET_VALUE reaches (the smallest path, beside the three items noise-tools-3 added; say if a control message is smaller), plus menu items for rows 564 and 565 if the app can't reach them now. A change from the app sends NOISE_STATE, as a change at the radio does. `test_oproto` or `test_menuwalk` cases.
2. **The web app's DSP section:** decode NOISE_STATE in `web/oproto.js` (cap bit 24; with the bit absent, the section says the radio doesn't send it); a DSP section in the app, laid out like its other sections, showing the flags, the NR type, the NB pulse count, the notch frequency and width, and changing each by SET_VALUE on the items by label; a `web/test/` case for the decode and one for the sends. The demo mode (`web/demo.js`) answers with a made-up NOISE_STATE so the section shows without a radio.
3. **The DSP panel on the radio:** the NB pulse count, the NR type and the notch where the mockup draws them (its DSP pop-up at line 273); if the radio's screen has no place, the smallest change to both, and say so. A panelsim scene written but not run.

## Leave alone

The TX path and PTT, the store's format, sectors 0, 14 and 15, the serial EEPROM, `tools/swd/`. No device, no `openocd`, no USB serial port. Another job, glue-fix, works in the hop and crypt glue, `radio_management.c`, the FreeDV and JS8 glue's send refusals and `firmware/cryptlink/`: add beside theirs so a merge keeps both. Don't touch `STATUS.md` or `docs/status-archive.md`. Scratch files under `$CLAUDE_JOB_DIR/tmp/n4-*`.

## Checks

By-name host tests any time (`test_oproto`, `test_menuwalk`, `test_nb`, `test_notch`, any you touch) and `node --test web/test/`. The coordinator's merge check holds the build lock until about 07:30 UTC: don't run `tools/build-uhsdr.sh`, `merge-check.sh` or panelsim. A syntax check of the changed fork files is allowed without the lock: each file's compile command from the image's `make -B -n` (as `tools/check-boolorder.py` gets them; its `main` shows how) with `-fsyntax-only`, all files in one script call, never a full make. PMR-171 includes inside `#ifdef PMR171_BOARD`, UHSDR headers before any firmware header that takes `<stdbool.h>`. Hand back the build commands as not run. Commit and push after each item, the fork first (`git push -q -u origin noise-tools-4` the first time in each).

## Report

Rewrite `docs/reports/noise-tools.md` in place, at most 32 lines: keep its test figures, the Listen for paragraph and the NOISE_STATE layout; each item with commits and tests (by name, with counts); Next (the ARM builds and panelsim, not run; per-mode copies of the rows; the owner's ear in phase C). Branches pushed (the fork first). Hand back at most 4 lines.
