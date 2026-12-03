# board-check: report

Brief `docs/briefs/board-check.md`. Branch `board-check` in main (from 10f1be5) and in the fork (from 86808687). Static only: no device, no openocd.

## Trace (the three stock files, Guohetec's V3.7.6 `FW-NEW.bin`)
- One firmware. PMR-171 and TBR-119: same size, 12 bytes differ: build time, the model name in the USB product string and the USB audio interface name, one byte of the USB device descriptor's id. Sure (every difference placed).
- Q900: 8 bytes shorter (its shorter name). Before the USB strings every differing word is an address moved by 4 or 8; after them the file lines up 8 bytes along. Sure for the code; the 3462 data differences after the strings not each checked (likely the same moves).
- So no per-model default for setting 63, variant A read or mapping, refusal to run or transmit, or code for a chip one model lacks. Sure. The stock knows the model only from setting 63 as saved, which its menu and CAT 0x67 change: not proof of the board, so this job didn't read it; board-model does since (`docs/reports/board-model.md`).
- The vendor PMR-171 file is not the build on our unit (the dump differs throughout).
- Written up in `docs/hardware-reference.md`, model identity section.

## Ours
- `firmware/rfpath/rfp_board`: from variant A's read (status and value) and `expander_start`'s failed mask; table keyed by model id and A, one row: PMR-171 (6), A 2, all eight expanders. Exactly one match: known; anything else, a failed or refused read, unknown.
- `txp_check_tx_board`: an unknown board refuses every key-up with `TXP_REFUSED_BOARD_UNKNOWN` ("Unknown board", after `TXP_REFUSED_RX_ONLY`; others unchanged), before any other rule, in all three TX ranges, TX lock off. The web's `TX_CHECKS` gains "unknown board: receive only".
- Fork: `Pmr171Expander_Init` identifies the board right after `expander_start` (A read up to three times); `pmr171_board` is unknown until then, so no key-up passes before it. The TX policy glue, `Pmr171Tune_Limits` (model and A) and the band path's fallback model use it, not `PMR171_RFPATH_MODEL_DEFAULT`. The start-up view's strip names the board, or "Unknown board: receive only" in amber.
- This unit: comes out PMR-171 if it reads A 2 (two stock-ram records say so: sure) and all eight expanders answer (the device records watch that mask as a problem field: likely). Either failing leaves it receive only and says so on screen, the safe side.

## Commits
- Main: a2f03c1 (board identity, refusal, tests, web list), 64f0495 (hardware reference), 84062ad (panelsim builds rfp_board), this report.
- Fork: 096fe1f2 (glue).

## Tests (on main 84062ad, fork 096fe1f2)
- test_board passed; test_txpolicy passed (with `t_board_unknown`); test_tune passed; web oproto.test.js 10 of 10.
- On fork 096fe1f2: firmware-pmr171 and firmware-pmr171-rx FAILED (expander glue lacked the rfpath and rfp_board includes; bool order check 1 of 123 failing for the same file); panelsim FAILED (a panelsim compile lacks firmware/rfpath for the rfpath glue header). Free flash of the receive image: not measured.
- Fix in fork 972f4888 and main main 62c3388 (the header forward-declares the board; each reader includes rfp_board.h): NOT built or run yet.
- make check test on main 84062ad with fork 096fe1f2: FAILED at the link of build/test_txp_glue (the glue now needs `pmr171_board` and `rfp_board_known`: the rule needs $(BRD) and the test a `pmr171_board` definition); the tests after it not run.

## Next
- First: fix the test_txp_glue link (add $(BRD) to its Makefile rule, define `pmr171_board` in its test, known for the existing cases, plus a case with it unknown), then rerun on the fix commits, in this order: `tools/build-uhsdr.sh firmware-pmr171`, `firmware-pmr171-rx` (with their layout checks), panelsim `check.py`, `make -s -C firmware check test`; record the receive image's free flash.
- The boot test image's screen (`pmr171_boot_screen.h`) still names `PMR171_RFPATH_MODEL_DEFAULT`; it reads no expanders, so it can't identify the board: the coordinator's call.
- TBR-119 and Q900 boards: if they read A 2 with all eight expanders, ours can't tell them from a PMR-171 (the stock can't either). Telling them apart needs a hardware difference found on a real board.
- `pmr171_mainview_glue.c` and the `RX Filter Model` setting's default still use `PMR171_RFPATH_MODEL_DEFAULT` (layout and receive filter choice, not TX).
- The next start-up of this unit is the check: the strip should say PMR-171.
