# board-model: receive only when the stock's saved model names another radio (Waiting on me 24's default)

Agent: pmr171-dev, Opus high (TX safety). Call budget 34, hard: about 5 for reading, 9 for item 1, 7 for item 2, 7 for item 3, the last 6 for the checks and the report. Items in priority order; stop an item that grows past its share plus 4 and put it in Next. Written 3 Dec 2026 04:12 UTC by the coordinator. Past about 150k tokens of context with work left: commit, push, write what's left at the end of the report and stop.

## Start

Worktree `/home/user/Work/pmr171-wt/board-model`, branch `board-model` in main (1ade52f) and in the fork (`uhsdr/`, 593d6a96). Read `docs/reports/board-check.md` (all, about 33 lines), `STATUS.md` Waiting on me item 24 (search "24. "), `docs/hardware-reference.md` lines 605-640 (the model name table, setting 63). Search, don't read whole files: `docs/reports/calib-format.md` (where the settings sit in the stock's config store), `firmware/rfpath/rfp_board.h` and its test, `firmware/eepromcal/`, the fork's `pmr171_eepromcal_glue.c` (`Pmr171EepromCal_Import`, how it reads the serial EEPROM and when it runs), where the fork sets `pmr171_board` at start-up.

## Why

Item 24: a TBR-119 or Q900 built like a PMR-171 reads as one today. The stock knows the model only from setting 63 as saved on the unit. The default the owner was given: also read that saved setting, and run receive only when it names another model. Its weakness: the menu and CAT 0x67 change it, so it proves nothing about the board; a PMR-171 set to another model goes receive only, which is safe.

## What to do

1. **The saved model, read only:** where setting 63 sits in the stock's config store on the serial EEPROM, and its value for each model (from the model name table). A host-tested function in `firmware/` that, from the store bytes our import already reads, gives the saved model id or "not readable" (a bad header, an out-of-range value, a failed read). Tests: each model, every out-of-range value, a bad header, a failed read.
2. **The identity takes it:** the board identity is unknown when the saved model is a known model other than the PMR-171, whatever variant A and the chips say; not readable or PMR-171 leaves today's rules. Tests in the identity's test and one in `test_txpolicy` (refused, `TXP_REFUSED_BOARD_UNKNOWN`).
3. **Fork glue:** the saved model reaches the identity at every start-up before any key-up is possible, also on a unit whose calibration import already ran (keep it in our config store at import, or read it again at start-up: choose and say why). Reads only through the existing read path. Say whether this unit reads as PMR-171: check locally against what a run already saved (`eeprom-cache` or `save-poll` output under `~/Work/pmr171-re`), report yes, no or not known, never the value.

## Leave alone

Never write the serial EEPROM or sectors 0, 14 and 15; no new EEPROM writer (the build's eeprom check must still pass). The TX path beyond the identity, `firmware/txprotect/`, the store's format beyond one new setting id if item 3 needs it, `tools/swd/`. No device, no `openocd`, no USB serial port. No values from this unit in commits or the report. Another job, flash-trim, changes the fork's Makefile and CMSIS linking: add to shared lists, don't reorder them. The full image's layout check fails on bank 1's floor until flash-trim lands: report its free bytes, don't fix it. Don't touch `STATUS.md` or `docs/status-archive.md`. Scratch files under `$CLAUDE_JOB_DIR/tmp/bm-*`.

## Checks

By-name host tests any time (the identity's, `test_txpolicy`, `test_txp_glue`, any you touch). At the end, each in the foreground with a `timeout` of 600000: `tools/build-uhsdr.sh firmware-pmr171-rx` and `firmware-pmr171`, each with `tools/check-pmr171-layout.sh` on its ELF; `build-uhsdr.sh` makes one build wait for another job's on its own. No panelsim unless the start-up screen changes. Commit and push after each item, the fork first (`git push -u origin board-model` the first time in each).

## Report

`docs/reports/board-model.md`, at most 20 lines: where setting 63 sits and how sure, the function and its tests (by name, with counts), when the fork reads it and why, whether this unit reads as PMR-171 (yes, no, not known), free flash bytes of both images, Next. Branches pushed. Hand back at most 4 lines.
