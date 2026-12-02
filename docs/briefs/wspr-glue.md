# wspr-glue: WSPR receive on the radio, its screen, and the decode timed on the M7

Agent: pmr171-dev, Opus high (code on the radio's receive path and the mode arena). Call budget 40, hard: about 6 for reading, 22 for the code and tests, 6 for the checks, the last 6 for the report. Items in priority order; stop an item that grows past 10 calls and put it in Next. Written 2 Dec 2026 18:06 UTC by the coordinator. Past about 150k tokens of context with work left: commit, push, write what's left at the end of the report and stop.

## Start

Worktree `/home/user/Work/pmr171-wt/wspr-glue`, branch `wspr-glue` in main and in the fork (`uhsdr/`). Read `docs/reports/wspr-host.md` and `docs/reports/wspr-host-2.md` (25 lines each). Then learn how FT8 sits in the fork by search, not whole files: `uhsdr/mchf-eclipse/drivers/pmr171/pmr171_ft8_glue.c` (audio feed, arena claim and release, slot timing from `fx_clock`, the decode's place in the main loop), the FT8 entry in the Modes list (`pmr171_modekey_glue.c`), and the FT8 decode-list screen. In `docs/screen-mockup.html`, the `ft8` view (`data-view="ft8"`) and how it draws its list.

## Why

`docs/coverage.md`, weak signal: "WSPR beacon and decode". The host decoder takes 0.5 to 0.8 s a slot on this PC; on the M7 it may take 5 to 16 s, against 6 s between the window's end and the next even minute. That has to be measured on the radio before anything else is built on it.

## What to do

1. **Receive glue**, as FT8's: WSPR in the Modes list (USB, dial 1500 Hz below the band's WSPR frequency, the usual dials as FT8 has them), the receive audio fed to `wspr_rx_feed` at 12 kHz, the arena claimed on entry and released on leaving (FT8 refused while WSPR holds it, as on the host), the slot from `fx_clock`, the decode run where it can't stall the audio or the screen. Host tests where the glue has a host seam, as FT8's does.
2. **Timing:** the decode's time measured with the DWT cycle counter, each slot, kept as last and worst in milliseconds in a RAM struct with a fixed symbol, and shown on the screen's status line ("decode 3.2 s"). Say in the report how a later run reads it over SWD (`diag` or `watch`; don't change `tools/swd/` in this job).
3. **Screen:** a WSPR decode list modelled on FT8's (UTC, SNR, dt, frequency, drift, call, grid, dBm), newest first, scrolling with ▲▼, the top strip kept as on the other mode screens. Add the same view to `docs/screen-mockup.html` (a `wspr` view beside `ft8`, same style), so the mockup and the radio stay in step. Panelsim scene for it, no covered text.
4. If the decode is too slow by its own estimate (the host time times the M7 factor you can justify), say so and list what would cut it (second pass off, fewer candidates, a cycle cap on Fano) as settings; don't build them in this job.

## Leave alone

The beacon's TX and anything that keys (later, through `firmware/txpolicy/`), the store's format, `tools/swd/`, sectors 0, 14, 15 and the serial EEPROM. No device, no USB serial port. Scratch files under `$CLAUDE_JOB_DIR/tmp/wg-*`. PNGs are never committed.

## Checks

By-name host tests any time. Panelsim, the mockup render, the ARM build and `make check test` each wait for the build lock in the same command: `flock -w 590 ~/Work/pmr171-open-source/build/merge-check.lock true`, once; if it times out, don't wait again: commit, push, hand back with those listed as not run. Then panelsim `check.py` all scenes pass with no covers and no new fork warning; `node tools/mockup-shot.js` draws every scene with no script error; one ARM build at the end, `tools/build-uhsdr.sh firmware-pmr171-rx`, then `tools/check-pmr171-layout.sh` on its ELF (bank 1 free bytes); `make -s -C firmware check test` once at the end. Each in the foreground with a `timeout` above its length. Commit and push after each item, the fork first.

## Report

`docs/reports/wspr-glue.md`, at most 25 lines: each item with commits and tests (by name, with counts), arena bytes, free flash bytes, the timing struct's symbol and how to read it, the screen against the mockup, the device run that settles the timing (30 m WSPR, 10.1387 MHz dial, a few slots, the timing read), Next (the beacon's TX through the TX check, the web app, any speed-ups). Branches pushed. Hand back at most 5 lines.
