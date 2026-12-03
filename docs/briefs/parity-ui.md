# parity-ui: where our firmware's screen, keys, knob, start-up and saves are slower or worse than the stock's, with numbers

Agent: pmr171-dev, Opus xhigh (a review of what the owner feels on the radio, before another image is flashed). Call budget 36, hard: about 6 for reading, 24 for the review, the last 6 for the report. Written 3 Dec 2026 16:00 UTC by the coordinator. Past about 150k tokens of context with work left: commit, push, write what's left at the end of the report and stop.

## Why

The owner, 3 Dec 2026 about 15:58 UTC, after finding on image AA that menus flash and pages draw top to bottom where the stock didn't: "It would be helpful for you to do a review and catch these sort of things yourself (especially back end stuff I can't visually see) this will save us a lot of time and flashes if you are more thurough". The menu and page draws, the panel's SPI clock and the starting volume are already being fixed by `panel-speed`: leave those out. A sister review (`parity-radio`) covers clocks, the audio path, buses, switching and links.

## Start

Worktree `/home/user/Work/pmr171-wt/parity-ui`, branch `parity-ui` in main (local master c96f35a) and the fork (`uhsdr/`, local `pmr171` 4f130707). Read `docs/stock-firmware.md` §1 and §3 (controls, display, menu settings) and `docs/hardware-reference.md` by section (keys, the encoder, the panel, the flash chip). `tools/stock-ana.sh`'s usage (the stock app from the SWD backup, read only). `tools/panelsim/README.md`. Search, don't read whole files, in the fork and `firmware/`.

## What to look at, each ours against the stock's

For each: our value, the stock's, how it's known (measured, read from code, panelsim or the stock's listing, or a guess, labelled), what the owner would notice, and the fix with its size.

1. **The main loop:** its period, and everything that can block it for more than about 20 ms (flash erase or program in a store save, I2C or SPI waits, `HAL_Delay`, big redraws); the worst pause and what the owner feels during it (a knob that lags, keys missed, audio that stutters).
2. **Keys and the knob:** key scan rate and debounce, key press to action time, long-press time against the stock's, encoder sampling (interrupt or polled), detents per second before steps are lost or lag, acceleration against the stock's.
3. **The screen apart from menus:** the spectrum and waterfall frame rate, the S-meter and frequency display update rates, partial against full redraws on a tuning step, any flash or redraw of unchanged parts (panelsim can count pixels sent per step).
4. **Start-up:** power-on to first screen and to receive audio, ours against the stock's, and what each stage waits on (the heartbeat's stages give ours).
5. **Settings:** every default a fresh store starts with (mode, band, step, filter, AGC, RF gain, squelch, backlight, power, dim timing) against the stock's defaults; how long a save takes and whether the radio stalls during it.
6. **Anything else** the owner would feel as slower, jumpier or less polished than the stock.

Where a number needs the radio, write the SWD read rows that would measure it (`tools/swd/run.py`, existing rows such as `heartbeat`, `symbol` and `watch`; no halt, no write) for the stock and for ours. The coordinator runs them later; you run no device.

## Leave alone

Every source file: this job reads and reports. The menu and page draw path, the panel's SPI clock, the starting volume (`panel-speed`'s). No device, no `openocd`, no USB serial port, no key-up. Don't touch `STATUS.md` or `docs/status-archive.md`. Scratch files under `$CLAUDE_JOB_DIR/tmp/pu-*`, never `/tmp`. Never copy the stock's code or listings into a file in the repository: describe them in our own words. Stop every run you start before you hand back.

## Checks

`make -s -C firmware check` once at the end. No builds and no `merge-check.sh`; panelsim runs only for counting, in your scratch.

## Report

`docs/reports/parity-ui.md`, at most 40 lines: a table ranked worst first (item, ours, stock, how known, what the owner notices, fix and size), then the SWD reads to run, then what was checked and is as good as or better than the stock. Commit it alone. Branch pushed (`git push -q -u origin parity-ui`). Hand back at most 4 lines: the three worst and the count.
