# flash-trim: the full image back over bank 1's 64 KiB floor, with room for the next features

Agent: pmr171-dev, Opus high (what the radio's image holds; audio code). Call budget 32, hard: about 5 for reading, 14 for item 1, 8 for item 2, the last 5 for the checks and the report. Stop an item that grows past its share plus 4 and put it in Next. Written 3 Dec 2026 04:11 UTC by the coordinator. Past about 150k tokens of context with work left: commit, push, write what's left at the end of the report and stop.

## Start

Worktree `/home/user/Work/pmr171-wt/flash-trim`, branch `flash-trim` in main (1ade52f) and in the fork (`uhsdr/`, 593d6a96). Merge check 18 failed on this: `layout FAIL: 60088 B free in bank 1 (image ends at 0x080f1548), under 65536` (the full image; the receive image has 93116). Read `docs/reports/flash-budget.md` (§2 and §3) and `docs/reports/fonts-bank2.md` (the top). Search, don't read whole files: `tools/check-pmr171-layout.sh` (`B1_MIN_FREE`, check 5), the fork's Makefile (the CMSIS DSP sources and flags: `-ffunction-sections`, `-fdata-sections`, `--gc-sections`, LTO), the FFT calls (the fork calls `arm_cfft_sR_f32_len128` and `len256` in `audio_nr.c` and `audio_convolution.c`; search for every other `arm_cfft`, `arm_rfft` and `arm_cfft_sR_` use).

## What to do

Target: the full image at 96 KiB or more free in bank 1 (the floor plus room for the tuner glue and the board job coming next), the receive image not worse. Don't lower the floor.

1. **The CMSIS FFT tables we never use** (§3 item 2, up to 62.6 KiB): find what keeps the tables for sizes we don't call (the link map, `--cref`, or `nm` on the ELF), and stop linking them without changing any FFT we do call. Show by name that the tables of every size still called are in the ELF, and the bytes saved in each image.
2. **If still short of the target:** the next cheapest of §3 that changes nothing on air or in the audio (item 7, UHSDR code the PMR-171 never runs, behind `#ifdef PMR171_BOARD` or the board's own `#if`). Not items 4 or 5 (they change CPU load or audio). Stop at the target.

## Leave alone

The linker script's store, sectors 10-15, the guard and check 1 of the layout check; the floor; `firmware/` (other jobs); the TX path. No device. The upstream build (`both`) must still build: a fork change that the upstream doesn't take sits inside `#ifdef PMR171_BOARD`. Another job, board-model, builds in its own worktree: `build-uhsdr.sh` makes one build wait for the other on its own. Don't touch `STATUS.md` or `docs/status-archive.md`. Scratch files under `$CLAUDE_JOB_DIR/tmp/ft-*`.

## Checks

Each build in the foreground with a `timeout` of 600000: `tools/build-uhsdr.sh firmware-pmr171` and `firmware-pmr171-rx`, each followed by `tools/check-pmr171-layout.sh` on its ELF (`build/uhsdr/fw-i40h7-pmr171.elf`, `build/uhsdr/fw-i40h7-pmr171-rx.elf`); at the end `tools/build-uhsdr.sh both`. Warnings at or below `tools/warnings-baseline`. Commit and push after each item, the fork first (`git push -u origin flash-trim` the first time in each).

## Report

`docs/reports/flash-trim.md`, at most 20 lines: what kept the tables and what changed, bytes saved per image (bank 1 free before and after, sectors 8-9), the FFT sizes still in the ELF, item 2 if done, commits, Next. Branches pushed. Hand back at most 4 lines.
