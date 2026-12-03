# test-record: Beta 1's must-pass rows, each a scripted test with its pass mark

Agent: pmr171-dev, Sonnet (a test record, docs only). Call budget 20, hard: about 8 for reading, 8 for writing, the last 4 for the report. Written 3 Dec 2026 03:21 UTC by the coordinator. Past about 150k tokens of context with work left: commit, push, write what's left at the end of the report and stop.

## Start

Worktree `/home/user/Work/pmr171-wt/test-record`, branch `test-record` (main only). Read by section, never whole files: `docs/release-1-roadmap.md` lines 17-36 (the gate and what Beta 1 holds); `docs/device-runs.md` lines 1-60 (the guards and the row table) and 93-136 (the ROM updater row, the first session's order); `docs/install.md` (all, about 45 lines); `docs/reports/usb-update.md` (search "sector", "PB2", "size"); `docs/reports/tx-protect.md` (the trips and their settings); `docs/coverage.md` (search the rows named below for their status). Search `tools/swd/run.py` for its row names and their arguments.

## What to do

Write `docs/test-record.md`: one row for each test the release needs, in the roadmap's order.

- **Must pass, item 1 (install and the way back):** our image by USB stick, then the stock `FW-NEW.bin` by the same stick, each twice; after each, sectors 0, 14 and 15 and the serial EEPROM read over SWD and compared with the stock backup; our image on a board it doesn't know runs receive only (the board check: the start-up screen's strip says "Unknown board: receive only", the TX policy refuses every key-up).
- **Must pass, item 2 (TX protections):** the TX range's three choices (filters the default), TX lock, region; the filter relays matching the stock's (over SWD, no key-up); power per band at each step; the SWR, temperature, battery and TOT trips each seen to act. Each key-up row says "the owner there, and their OK for this key-up", at the lowest power first, into a dummy load.
- **Ships as ready, items 3 to 7:** one short row each (receive per band and mode, the noise tools, settings kept after power-off, the tuner, the sweep, the keyer, the web app, CAT, USB audio, the key slots and Keys screen, hopping, FT8/FT4), marked "tried on the radio" or "not yet" from `docs/coverage.md`.

Each row: an id, what it proves, before (the image and settings), the steps (a `tools/swd/run.py` row name with its arguments where one exists, else plain steps for the owner), the pass mark (what is read or seen), who must be there, and a blank result column (date, image, pass or fail). Rows that need a script not yet written say so in a "to build" note. One short section at the top: how a row is run and recorded, and that a fix found on the radio adds a row.

## Leave alone

Every file but `docs/test-record.md` and this job's report. No device, no `openocd`, no USB serial port, no builds. No values from this unit (calibration, IDs, keys). Don't touch `STATUS.md` or `docs/status-archive.md`.

## Checks

None to run: read the finished file once against the roadmap's lines 25-36 and say in the report any item without a row.

## Report

`docs/reports/test-record.md`, at most 10 lines: rows by group (counts), rows that need a script built, anything the roadmap holds that has no row. Commit and push (`git push -u origin test-record`). Hand back at most 4 lines.
