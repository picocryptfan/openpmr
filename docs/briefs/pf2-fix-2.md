# pf2-fix-2: the store's host test runs again, the one-pass save is host-tested, and the protocol poll's per-call work

Agent: pmr171-dev, Opus high (the settings store's read path on the owner's radio). Call budget 40, hard: about 4 for reading, 10 for item 1, 12 for item 2, 6 for item 3, the last 8 for the builds, checks and report. Items in this order; stop an item that grows past its share plus 3 and put it in Next. Written 3 Dec 2026 18:20 UTC by the coordinator. Past about 150k tokens of context with work left: commit, push, write what's left at the end of the report and stop.

## Start

Worktree `/home/user/Work/pmr171-wt/parity-fix-2`, branch `parity-fix-2` in main (271b850b) and the fork (`uhsdr/`, 3b980c24); you carry on from pf2-fix. Read `docs/reports/pf2-fix.md` whole (19 lines). Search, don't read whole files: `pmr171_tab_get`, `pmr171_tab_reads`, `pmr171_find`, `pmr171_flash_ready`, `pmr171_fw_read_n` in the fork; `firmware/test/test_flash_store.c`, `firmware/test/flash_stub/` and the `test_flash_store` rule in `firmware/Makefile`; `Pmr171Oproto_Poll` and `Pmr171Cat_ServiceMid`.

## What to do

1. **`test_flash_store` passes again.** It passes on master and is part of `make -C firmware test`, which the merge check runs, so parity-fix-2 can't merge until it does. Since parity-fix-2 it runs over 100 s with no output.
   - Find the loop. Run it under gdb with a cap and stop it to get a backtrace, for example `timeout -s INT 20 gdb -q -batch -ex run -ex bt firmware/build/test_flash_store`.
   - If the code waits on a flash status bit the stub never sets, ask whether real hardware could wait forever there too. Every wait on a flash register needs a cap with a result the caller handles. A missing cap is a bug in the code; a missing register is a fix in the stub. Say which it was.
2. **A host test for the one-pass table** (pf2-fix item 2). Keep a plain reference in the test: one scan per look-up, the last good copy wins, torn and unreadable slots skipped, as the old `pmr171_find` did. Compare it with `Flash_ReadVariable` through the table for every virtual address 0-1023, on page images that are:
   - empty, mid, near full and full;
   - holding torn slots;
   - taken just after a transfer;
   - read after a program or erase (the stale mark), and after the page shrinks.
   A save must write the same words as before. Count slot reads per save (empty, mid, near full) from `pmr171_tab_reads`, and give the counts.
3. **`Pmr171Oproto_Poll` runs 3 times a pass now.** List everything it does per call that should happen per ms or per pass: timeouts, counters, retries, rate limits. Fix what's wrong, with a host test where `test_oproto` reaches it. Say each one, even when it's fine.
4. Only with calls left: the autosave skips only when the free slots are fewer than the values that changed, plus a margin. Counting them is cheap with the table now. Say the margin.

## Leave alone

The store's format, its virtual addresses and `Flash_UpdateVariable`'s writes. Sectors 0, 14 and 15 and the serial EEPROM: never erased or written, and the flash guard's checks must still pass. `firmware/uiapps/`, the panel draw path, `tools/panelsim/`, the expander's band select, the protocol's vectors, `web/`, `tools/swd/`. No device, no `openocd`, no USB serial port, no key-up. Don't touch `STATUS.md` or `docs/status-archive.md`. Scratch under `$CLAUDE_JOB_DIR/tmp/p4-*`, never `/tmp`. Stop every run you start, gdb and the tests included, by its session or process group, and check it's gone.

## Checks

These are the merge check's checks this branch reaches; all must pass before you report:
- `make -s -C firmware check test`: rc 0, with the names of any failing; `test_flash_store`, `test_chanstore` and `test_oproto` by name;
- `timeout 600 make -s -C firmware hamlib` if item 3 changed code: rc 0;
- the flash guard's checks;
- `tools/build-uhsdr.sh firmware-pmr171`, then `firmware-pmr171-rx`, then `both`, once each. Warnings 37, 37 and 38. It waits for the shared lock; a merge check may hold it until about 18:35 UTC. Never start two;
- `tools/check-pmr171-layout.sh` on each pmr171 ELF: quote the result lines and bank 1 free.

Commit and push after each item, in both repositories where both change.

## Report

`docs/reports/pf2-fix-2.md`, at most 25 lines:
- item 1's loop: where, why, code bug or stub, and the fix;
- item 2's cases and the slot-read counts;
- item 3, each per-call item and its verdict;
- item 4 if done;
- tests, layout lines, bank 1 free and warnings;
- Next.

Commit it alone. Push the branch in both repositories. Hand back at most 4 lines.
