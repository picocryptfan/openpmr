# web-spectrum: the web app's spectrum centred on the right frequency, and its tuning line as on the radio

Agent: pmr171-dev, Opus high (the protocol glue on the radio). Call budget 22, hard: about 5 for reading, 10 for the fix and tests, 3 for the checks, the last 4 for the report. Written 2 Dec 2026 22:44 UTC by the coordinator. Past about 150k tokens of context with work left: commit, push, write what's left at the end of the report and stop.

## Start

Worktree `/home/user/Work/pmr171-wt/web-spectrum`, branch `web-spectrum` in main and in the fork (`uhsdr/`), from master 1aec79d and fork 62a9ddd6. Read section 1 of `docs/reports/birdies.md` (12 lines). Search, don't read whole files: the fork's `drivers/pmr171/pmr171_oproto_glue.c` (`freq_delta` at 219, the spectrum frame near 953, how `spec_out` is filled), `drivers/ui/lcd/ui_spectrum.c` (1938, 2409 `bin_offset`), `pmr171_cat_glue.c:430-433`; `web/app.js` (the spectrum drawing near 248-272, and any waterfall).

## Why

The radio's scope labels were 12 kHz off because the FFT is centred on the LO (the dial plus the translate, -12 kHz by default), not on the dial; the radio's labels are fixed (ui_spectrum.c:1938). The protocol's spectrum frame sends `centre_hz = df.tune_new + freq_delta()`, and `freq_delta()` is the translate only in the DIGIQ case, so the web app may draw its passband and line 12 kHz away from the signal. The owner's decision for the tuning line (2 Dec 2026): dimmer in the scope, none in the waterfall, every marker the same.

## What to do

1. **The frame's centre.** From the code, at magnify 0 and above it, in CW (the CW dial offset) and in the DIGIQ case: what frequency the frame's middle point really is, against what `centre_hz` says, and against what `rx_hz` says. If they disagree, fix the glue so the web app's passband and line land on the signal, the way the radio's labels and the stock CAT spectrum (`pmr171_cat_glue.c:430-433`) do it (either `centre_hz` counts the translate, or the points are re-centred on the dial as `bin_offset` does; say which and why). Host test in `firmware/test/test_oproto.c` if the glue has a seam, else describe the check. If they agree already, say so with the lines and change nothing there.
2. **The web app's tuning line:** its own colour token (light and dark themes), dimmer than the trace as the radio's #996c24 is against its trace; no line in the web app's waterfall if it has one. The passband stays.
3. Update `docs/protocol.md` if what `centre_hz` means changes.

## Leave alone

The radio's own spectrum drawing (`ui_spectrum.c`), the keys, `web/settings.js` and the settings pages (another job, mode-menu-4, works there), `firmware/wspr/`, the TX path and PTT, `tools/swd/`, the store. No device, no USB serial port. Scratch files under `$CLAUDE_JOB_DIR/tmp/wsp2-*`.

## Checks

`test_oproto` by name, and the web app's own tests (`web/test/`, by its README). One ARM build at the end if the fork changed, after `flock -w 590 ~/Work/pmr171-open-source/build/merge-check.lock true` in the same command: `tools/build-uhsdr.sh firmware-pmr171-rx`; if the wait times out, don't wait again: commit, push, hand back with it listed as not run. Each in the foreground with a `timeout` above its length. Commit and push after each item with a plain `git push`, the fork first.

## Report

`docs/reports/web-spectrum.md`, at most 15 lines: item 1's answer with lines and the fix, item 2's colours, tests by name with counts, the build's free flash bytes, what the owner should look at in the web app. Branches pushed. Hand back at most 4 lines.
