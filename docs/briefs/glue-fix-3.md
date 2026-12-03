# glue-fix-3: the hop mute on the receive audio, the strip's Crypt reasons by pixel

Agent: pmr171-dev, Opus high (the receive audio path in the audio interrupt). Call budget 24, hard: about 4 for reading, 10 for item 1, 6 for item 2, the last 4 for the report. Items in this order; stop an item that grows past its share plus 3 and put it in Next. Written 3 Dec 2026 07:04 UTC by the coordinator. Past about 150k tokens of context with work left: commit, push, write what's left at the end of the report and stop.

## Start

Worktree `/home/user/Work/pmr171-wt/glue-fix-3`, branch `glue-fix-3` in main and the fork (`uhsdr/`), both from `glue-fix-2` (main 6b84b12, fork 7a99742b). Read `docs/reports/glue-fix.md` (short; its items 6 and 7 and Next). Search, don't read whole files: `PMR171_HOP_MUTE` and `pmr171_hop_mute` across the fork; in `audio_driver.c`, how the receive path silences its output today (search `mute`, `af_disabled`, `audio_processor_input_mute_counter`, `rx_muting`, the codec's output write in the RX branch of the audio interrupt); `Pmr171Crypt_ClearRefuse` and the strip's `lock[28]` in `pmr171_mainview_glue.c`, the font it's drawn in and the strip field's pixel width.

## What to do

1. **The hop mute on the receive audio:** the hop's mute window silences the speaker and the USB audio during each retune, through the cheapest place the RX branch already silences its output (name it, and say why it doesn't fight UHSDR's own mutes). With Hop off, the RX path does exactly what it does now: one flag test at most. If no host test can reach it, say how the device run hears it.
2. **The strip's Crypt reasons by pixel:** each reason `Pmr171Crypt_ClearRefuse` shows drawn in the strip's font fits the pixel width the strip gives the lock field; shorten any that don't, keeping them plain, and make a reason too wide show cut rather than not at all, if that's one line.

## Leave alone

The TX path, the store's format, sectors 0, 14 and 15, the serial EEPROM, `tools/swd/`, `web/`. No device, no `openocd`, no USB serial port, no key-up. Another job, noise-tools-5, works in the DSP pop-up and the main view's DSP box: add beside theirs. Don't touch `STATUS.md` or `docs/status-archive.md`. Scratch files under `$CLAUDE_JOB_DIR/tmp/g3-*`.

## Checks

By-name host tests any time (`make -s -C firmware check test` is allowed: host only, no lock). The coordinator's merge checks hold the build lock: don't run `tools/build-uhsdr.sh`, `merge-check.sh` or panelsim. A syntax check of the changed fork files is allowed without the lock: each file's compile command from the image's `make -B -n` (as `tools/check-boolorder.py` gets them; its `main` shows how) with `-fsyntax-only`, with the full and the RX-only image's flags, all files in one script call, never a full make. PMR-171 includes inside `#ifdef PMR171_BOARD`, UHSDR headers before any firmware header that takes `<stdbool.h>`. Hand back the build commands as not run. Commit and push after each item, the fork first (`git push -q -u origin glue-fix-3` the first time in each). One commit per change.

## Report

Update `docs/reports/glue-fix.md` in place, keeping it at most 30 lines: items 1 and 2 with commits and tests; Next (drop what's done; keep the ARM builds, panelsim and the device run as not run). Branches pushed (the fork first). Hand back at most 4 lines.
