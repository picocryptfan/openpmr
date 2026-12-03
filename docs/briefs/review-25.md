# review-25: review of the fork changes merged for check 25 (glue fixes, noise tools, release name, satellites, EQ and compressor)

Agent: pmr171-dev, Opus xhigh (a review of code in the audio interrupt, the TX audio and the TX frequency). Call budget 30, hard: about 22 for reading and checking, the last 8 for the report and its commits. Written 3 Dec 2026 07:58 UTC by the coordinator. Past about 150k tokens of context with work left: commit, push, write what's left at the end of the report and stop.

## Start

Worktree `/home/user/Work/pmr171-wt/review-25`, branch `review-25` in main (from master f54e7ad) and the fork (`uhsdr/`, from pmr171 a9506df4). The fork's diff under review is `git -C uhsdr diff 468f1efe..a9506df4 -- mchf-eclipse` (32 files, about 990 lines added); main's `firmware/sat/`, `firmware/audiofx/` and `firmware/oproto/` changes since f9785cc only where the fork calls them. Read `docs/reports/glue-review.md`'s format (its first 15 lines) and copy it. Read diffs by file with `git diff ... -- <file>`, never the whole diff at once; start with the largest: `pmr171_sat_glue.c`, `pmr171_afx.c`, `audio_driver.c`, `tx_processor.c`, `pmr171_hop_glue.c`, `pmr171_crypt_glue.c`, `radio_management.c`, `pmr171_oproto_glue.c`.

## What to look for, in this order

1. **TX and the radio's safety:** anything that keys, changes the TX frequency (the satellite glue's split TX: never while keyed, inside the TX range setting and its bounds, no retune that walks out of band), or changes TX audio level (the compressor's ceiling against UHSDR's ALC; can the EQ's +20 dB bands with the compressor drive the TX audio past what it was before at the same mic gain?). The SWR trip and the other protections must hold in all three TX range settings.
2. **The audio interrupt:** work done in it that belongs in the main loop (coefficients, `log10f`/`powf` per block, doubles), shared state read without the right ordering (`volatile`, a 64-bit read on a 32-bit core, a struct updated while the interrupt reads it), stack use, the hop mute and the crypt refusal.
3. **The store and the menu:** rows 649-655 (ranges, defaults, a store from before them reading right), each new menu item's bounds and step, the app reaching each by its label.
4. **Images:** the generic image (`fw-i40h7`) and the RX-only image: a PMR-171 symbol called from a shared file without a guard, TX code in the RX-only image.

Each finding: the file and line, what goes wrong and when, its severity (high: harms the radio, keys wrongly, or breaks a build; medium: wrong behaviour the user sees; low: style or a later risk), and the smallest fix in words. Don't fix anything in this job. Say what you checked and found sound, in one line each.

## Leave alone

Everything but the report: no code changes, no device, no `openocd`, no USB serial port, no builds (`tools/build-uhsdr.sh`, `merge-check.sh` and panelsim hold the coordinator's lock; check 25 is running). Host tests by name are allowed when a finding needs one. Don't touch `STATUS.md` or `docs/status-archive.md`. Scratch files under `$CLAUDE_JOB_DIR/tmp/r25-*`.

## Report

`docs/reports/review-25.md`, at most 45 lines: findings first, by severity, numbered; then what was checked and sound. Commit and push it (`git push -q -u origin review-25`). Hand back at most 4 lines: the counts by severity and the high ones in a phrase each.
