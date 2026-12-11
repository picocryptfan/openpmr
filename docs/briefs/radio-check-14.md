# radio-check-14: merge 27 on the radio, receive only

Agent: pmr171-dev, Opus high (device rows and judging what fails). Call budget 35, hard: 5 for reading, 6 for the script, 18 for device rows, 6 for the report. Past about 150k tokens of context with work left: commit, push, write what's left and stop. Never guess (a hard rule since 8 Dec 2026): each result with its evidence; what a row can't show is said to be not known. Written 11 Dec 2026 by the coordinator.

## Why
Merge 27 (master e44b0ebd, fork 4e74f415; ELF `/home/user/Work/pmr171-open-source/build/flash/merge27-4e74f415.elf`) adds: the linked view off by default with its stored meaning swapped (`docs/reports/linked-off.md`), the first link turn answered before any redraw, 11 read-only tables moved to sectors 8-9 (`docs/reports/bank1-room.md`: the scope's Hann windows, waterfall colours, the scope's blank row, the rx and CW panel rows, USB keyboard tables, the DCS list, the WSPR sync vector), and the web app's one mode list (`docs/reports/app-strip.md` § For the radio check). The radio runs linked-off-2's rx image.

## Start
Worktree `/home/user/Work/pmr171-wt/radio-check-14`, branch `radio-check-14` (main only). Read by search: `docs/device-runs.md` § Guards and § Audio muted; `docs/reports/radio-check-13.md` and `docs/reports/linked-off.md` § Radio (reuse their scripts in `/home/user/.claude/jobs/8d7d82b5/tmp/rc11/`, `tmp/lo-radio/` if present, and `tmp/mute/mute.py`); `docs/reports/app-strip.md` item "For the radio check".

## Rows, in one script under `$CLAUDE_JOB_DIR/tmp/rc14/`
1. **Install** the full image: the radio free (no `openocd`, `fuser /dev/ttyACM0` empty); `tools/swd/run.py flash-boot-test <elf> --write` (never sectors 0, 14, 15 or the serial EEPROM); `pmr171_calib_imported` 1; `diag` no problems; `store-check` valid; speaker volume at `ts`+8 read 0 (else `mute.py`).
2. **Linked view**: setting 550 read (0 = never now); link open, 0.3 s, turns 4 4 1 1: moved counts (STATE against `df.tune_new`) and KEY_DONE times; `max_uikeys_ms`. Pass: first KEY_DONE under 30 ms, every count moved.
3. **Tables in 8-9 in use**: on 20 m USB, `diag` twice 30 s apart (audio rate, waterfall lines/s, panel DMA, fallbacks) with the scope and waterfall running; then force a settings save (change one harmless setting over the link and wait for the autosave count to move) and `diag` again: no audio rate drop, no fallback or timeout, the watchdog didn't reset the radio (uptime or boot count). A DCS read: one channel's DCS text over the link if one is stored (else say none).
4. **Mode row** (app-strip's four questions, over the link as the web app sends them): (1) each Mode row value by SET_VALUE on the row: STATE's mode and side after each; (2) FT8, then STATE_SET LSB: where the row goes; (3) a KEY MODE press and release: is a SETTING for the row pushed; (4) not on this radio (host only): say so. Decoders come on with their mode: never pick a mode whose start keys up (none should; say if one tried).
5. **End state**: 3.503 MHz LSB, VFO mode, Hop off, split, RIT and XIT off, "USB control" Allow, the linked view 0 (never), `store-check` valid, `diag`, speaker volume 0 at `ts`+8.

Receive only: never press PTT, long 1-4, TUNE or hold `.`; no CAT 0x00, 0x07, 0x0C, 0x21, 0x50, 0x51 or 0x65; no key-up of any kind; no FT8 CQ or A-CALL send. No flash write but the install; no SWD write at all. No frequency or channel content in anything committed.

## Leave alone
Code, `uhsdr/`, `STATUS.md`, `README.md`, `CHANGELOG.md`, `docs/public/`, `vendor/`, `swd/`. Scratch only under `$CLAUDE_JOB_DIR/tmp/rc14/`.

## Report
`docs/reports/radio-check-14.md`, at most 20 lines: each row pass or fail with its evidence. Commit and push branch `radio-check-14`. Hand back at most 3 lines: the failures first.
