# tune-line: the tuning line dimmer in the spectrum, and gone from the waterfall

Agent: pmr171-dev, Sonnet (a colour and a removed line, mockup first). Call budget 20, hard: about 3 for reading, 8 for the mockup and the fork, 5 for the checks, the last 4 for the report. Written 2 Dec 2026 22:04 UTC by the coordinator. Past about 150k tokens of context with work left: commit, push, write what's left at the end of the report and stop.

## Start

Worktree `/home/user/Work/pmr171-wt/tune-line`, branch `tune-line` in main and in the fork (`uhsdr/`), from master 607cc2e and fork f64ee99b (local merges not yet on origin; your branch push carries them). Search, don't read whole files.

## The owner's words (2 Dec 2026, about 22:03 UTC, on image Z)

"start with it dimmer and remove it from the waterfall". The tuning line is already 1 px wide; it looked wide because it is full-brightness amber on a dark screen.

## What to do

1. **Mockup first** (`docs/screen-mockup.html`): the spectrum's tuning line (`R(160,y,1,h,C.amb)` in `drawSpec`) gets a new colour, a dimmer amber of its own (say `C.ambL`, about 60% of `C.amb` `#ffb43c`, so about `#996c24`), still clearly apart from the passband shade `C.ambD` `#6e4b14` beside it and from the panel `#141310`; adjust by eye in the render. Remove the tuning line from every waterfall the mockup draws (search for where the waterfall canvas gets its centre or marker column). Other uses of `C.amb` (text, the zoom's passband edges) stay.
2. **The fork the same:** the scope's line colour is `scope.centre` (`pmr171_mainview_glue.c:82`, `mv_rgb565(c->amb)`): give it the new colour from the palette, as the mockup does, and keep `Pmr171MainView_Amber()` for everything else. In `ui_spectrum.c` the waterfall's marker pixel (line 1411, `spectrum_pixel_buf[marker_line_pixel_pos[idx]] = ...`) is not drawn on the PMR-171 (inside the PMR171 build's own guard, as the file's other PMR-171 changes are); upstream's path unchanged. Every marker (CW, RTTY, PSK, the digital modes) follows the same rule: dimmer in the scope, none in the waterfall.

## Leave alone

The passband shade, the edge labels, the grid, the trace, the web app's spectrum (say in Next if it draws the line), the keys, `firmware/`, `tools/swd/`, the TX path. No device. Scratch files under `$CLAUDE_JOB_DIR/tmp/tl-*`. PNGs are never committed. mode-menu-2 works at the same time on the keys, SET's menu, the docs' MODE wording and panelsim's DIGI scenes: don't touch those.

## Checks

Panelsim, the mockup render and the ARM build each wait for the build lock in the same command: `flock -w 590 ~/Work/pmr171-open-source/build/merge-check.lock true`, once; if it times out, don't wait again: commit, push, hand back with those listed as not run. Panelsim `check.py` all scenes pass with no covers; Read the main scene's PNG and the mockup's main view (`node tools/mockup-shot.js`) once each and check the line is dimmer, still seen, and absent from the waterfall in both. One ARM build, `tools/build-uhsdr.sh firmware-pmr171-rx`, then `tools/check-pmr171-layout.sh build/uhsdr/fw-i40h7-pmr171-rx.elf` (that exact file). Each in the foreground with a `timeout` above its length. No `make check test` (the coordinator's merge check runs it). Commit and push after each item with a plain `git push`, the fork first.

## Report

`docs/reports/tune-line.md`, at most 12 lines: each item with commits, the colour chosen (hex and RGB565), the picture check, panelsim's result, free flash bytes, Next. Branches pushed. Hand back at most 4 lines.
