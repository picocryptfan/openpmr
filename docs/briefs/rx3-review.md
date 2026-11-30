# rx3-review: is the rx-screen image safe to flash for the second run

Agent: pmr171-dev, Opus xhigh (a review before a flash). Call budget 25, hard: about 18 for reading and small probes, the last 7 for the report. Written 30 Nov 2026 17:55 UTC by the coordinator. Read only, both repositories.

## Why

The first run of the receive-only image (`docs/reports/rx-power-run.md`) left a black screen and a power-off that didn't cut the power. `rx-screen` (`docs/reports/rx-screen.md`) added diag words to tell the screen's causes apart and a power-off step it calls a guess. The owner runs the next image with us; each flash needs a review first.

## Read

`docs/reports/rx-power-run.md`, `docs/reports/rx-screen.md`, `docs/reports/rx2-review.md` (the last review, its style), `docs/reports/audio-ear.md`, `docs/reports/power-trace.md`. The image is built from `pmr171` after `rx-screen`, `audio-ear` (`docs/reports/audio-ear.md`) and `power-fix` are merged: read what changed since the last flashed image, in `uhsdr/` `git diff 5580785f..pmr171` and here `git diff a841d61..master`, the parts the receive image builds (`split-fixes`, `rx-screen`, `audio-ear`, `power-fix`), and the code they reach. `docs/hardware-reference.md` (expanders, power). The image to be flashed: `~/Work/pmr171-open-source/build/flash/rx-bfad48b8.elf` (fork `bfad48b8`; read it with `arm-none-eabi-objdump` or `nm`, never write it).

## Questions, each answered yes or no with the evidence

1. **Power-off:** `power-trace` (`docs/reports/power-trace.md`) found the stock's cut; fork `power-fix` follows it: exp 0 bit 3 low and exp 2 bit 5 high, bit 6 low first (clock and SysTick still running), then interrupts off, the clock reset, LED and backlight off, PC13 low last, then a spin. Does ours match the stock's order where it matters? Can that step harm the radio, energize anything, hang before PC13 (an expander stall with the tick still on), or stop the next power-on?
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
