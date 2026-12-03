# noise-tools-5: the DSP panel on the radio

Agent: pmr171-dev, Opus high (UI code on the radio). Call budget 26, hard: about 5 for reading, 14 for item 1, 3 for item 2, the last 4 for the report. Written 3 Dec 2026 06:58 UTC by the coordinator. Past about 150k tokens of context with work left: commit, push, write what's left at the end of the report and stop.

## Start

Worktree `/home/user/Work/pmr171-wt/noise-tools-5`, branch `noise-tools-5` in main and the fork (`uhsdr/`), both from `noise-tools-4` (main 1fb2595, fork be2631d9). Beta 1 ships "the new screen as the mockup" and the noise tools. Read `docs/reports/noise-tools.md` (short; its Next names this job). Search, don't read whole files: `docs/screen-mockup.html` line 273 (the DSP pop-up's rows) and line 672 (what the DSP key does); how the fork draws another pop-up the mockup has (search `openPop` targets in the mockup, then the same name in the fork's `pmr171_mainview_glue.c` or the pop-up glue) and how its rows step; where the NB pulse count, the NR type and the notch live (NOISE_STATE's fields in the fork's oproto glue); how panelsim draws a scene (`tools/panelsim/`, its scene list).

## What to do

1. **The DSP pop-up:** the DSP key opens a pop-up as the mockup draws it, its rows stepping as the other pop-ups' rows do: NR type and strength, NB on and threshold with the live pulse count beside it, auto notch, manual notch with its frequency and width, TONE. Each row changes the same setting the menu item does, so NOISE_STATE goes to the app on each change. Where a mockup row has no setting yet (AFC), leave it out and say so. If the radio's screen can't take every row, the smallest change to both, and say so.
2. **A panelsim scene** for the pop-up, written but not run.

## Leave alone

The TX path and PTT, the store's format, sectors 0, 14 and 15, the serial EEPROM, `tools/swd/`, `web/`. No device, no `openocd`, no USB serial port. Another job, glue-fix-2, works in the hop and crypt glue and the status strip: add beside theirs. Don't touch `STATUS.md` or `docs/status-archive.md`. Scratch files under `$CLAUDE_JOB_DIR/tmp/n5-*`.

## Checks

By-name host tests any time (`test_menuwalk`, `test_oproto`, any you touch). The coordinator's merge checks hold the build lock: don't run `tools/build-uhsdr.sh`, `merge-check.sh` or panelsim. A syntax check of the changed fork files is allowed without the lock: each file's compile command from the image's `make -B -n` (as `tools/check-boolorder.py` gets them; its `main` shows how) with `-fsyntax-only`, with the full and the RX-only image's flags, all files in one script call, never a full make. PMR-171 includes inside `#ifdef PMR171_BOARD`, UHSDR headers before any firmware header that takes `<stdbool.h>`. Hand back the build commands as not run. Commit and push after each item, the fork first (`git push -q -u origin noise-tools-5` the first time in each). One commit per change: never a test file in the report's commit.

## Report

Rewrite `docs/reports/noise-tools.md` in place, at most 32 lines: keep what's there, shortened where needed; the pop-up's rows and what each changes, the panelsim scene's name; Next (the ARM builds and panelsim, not run; per-mode copies of the rows; the owner's ear in phase C). Branches pushed (the fork first). Hand back at most 4 lines.
