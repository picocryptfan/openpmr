# board-check: how the stock tells the models and boards apart, and receive only on a board ours doesn't know

Agent: pmr171-dev, Opus high (TX safety). Call budget 40, hard: about 5 for reading, 10 for item 1, 8 for item 2, 5 for item 3, 6 for item 4, the last 6 for the checks and the report. Items in priority order; stop an item that grows past its share plus 4 and put it in Next. Written 3 Dec 2026 02:56 UTC by the coordinator. Past about 150k tokens of context with work left: commit, push, write what's left at the end of the report and stop.

## Start

Worktree `/home/user/Work/pmr171-wt/board-check`, branch `board-check` in main and in the fork (`uhsdr/`), from master 10f1be5 and fork 86808687 (local commits not yet on origin; your branch pushes carry them). Read `docs/release-1-roadmap.md` lines 27 and 55; `docs/hardware-reference.md` lines 295-312 (board variant A, the model identity B), 512-522 (`rfp_tune` keyed by model and variant A) and 610-616 (the model name table); `docs/reports/board-chips.md` lines 1-20. Then search, don't read whole files: `firmware/txpolicy/txpolicy.h` (the hardware table, `TXP_REFUSED_FILTER_UNKNOWN`, the key-up check), `firmware/rfpath/` (the model table), the fork's `pmr171_rfpath_glue.h` (`PMR171_RFPATH_MODEL_DEFAULT`, `Pmr171_ModelName`) and where the fork reads variant A at start-up, `tools/stock-ana.sh`'s header.

## Why

Release gate item 1: "On a board it doesn't know (TBR-119, Q900, an unknown variant), our image runs receive only." Today the fork builds the PMR-171 in (`PMR171_RFPATH_MODEL_DEFAULT`), so on another model it would key with the PMR-171's tables. The stock files for all three are `~/Work/pmr171-re/vendor/{PMR-171,Q900,TBR-119}/FW-NEW.bin`; their sizes differ by at most 8 bytes, so they may be one firmware with a different model setting.

## What to do

1. **Trace (static, no device):** compare the three stock files, a byte compare first (where and how much they differ; never commit or quote the bytes), and say what each model's file does differently: the model identity's default (setting 63) or a value built in, variant A's read and the values each expects, any check that refuses to run or to transmit on the wrong board, chips or pins only one model has. Use `tools/stock-ana.sh` on the radio's dump for the PMR-171's code; for the other two files, a `STOCK_ANA_DIR` of your own outside every repository (its header says how). Each finding with how sure; `docs/hardware-reference.md`'s model identity paragraph gets it in our own words.
2. **Board identity in `firmware/`:** a host-tested function that, from what our image can read at start-up (variant A's bits, the chips found at start-up as board-chips lists them, the saved model setting only if item 1 shows it can be trusted), gives the model and variant, or unknown. A table keyed by model id and board variant, holding only the PMR-171's known variants. Tests: each known combination, every other combination unknown, a failed read unknown.
3. **Receive only on unknown:** the TX policy refuses every key-up when the board is unknown, in all three TX range choices and with TX lock off, with a refusal reason of its own (added to the enum; existing values kept). Don't change the other rules. Tests in `test_txpolicy`.
4. **Fork glue:** at start-up the fork sets the board identity from item 2 before any key-up is possible; `rfp_tune`'s and the policy's tables are chosen from it, not from `PMR171_RFPATH_MODEL_DEFAULT`; the boot screen names the model found, or says "Unknown board: receive only". This radio must still come out as PMR-171: say how sure, from item 1 and what the stock reads, since this unit's next start-up is the test.

## Leave alone

The TX path and PTT beyond the policy's new refusal, `firmware/txprotect/`, the store's format, the flash, sectors 0, 14 and 15, the serial EEPROM, `tools/swd/`. No device, no `openocd`, no USB serial port. Commit nothing from `vendor/` or `swd/`, no stock disassembly or byte dumps, no values from this unit. Another job, keys-screen, works in the fork (a Keys screen, the key messages), `web/` and `firmware/oproto/`: add to shared lists (`firmware/Makefile`, the fork's Makefile, `check.py`) so a merge keeps theirs too. Don't touch `STATUS.md` or `docs/status-archive.md`. Scratch files under `$CLAUDE_JOB_DIR/tmp/bc-*`.

## Checks

By-name host tests any time (`test_txpolicy`, your new test, any you touch). The ARM builds, panelsim and `make check test` wait for the build lock in the same command: `flock -w 590 ~/Work/pmr171-open-source/build/merge-check.lock true`, once; if it times out, don't wait again: commit, push, hand back with those listed as not run. `tools/build-uhsdr.sh firmware-pmr171` and `firmware-pmr171-rx`, each with `tools/check-pmr171-layout.sh` on its ELF; panelsim `check.py` (a `timeout` of 590 s) if the boot screen changes, all scenes passing; `make -s -C firmware check test` once at the end. Each in the foreground with a `timeout` above its length. Commit and push after each item, the fork first (`git push -u origin board-check` the first time in each).

## Report

`docs/reports/board-check.md`, at most 25 lines: each trace finding with how sure; how ours identifies the board and its table; the refusal and where it shows; commits and tests (by name, with counts); free flash bytes of the receive image; Next. Branches pushed. Hand back at most 4 lines.
