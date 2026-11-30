# chanstore-fix-3: chanstore-reread's three fixes and its notes

Job of 30 Nov 2026 (UTC), brief `docs/briefs/chanstore-fix-3.md`. Master `chanstore-fix-3` from 84bf38f, fork `chanstore-fix-3` from 393ba2e1 (tx-move-fix merged). No device runs; no change to which sectors anything erases or writes.

## Items
1. **Finding 1** (fork 3c257760, 9ad05003). One probe, `pmr171_fw_read_n` in `uhsdr_flash.c`, for sectors 10-14 (FAULTMASK, BFHFNMIGN, SR2 DBECCERR and CFSR, as before). `pmr171_fw_equals`, `pmr171_fw_blank`, `pmr171_find` and `Flash_PageIsErased` load only through it: an unreadable word equals nothing and is not blank (so the page reads as OTHER, or the slot as used), and `pmr171_find` skips it as a torn slot. Scans take 16 flash words per guard (FAULTMASK held a few microseconds) and redo a flagged chunk word by word: probing every slot alone made the power-loss cases 15 times slower (8 s to over 60 s per case on the host), and would have added up to about 0.5 s to a boot with a full page (estimate). `Pmr171Flash_ChanReadable` keeps its 12-13 range. Tests: `test_flash_store` "unreadable word: page 10's marks at boot" and "the slots' tail at boot" (a 4 KB page with no access; a plain load dies by SIGSEGV): both die by signal 11 on 393ba2e1, pass now.
2. **Finding 2** (fork 3c257760). `Pmr171Flash_Readable(addr, len)` (read only, sectors 10-14); the glue's `import_ready` probes all of `CALIB_STORE_ADDR`/`CALIB_STORE_SIZE` before `chanimport_valid`. Test: new `test_chan_glue` (the glue built on the host over sectors 12-14 at their address) "import: an unreadable word in sector 14": signal 11 before, passes now.
3. **Finding 3** (master 177304a). `cat_dispatch.c` 0x40: a refused write returns with no reply. `docs/stock-firmware.md` has no stock error form; `cat-trace.md` says the stock drops a bad frame silently (no reply), so the PC times out. Test: `t_channel_refused` now sends 0x40 through `cat_rx`: 0 replies when refused, an echo when stored; fails before (`test_cat.c:339`).
4. **Note 7** (fork 3c257760). `Pmr171Chan_ImportStock` drops the waiting saves only after `import_ready` (probe and `chanimport_valid`). Test: `test_chan_glue` "menu import: waiting saves kept when it won't run": fails before (`n_waiting == 1`).
5. **Note 6** (fork 3c257760). `Pmr171Fault_Reset`: IWDG, then `Pmr171TxProtect_FaultOff`, then the count's guarded reads. Test: new `test_fault` `t_tx_off_first` (event order): `gggtr` before, `t...` now.
6. **Note 9** (fork 3c257760). Brief and code differ: `rom` (`ORIGIN 0x08020000, LENGTH 1152k`) already ends at `0x08140000`, so the linker already refuses an image past it. Added instead `ASSERT(LOADADDR(.data) + SIZEOF(.data) <= 0x08100000)`: the image stays in bank 1, which the glue's comment relies on (a bank-2 erase would stall code fetched there). The image ends at about `0x080B5E70` today.
7. **Note 5** (fork 3c257760). `FAULT_MAX` 99: the count stops there, and `count_get` takes 0-99. Test: `test_fault` `t_count_stops`: from 98, two faults read 99 (before: the second read 0).
8. **Note 10**, checked, no change. Every row of `rfp_tune_rows` (models 0-7) is 100 kHz-2000 MHz, so with the model unset `rfp_tune_limits`' no-match path returns the same range and the first boot's import skips nothing for that reason. What keeps it safe: the rows agree. If a model's row ever narrows, the unset-model import would use the intersection; the model is then needed before `Pmr171Chan_Init`, or the import must use the PMR-171's row.
9. **Note 4**: not done (budget). Left for the next job: three no-init words for CFSR, HFSR and the stacked PC, set in the handlers.

## Checks
Host, `make -C firmware check test` on master 949174c and fork 9ad05003 (run on the tree just before that commit, same content): rc 0, all suites pass, flash store 14/14, fault 2/2, chan glue 2/2. Old code: the new tests run against a tree of fork 393ba2e1 and the old `cat_dispatch.c`: all six fail as above.
Builds through `tools/build-uhsdr.sh` on fork 9ad05003, master 949174c: `firmware-pmr171` rc 0, 37 warnings, flash guard 59 checks 0 failed, layout, eeprom and pins ok (44 of 44); `firmware-pmr171-negtest` rc 0, 37 warnings, the pins negative test ok (5 problems found).

## Notes for the review
- The probe now runs in every config store read (boot, `Flash_ReadVariable`, `Flash_Program`'s blank check and read-back). Device check 5 (BFHFNMIGN ignores the fault) now covers the settings store too: if wrong, every boot locks up.
- The host stubs: `firmware/test/fault_stub/`, `firmware/test/glue_stub/`; the fork sources are copied into `build/` first, so their quoted includes find the stubs. The glue test needs `-Wno-int-to-pointer-cast` (32-bit addresses).

## Next
The coordinator's merge check, then the Opus high read of the fork diff's flash and fault paths; note 4 in a later job.
