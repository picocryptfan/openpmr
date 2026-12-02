# birdies-2: the spectrum's edge labels counted from the LO

Agent: pmr171-dev, Sonnet (a one-line fix and a panelsim scene). Call budget 14, hard: about 2 for reading, 6 for the fix and the scene, 3 for the checks, the last 3 for the report. Written 2 Dec 2026 21:45 UTC by the coordinator.

## Start

Worktree `/home/user/Work/pmr171-wt/birdies`, branch `birdies` in main and in the fork (`uhsdr/`), where the last job stopped. Read `docs/reports/birdies.md` lines 1-11 (item 1: the labels at `ui_spectrum.c:1934` centre on the dial and leave out the translate and the CW offset; lines 1970-1975 do it right).

## What to do

1. Make the fix at line 1934 as the report gives it, the same sum as lines 1970-1975 use (check its signs against them).
2. A panelsim scene with `sim_translate_hz = -12000` (the stub at `tools/panelsim/main/stubs.c:71`) at magnify 0, dial 7.108.000 LSB: the edge labels read 7.072 and 7.120, and the tuning line sits 12 kHz right of the centre. Add a check of the label text if the scene format has one; otherwise state the label text you read off the picture (Read the PNG).

## Leave alone

Everything else in the spectrum, the keys and mode glue (mode-menu is working on them), `firmware/wspr/`, `tools/swd/`, the store, TX. No device. Scratch files under `$CLAUDE_JOB_DIR/tmp/bd2-*`. PNGs are never committed.

## Checks

Panelsim `check.py` all scenes pass with no covers and no new fork warning, after `flock -w 590 ~/Work/pmr171-open-source/build/merge-check.lock true` in the same command, once; if it times out, commit, push and say so. No ARM build (the merge check does it). Foreground, with a `timeout` above its length. Commit and push, the fork first.

## Report

Add at most 6 lines under a heading "birdies-2" at the end of `docs/reports/birdies.md`: the commits, the scene, the labels read, the check. Branches pushed. Hand back at most 3 lines.
