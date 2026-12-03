# glue-fix-2: the glue review's findings 6 and 9, and the strip's Crypt reasons

Agent: pmr171-dev, Opus high (interrupt-shared state beside the audio path). Call budget 30, hard: about 4 for reading, 10 for item 1, 8 for item 2, 4 for item 3, the last 4 for the report. Items in this order; stop an item that grows past its share plus 3 and put it in Next. Written 3 Dec 2026 06:58 UTC by the coordinator. Past about 150k tokens of context with work left: commit, push, write what's left at the end of the report and stop.

## Start

Worktree `/home/user/Work/pmr171-wt/glue-fix-2`, branch `glue-fix-2` in main and the fork (`uhsdr/`), both from `glue-fix` (main 5573781, fork efb912d2). Read `docs/reports/glue-review.md` findings 6 and 9 (search "^6\." and "^9\.") and `docs/reports/glue-fix.md` (20 lines). Search, don't read whole files: `isr_tick_us` in the fork's `pmr171_hop_glue.c`, `tick_us` in `pmr171_crypt_glue.c`, `audio_dac_muting_flag` across the fork (who sets and clears it, where the audio driver reads it), `Pmr171Crypt_ClearRefuse` and the strip's `lock[28]` in `pmr171_mainview_glue.c`.

## What to do

1. **Finding 6, one tick:** one 64-bit ms count, kept in SysTick (or extended from `HAL_GetTick` in one place) and read with IRQs off from the main loop, used by both the crypt and the hop glue in place of `isr_tick_us` and `tick_us`, so the hop clock and the crypt clock agree after 49.7 days of uptime. A host test where a glue has one (a tick wrap at 2^32 ms), else say how to check it.
2. **Finding 9, a hop mute of its own:** a hop mute flag the hop glue sets and clears, ORed with `ts.audio_dac_muting_flag` where the audio driver reads it, so the hop never clears a mute UHSDR set (a band or mode change). With Hop off, nothing differs.
3. **The strip's Crypt reasons:** check each reason `Pmr171Crypt_ClearRefuse` shows fits the strip's field (`lock[28]` and the pixel width the strip gives it, from the font's width); shorten any that don't, keeping them plain.

## Leave alone

The TX path beyond the refusals glue-fix added, the store's format, sectors 0, 14 and 15, the serial EEPROM, `tools/swd/`. No device, no `openocd`, no USB serial port, no key-up. Another job, noise-tools-4, works in the protocol's NOISE_STATE, `web/` and the DSP panel: add beside theirs. Don't touch `STATUS.md` or `docs/status-archive.md`. Scratch files under `$CLAUDE_JOB_DIR/tmp/g2-*`.

## Checks

By-name host tests any time (`make -s -C firmware run-hopsync`, `test_hop`, `test_hoprun`, `test_cryptlink`, `test_send_glue`, `test_aprs_glue`, `test_oproto`, any you touch). The coordinator's merge check holds the build lock until about 07:30 UTC: don't run `tools/build-uhsdr.sh`, `merge-check.sh` or panelsim. A syntax check of the changed fork files is allowed without the lock: each file's compile command from the image's `make -B -n` (as `tools/check-boolorder.py` gets them; its `main` shows how) with `-fsyntax-only`, with the full and the RX-only image's flags, all files in one script call, never a full make. PMR-171 includes inside `#ifdef PMR171_BOARD`, UHSDR headers before any firmware header that takes `<stdbool.h>`. Hand back the build commands as not run. Commit and push after each item, the fork first (`git push -q -u origin glue-fix-2` the first time in each). One commit per change: never a test file in the report's commit.

## Report

Add to `docs/reports/glue-fix.md` in place, keeping it at most 30 lines: findings 6 and 9 and the strip reasons, with commits and tests (by name, with counts); update its Next (drop what's done; keep the ARM builds, panelsim and the device run as not run). Branches pushed (the fork first). Hand back at most 4 lines.
