# review-fix-olivia: fix review-olivia-tx's findings in the Olivia sender before its web send box ships

Agent: pmr171-dev, Opus high (fork code that keys the transmitter and runs in the audio interrupt). Call budget 40, hard: about 4 for reading, 10 for item 1, 14 for item 2, 4 for item 3, the last 8 for the build, checks and report. Items in this order; stop an item that grows past its share plus 3 and put it in Next. Written 3 Dec 2026 15:42 UTC by the coordinator. Past about 150k tokens of context with work left: commit, push, write what's left at the end of the report and stop.

## Start

Worktree `/home/user/Work/pmr171-wt/review-fix-olivia`, branch `review-fix-olivia` in main (from `review-olivia-tx`, 7d8c0e19) and the fork (`uhsdr/`, from `olivia-tx`, 83d676fe). Read `docs/reports/review-olivia-tx.md` whole (40 lines: each finding's file, line, failure and fix) and the reviewer's scratch cases `$CLAUDE_JOB_DIR/tmp/ro-olv/ro_test.c` (cases A and B, and the timing loop). Search, don't read whole files: `pmr171_olivia_glue.c` (the lines the findings name), `firmware/olivia/ol_tx.c` (`next_chunk`, `ol_encode_block`), `firmware/olivia/olivia.h`, `firmware/test/test_olivia_glue.c`, `Pmr171Keys_Physical` and `other_tx` in `pmr171_ft8_glue.c`.

## What to do

1. **Findings 1 and 2 (medium, confirmed):** the fixes the report gives, or better ones that keep every stop and BUSY rule it lists as sound. Cases A and B move into `firmware/test/test_olivia_glue.c` (made-up text only) and pass.
2. **Finding 3 (the interrupt's block encode):** encode the next block's symbols in `Pmr171Olivia_Poll` one block ahead (Olivia's blocks last seconds, so the main loop has room), so the interrupt only shapes symbols. A block not ready in time ends the burst cleanly (EOT, TX let go, the drop push), never a silent or stuck key-up: a host test for that. Add a worst-cycles word for the fill (`DWT->CYCCNT`, enabled once at start, reset at each burst start) that the `symbol` SWD row can read (`--sym <name>`), and say its name. Host timing loop again: worst block before and after.
3. **Findings 4-6 (low):** a panel key stops a send as FT8's does; the claim released when `arena_take` fails; Olivia's EOT or drop push kept pending until it's sent. A host case each where it's cheap.

## Leave alone

The protocol and its vectors, `web/` (olivia-tx-2 owns the send box), `firmware/datac/`, `firmware/arq/`, `firmware/cwtext/` beyond finding 6's hook, the receiver's decode path, the store's format, sectors 0, 14 and 15, the serial EEPROM, `tools/swd/`. No device, no `openocd`, no USB serial port, no key-up. Don't touch `STATUS.md` or `docs/status-archive.md`. Scratch files under `$CLAUDE_JOB_DIR/tmp/rfo-*`, never `/tmp`. Stop every run you start before you hand back; a build still waiting for the lock near the end of your budget is stopped, and you say so.

## Checks

Host: `test_olivia_glue` and `test_cwtext_glue` by name, `run-olivia`, `make -s -C firmware check`. Skip `make test`. One `tools/build-uhsdr.sh firmware-pmr171` (it waits for the shared lock; never start two), then `tools/check-pmr171-layout.sh build/uhsdr/fw-i40h7-pmr171.elf`: quote its result line, warnings at 37, bank 1 free. Commit and push after each item, in both repositories where both change (`git push -q -u origin review-fix-olivia` the first time in each).

## Report

`docs/reports/review-fix-olivia.md`, at most 20 lines: each finding fixed or not and how, the tests added, the host worst block before and after, the cycle word's name, the build's layout line and bank 1 free, the check counts, Next. Commit it alone. Branch pushed in both repositories. Hand back at most 4 lines.
