# wspr-screen: the WSPR decode list on the radio, in the mockup and in panelsim

Agent: pmr171-dev, Opus high (a new screen in the fork). Call budget 36, hard: about 6 for reading, 18 for the code and scenes, 6 for the checks, the last 6 for the report. Items in priority order; stop an item that grows past 10 calls and put it in Next. Written 2 Dec 2026 20:52 UTC by the coordinator. Past about 150k tokens of context with work left: commit, push, write what's left at the end of the report and stop.

## Start

Worktree `/home/user/Work/pmr171-wt/wspr-screen`, branch `wspr-screen` in main and in the fork (`uhsdr/`), both from wspr-glue's tips (main 2cae591, fork e73b3a21). Read `docs/reports/wspr-glue.md` (19 lines). Then search, don't read whole files: the FT8 decode-list screen in the fork (how it draws rows, scrolls with ▲▼, its status line and the top strip), `Pmr171Wspr_Decodes` and `Pmr171Wspr_StatusText` in `pmr171_wspr_glue.c`, and in `docs/screen-mockup.html` the `ft8` view (`data-view="ft8"`) and the Modes list.

Another job, wspr-glue-2, works at the same time from the same base on the decoder's slices (`firmware/wspr/`), the Modes row and dial in the fork (`pmr171_modekey_glue.c`, uikeys) and `tools/swd/`. Leave those to it, so the two branches merge cleanly.

## Why

`docs/coverage.md`, weak signal: "WSPR beacon and decode". The radio decodes WSPR now but has nowhere to show it. The owner's rule for screens: build exactly as the mockup, so the mockup comes first and the radio matches it.

## What to do

1. **Mockup.** A `wspr` view beside `ft8`, in the same style: the top strip as on the other mode screens; the list newest first with UTC, SNR, dt, frequency, drift, call, grid, dBm; a status line (the next slot's countdown, the last decode's time as `Pmr171Wspr_StatusText` gives it, the count heard). It must fit 320 px at the screen's fonts: if all eight columns don't fit, shorten the frequency (an offset in Hz) or drop drift before touching call, grid, SNR or dBm, and say which in the report. Also a WSPR row in the mockup's Modes list after FT8, with ▶ like FT8's.
2. **Radio.** The same screen in the fork, from `Pmr171Wspr_Decodes`, ▲▼ scrolling, the top strip kept, the status line from `Pmr171Wspr_StatusText`, shown when WSPR is the mode (id 523 mode 7) the way FT8's list shows for FT8.
3. **Panelsim.** Scenes for WSPR with a few decodes and with a full list scrolled; no covered text. Compare each with the mockup's `wspr` view (`node tools/mockup-shot.js`) by eye (Read the PNGs) and fix any text position or wording that differs.
4. If calls remain, covers-4's leftover: compare panelsim's main, linked and FT8 pictures with the mockup's for the same scenes; list each difference in a line; fix only text position or wording differences and list the rest.

## Leave alone

`firmware/wspr/`, the Modes row and the dial in the fork, `tools/swd/`, the store, the keys' bindings, the TX path and PTT. No device, no USB serial port. Scratch files under `$CLAUDE_JOB_DIR/tmp/ws-*`. PNGs are never committed.

## Checks

By-name host tests any time. Panelsim, the mockup render, the ARM build and `make check test` each wait for the build lock in the same command: `flock -w 590 ~/Work/pmr171-open-source/build/merge-check.lock true`, once; if it times out, don't wait again: commit, push, hand back with those listed as not run. Then panelsim `check.py` all scenes pass with no covers and no new fork warning; `node tools/mockup-shot.js` draws every scene with no script error; one ARM build at the end, `tools/build-uhsdr.sh firmware-pmr171-rx`, then `tools/check-pmr171-layout.sh` on its ELF (bank 1 free bytes); `make -s -C firmware check test` once at the end. Each in the foreground with a `timeout` above its length. Commit and push after each item, the fork first.

## Report

`docs/reports/wspr-screen.md`, at most 25 lines: each item with commits and tests (by name, with counts), the columns as built and anything shortened, the scenes and the picture comparison (each difference in a line), free flash bytes, Next. Branches pushed. Hand back at most 5 lines.
