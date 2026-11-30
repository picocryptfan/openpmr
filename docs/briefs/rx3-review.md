# rx3-review: is the rx-screen image safe to flash for the second run

Agent: pmr171-dev, Opus xhigh (a review before a flash). Call budget 25, hard: about 18 for reading and small probes, the last 7 for the report. Written 30 Nov 2026 17:55 UTC by the coordinator. Read only, both repositories.

## Why

The first run of the receive-only image (`docs/reports/rx-power-run.md`) left a black screen and a power-off that didn't cut the power. `rx-screen` (`docs/reports/rx-screen.md`) added diag words to tell the screen's causes apart and a power-off step it calls a guess. The owner runs the next image with us; each flash needs a review first.

## Read

`docs/reports/rx-power-run.md`, `docs/reports/rx-screen.md`, `docs/reports/rx2-review.md` (the last review, its style), `docs/reports/audio-ear.md`. The image is built from `pmr171` after `rx-screen` and `audio-ear` (`docs/reports/audio-ear.md`) are merged: read what changed since the last flashed image, in `uhsdr/` `git diff 5580785f..pmr171` and here `git diff a841d61..master`, the parts the receive image builds (`split-fixes`, `rx-screen`, `audio-ear`), and the code they reach. `docs/hardware-reference.md` (expanders, power). The built ELF in the `rx-screen` worktree's `build/uhsdr/` only after `pgrep -f 'bash.*build-uhsdr'` shows nothing.

## Questions, each answered yes or no with the evidence

1. **Power-off:** what do expander 2 bits 5 and 6 drive, by the docs? Can setting bit 5 high and bit 6 low after PC13 goes low harm the radio, energize anything, or stop the next power-on? Keep the step, or take it out until the stock's routine is traced?
2. **Diag words:** do the new counters change timing in the SPI2 or panel paths, race with an interrupt, or write outside the block? Does the `tools/swd` decoder read them at the right offsets?
3. **The next run:** will one run with these words tell the black screen's causes apart (expander not started, reset writes dropped, no panel commands, SPI2 failing)? Name what each outcome would show.
4. **Still receive-only and safe:** no TX path linked, no write to flash sectors 0, 14 or 15 or the serial EEPROM, pins as the build checks list them.
5. **Audio:** is setting expander 0 bit 3 at the first volume update safe, and can the new volume steps and sample gain clip or overdrive the speaker or the handset output?
6. **Runner:** `landed` takes the exact count or that count rounded up to 32 bytes, nothing else.

## Report

`docs/reports/rx3-review.md`, at most 40 lines. Each finding has a severity (blocks the flash, fix before release, or note) with evidence (file and line). End with a one-line verdict.

## Leave alone

No code changes, no device calls, no builds of your own.

## Done when

The report is pushed on branch `rx3-review` (worktree and base in the start message). Hand back at most 8 lines.
