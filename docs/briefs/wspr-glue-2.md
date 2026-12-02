# wspr-glue-2: WSPR's decode slices made short, its Modes row and dial, and an SWD read of its timing

Agent: pmr171-dev, Opus high (code on the radio's main loop, the keys and the SWD runner). Call budget 40, hard: about 5 for reading, 22 for the code and tests, 7 for the checks, the last 6 for the report. Items in priority order; stop an item that grows past 10 calls and put it in Next. Written 2 Dec 2026 20:52 UTC by the coordinator. Past about 150k tokens of context with work left: commit, push, write what's left at the end of the report and stop.

## Start

Worktree `/home/user/Work/pmr171-wt/wspr-glue-2`, branch `wspr-glue-2` in main and in the fork (`uhsdr/`), both from wspr-glue's tips (main 2cae591, fork e73b3a21). Read `docs/reports/wspr-glue.md` (19 lines). Then search, don't read whole files: `firmware/wspr/` for `wspr_rx_step` and its slice kinds, the fork's `pmr171_wspr_glue.c`, FT8's row in the Modes list and its settings panel (`pmr171_modekey_glue.c`, the uikeys bit list, `UK_MODES`), and `diag_symbol` in `tools/swd/run.py`.

Another job, wspr-screen, works at the same time from the same base on the WSPR list screen, `docs/screen-mockup.html` and the panelsim scenes for that screen. Leave those to it, and keep your fork changes out of the screen drawing code so the two branches merge cleanly.

## Why

`docs/coverage.md`, weak signal: "WSPR beacon and decode". The decode's longest slice took 66 ms on the host, perhaps 1.3 s on the M7, so the keys and the screen would freeze that long after each slot. The device run that times the decode needs WSPR reachable from the Modes list with its dial set, and its timing read over SWD.

## What to do

1. **Short slices.** Split the decode so the longest slice on the host is 3 ms or less (about 60 ms on the M7 by wspr-glue's factor of 20), with the same hits whole and sliced. The coarse spectrogram (the direct 512-point sums) is likely the longest: do a set number of columns per slice, or take it from the peak stage's FFT bins if that is cheaper and gives the same hits. If one candidate's Fano decode passes 3 ms, cap its cycles per slice and resume in the next. Tests: the whole-against-sliced test keeps passing; add a bound on each slice's work in counts (columns, Fano cycles), not in time. Report the host's longest slice and the whole decode's time, before and after.
2. **Modes row and dial.** `UK_MD_WSPR` in the Modes list after FT8 (`UK_MODES` 10 to 11), with ▶ to a settings panel like FT8's (FT8's rows where they apply), and test_uikeys' counts updated. Entering WSPR sets USB and the dial to the band's WSPR dial frequency from a table keyed by band; bands without one leave the dial alone. WSJT-X's defaults, in kHz: 2200 m 136.000, 630 m 474.200, 160 m 1836.600, 80 m 3568.600, 60 m 5287.200, 40 m 7038.600, 30 m 10138.700, 20 m 14095.600, 17 m 18104.600, 15 m 21094.600, 12 m 24924.600, 10 m 28124.600, 6 m 50293.000, 2 m 144489.000. Only the bands the radio's band list has. Host tests where the glue has a host seam.
3. **SWD read of the timing.** A read-only way in `tools/swd/run.py` to read a named symbol from the running image (an option on `diag`, or a row of its own), the address and size taken from the ELF, `pmr171_wspr_time` printed field by field, and the record saved like the other rows'. No halt, no write, no reset. Its `--dry-run` output checked, and a row in `docs/device-runs.md`.
4. If calls remain: the arena's high-water after item 1 and the decode's static RAM.

## Leave alone

The WSPR list screen, `docs/screen-mockup.html` and the panelsim scenes for the WSPR screen (wspr-screen's). The beacon's TX and anything that keys, the store's format, sectors 0, 14, 15 and the serial EEPROM. No device, no USB serial port. Scratch files under `$CLAUDE_JOB_DIR/tmp/wg2-*`. PNGs are never committed.

## Checks

By-name host tests any time (`test_wspr`, `test_uikeys` and anything you touch). Panelsim, the ARM build and `make check test` each wait for the build lock in the same command: `flock -w 590 ~/Work/pmr171-open-source/build/merge-check.lock true`, once; if it times out, don't wait again: commit, push, hand back with those listed as not run. Then panelsim `check.py` all scenes pass with no covers and no new fork warning (the Modes list now has 11 rows); one ARM build at the end, `tools/build-uhsdr.sh firmware-pmr171-rx`, then `tools/check-pmr171-layout.sh` on its ELF (bank 1 free bytes); `make -s -C firmware check test` once at the end. Each in the foreground with a `timeout` above its length. Commit and push after each item, the fork first.

## Report

`docs/reports/wspr-glue-2.md`, at most 25 lines: each item with commits and tests (by name, with counts), the longest slice and the whole decode on the host before and after, the dial table as built, arena bytes, free flash bytes, how to read `pmr171_wspr_time` with the new option, the device run that settles the timing (30 m, a few slots, the read), Next. Branches pushed. Hand back at most 5 lines.
