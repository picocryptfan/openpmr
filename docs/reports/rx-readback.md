# rx-readback: the store's read-back after a program that landed

Job of 1 Dec 2026, branch `rx-readback` in both repositories (main base 0c56eea, fork base 3d8b92de).

## The cause (not settled from the code)

- Ruled out: the D-cache. `MPU_Config` region 2 (`basesw/ovi40-h7/Src/main.c` 390-405) maps 0x08100000, 1 MB, TEX 1 C 0 B 0: normal, not cacheable, and `PMR171_BOARD` is a global `-D` (`Makefile` 266), so main.c sees it. The compare's buffers: `pmr171_fw_equals` compares the flash with the caller's words (`pmr171_mark_receive`, in bank 1); the HAL programs a copy of the same words. Neither can differ.
- Left: the first read after the program comes back flagged (DBECCERR or a bus fault status bit) or not yet the new word. The SWD read after shows the word right, so whatever it is passed by then. The code can't tell which; nothing in image K kept it (`pmr171_flash_fail(READBACK, where, 0, 0)` stored no detail).

## Items

1. Fix (fork 819a1be5): `pmr171_readback` reads a bad read-back again once bank 2 is idle, up to 4 reads; a word that never reads right still fails (step 8). Host cases "read-back: a flagged first read, passed on a re-read" (the stub flags the first guarded read after a program with DBECCERR) and "image K's state at the next boot" fail on the old behaviour (one read: lines 624, 653) and pass now.
2. Evidence (fork 819a1be5, main f5b689a): `pmr171_store_state[2]` for step 8 adds bit 22 unreadable, bits 23-25 the first word that differs, bits 26-29 reads made, bit 30 passed on a re-read (kept only over no failure); `[3]` the value read, or SR2's ECC bits and CFSR's bus fault bits (8-15). `pmr171_fw_read_n` keeps why a read was unreadable. `diag`'s `store_fail_line` decodes it (`store note ... passed on read N` or `store failure ... differs after 4 reads`); old images decode as before. Host case "read-back: a word landed wrong" and two `test_run.py` asserts.
3. Sector 12 at boot: `Pmr171Chan_Init` opens the channel store on blank sectors, no magic, so it imports the stock channels (`chanstore_rebuild` into sector 12, entries from flash word 1, 0x08180020; the header at word 0 goes last). The first entry's read-back failed (step 8, word 8193), the rebuild stopped, `commit` marked sector 12 dirty and `chanstore_service` at boot erased it. So sector 12 reads blank because it was erased after; whether the word had landed can't be told now (SR2's leftover EOP fits an erase last: a guess, the HAL's erase path not read). No loop: the rebuild stops at the first error, one import and at most one erase per boot. Change (main f5b689a): `chanstore.c`'s `erase` skips a sector that reads blank, so a failed copy that landed nothing costs no erase. Test `t_failed_copy` (test_chanstore) fails on the old code and passes now.
4. Host case "image K's state at the next boot": sector 10 only the receive mark, the rest and sector 12 blank, every program's first read flagged: Flash_Init 0, page 0 valid, no erase, sectors 12-13 readable and a channel program lands, a second start erases nothing. It runs the flash side of the channel store; `chanstore_open` itself is covered by `t_failed_copy`'s reopen.
5. Plan: `docs/device-runs.md`, "Plan: the store's read-back (rx-readback)".

## Warnings

- The re-read hides a transient fault from the store's result; the note in `pmr171_store_state` keeps it visible to `diag`. If the next run shows a note, the cause is a first read that comes back flagged or stale, and its bits say which.
- While a read-back keeps failing on a word that landed, the channel import still costs one erase of sector 12 per boot.
- Docs out of date: none known.

## Checks

- `tools/job-checks.sh` on main f5b689a with fork 819a1be5: started 19:57Z, pid 3130070 (log `build/job-checks.txt`, `build/jc-*.log`), still running at hand-back (host make not finished; firmware build behind it). Host so far: chanstore ok, the other suites' lines 0 failed.
- Run by hand on the same code before its commit: flash store 25/25, chanstore ok, `test_run.py -k store` 38 passed. Firmware build, warnings, layout, EEPROM, pin, bool-order and panelsim: not seen.

## Next

Run the plan after the owner's OK to flash; read the `store` lines.
