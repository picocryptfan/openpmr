# flash-room-2: room in flash sectors 8-9 and bank 1 for the rest of the Settings app, without sectors 12-13

Agent: pmr171-dev, Opus high (code and tables in the image). Call budget 45, hard: 8 for measuring, 25 for the changes, 12 for the checks and the report. Run times: a build 3-6 min (builds queue on a lock; others may be building), panelsim about 8 min on a busy machine. Run each long one detached and wait in calls of at most 280 s; the waits count in the budget. Written 06 Dec 2026 11:11 UTC by the coordinator. Past about 150k tokens of context with work left: commit, push, write what's left at the end of the report and stop. Never hand back with a run of yours still going: wait for it or stop it by its process group, and give its result.

## Why

The Settings app moves every setting into one table with a help text each (`docs/settings-app.md`). Each group has used about 3 KB of sectors 8-9 (read-only tables, `.bank2_ro`); after Receive, 6,896 B are left there and bank 1 is about 2.6 KB above its 64 KB floor, and five or more groups remain (Modes, Scan, Position and time, System and the rest: about 15 KB). The owner hasn't answered whether sectors 12-13 may hold tables (STATUS item 29); until then the default is to trim. `docs/reports/flash-budget.md` §1-3 and `docs/reports/flash-room.md` (the job that made `.bank2_ro`) are the last surveys (3 Dec): read them first, it may be out of date.

## Start

Worktree `/home/user/Work/pmr171-wt/flash-room-2`, branch `flash-room-2` in both repositories (main 288d95c4, fork f192a583). Build `firmware-pmr171` once and list the biggest objects in sectors 8-9 and in bank 1's read-only data (`arm-none-eabi-nm --size-sort -S`, or `objdump -h` by section), capped to the top 40 each.

## What to do

1. **Find room**, largest for its cost first: tables nothing reads any more (UHSDR menu leftovers, unused fonts or glyph ranges, dead modes' data), duplicates, tables that could be smaller with the same content (narrower types, packing, a simple scheme for repeated text), and anything in bank 1 that could move to sectors 8-9 under its rule (read only from the main loop, no code there). Measure each.
2. **Make the safe ones**: changes that keep behaviour exactly the same (removing what nothing uses, packing, deduplicating), each in its own commit with the bytes it saves and a test or panelsim scene that shows nothing changed. Target: at least 12 KB more free in sectors 8-9, or bank 1 room that lets tables move there, with bank 1 never below 67,764 B free.
3. **List the rest** for the coordinator: what each would save and what it costs or changes (for example shorter help texts, compressing the help texts with a small decoder, a font cut), with your recommendation.

Don't touch `firmware/settings/`'s table or the glue's row setters (two other jobs are changing them), sectors 10-15, the flash guard's window, or the store. The help texts' wording stays.

## Leave alone

`web/`, `tools/swd/`, the store's format and ids, calibration data, the EEPROM, the TX policy. Sectors 0, 14 and 15 and the serial EEPROM: never erased or written, and the flash guard's checks must still pass. No device, no `openocd`, no USB serial port, no key-up. Don't touch `STATUS.md`. Scratch under `$CLAUDE_JOB_DIR/tmp/fr2-*`. Every test, simulator and runner through `tools/capped.sh`.

## Checks

- `tools/build-uhsdr.sh firmware-pmr171`, then `firmware-pmr171-rx`, once each, never two at a time: warnings 37 and 37, no bool order FAIL; `tools/check-pmr171-layout.sh` on each pmr171 ELF, with bank 1 and sectors 8-9 free stated before and after.
- `~/Work/.venv/bin/python -I tools/panelsim/check.py` through `tools/capped.sh`: rc 0, every scene passing, with the count.
- Only the host tests your change touches, by name, through `tools/capped.sh`. The full suite runs in the coordinator's merge check.

Commit and push after each step, in both repositories where both change.

## Report

`docs/reports/flash-room-2.md`, at most 25 lines: the biggest objects (top 10 each, sizes), what you changed with the bytes each saved, sectors 8-9 and bank 1 free before and after, the list for the coordinator with recommendations, the checks with results, Next. Commit it alone, push both branches. Hand back at most 4 lines.
