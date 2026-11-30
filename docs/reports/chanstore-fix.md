# chanstore-fix: the review's fixes to the channel store

Job of 30 Nov 2026, brief `docs/briefs/chanstore-fix.md`. Bases: master 859e3e8, fork 35e71fb0. No device, no flashing, sectors 0/14/15 and the EEPROM untouched.

## Commits
- master: 5079a05 (store, channel manager, memmap, tests), b88a55d (web: error 10 named), a7bcf2f (docs), this report.
- fork `chanstore-fix`: a776f332 (glue, probe, MPU, ECC, fault handler), 0b467472 (the note display only with `PMR171_CAT`: panelsim's main build failed without it).

## Findings, fixes, tests (all tests new; none run against the old code, so "failed before" is not shown)
1. Torn word at boot: `chanstore_flash.readable`, asked before every word read at open; an unreadable header is bad, an unreadable entry skipped, an unreadable word makes its sector dirty. Fork: `Pmr171Flash_ChanReadable` (FAULTMASK + BFHFNMIGN around the 8 loads, then SR2 DBECCERR and CFSR's bus fault bits). MPU region 2: `0x08100000` 1 MB, normal, not cacheable (closes 6). Bank 2's other readers (config store 10-11, the stock block in 14 for the import) read uncached, slower, same bytes. Test `t_probe`: pages made unreadable with `mprotect`, so a read would crash the test. Device: run 1 below.
2. Copy in TX: `append` and `chanstore_rebuild` give `CHS_BUSY` without `may_erase`, nothing programmed. Test `t_tx_copy`.
3. Saves lost silently: `chan_backend.store` returns int; `chan_write_wire`/`chan_write_record` give `CHAN_NOT_STORED` (-2) and drop the cached copy, so the stored record reads back. MEM_SET and CHAN_SET answer OP_ERROR 10 "not stored" (`docs/protocol.md`). CAT 0x40: no stock refusal in the trace (`~/Work/pmr171-ana-2/out`, `docs/stock-firmware.md`), so its answer (the echo) is left. A ninth waiting save is refused. The screen shows "CH NOT SAVED" (also when a queued save fails at flush), shown in RX only, since the display holds the loop 1 s. The web app shows "The radio refused MEM_SET: not stored." Tests `t_not_stored` (memmap), `t_channel_refused` (cat).
4. Wear: a save equal to the stored entry writes nothing (`t_same`). `CHANSTORE_EXT_RESERVE` 32 to 40, the smallest that brings the worst case under 10,000 (`t_wear_ext` checks it).
5. Stale ECC flags: `pmr171_ecc_clear` before every `Flash_Program`, `Flash_Erase` and probe; counted (`Pmr171Flash_EccCount`). Fork glue only.
6. Layout rule (in `docs/hardware-reference.md`): a header with our magic and good CRC but other fields sets `readonly`; prog, erase, put, rebuild and service refuse (`CHS_ERR_LAYOUT` -6, "CH STORE READ ONLY" on screen); the import runs only when neither sector holds our magic (`chanstore_import_ok`). Test `t_layout` (both sectors, a torn magic header, flashing the matching image back loses nothing).
7. Ext accessor: `chan_get_ext`/`chan_set_ext` in channel_manager, through the backend's `load_ext`/`store_ext` to `chanstore_get_ext`/`put_ext`; not queued in TX (refused if it needs a copy). Test in `t_not_stored`.
8. Fault handlers: from the code, a fault looped with the PA bias DAC and expander 2 bits 3-4 as they were and SAI DMA running, so TX stayed keyed (PB1/PA9 are not driven by this image). Now HardFault, MemManage and UsageFault call `Pmr171Fault_Reset`: IWDG1 started first, `Pmr171TxProtect_FaultOff` (PaOff's order: bias 0, TX path, exp 2 bit 3, bit 4; bit-banged I2C), count, `NVIC_SystemReset`. Count: 3 words at DTCM `0x2001FF00` (magic, n, ~n), read with bus faults ignored; 15 s in the main loop clears it. After 3 in a row the store is not opened ("CH STORE CLOSED"); a power-off clears it. Device: run 4.
9. Glue comment and `docs/hardware-reference.md` corrected (nothing linked in bank 2). Import skips records with a frequency outside the tune limits or a CAT mode past DMR, counted (`Pmr171Chan_ImportSkipped`). Test `t_import_range`.

## Wear (test, one channel edited 20,000 times)
| In use | Edits per erase | Erases per sector, 10 years at 50 a day |
|---|---|---|
| 1000 channels | 23 | 3962 |
| 1000 channels, 55 exts (the most reserve 40 allows) | 10 | 9121 |
Reserve 96 would give 23 and about 3,970, with 7 exts at most: the coordinator's choice.

## Checks (master a7bcf2f, fork 0b467472 unless named)
- `make -C firmware check test`: every suite ok, chanstore 0 failed (run on 5079a05's files). hamlib exit 0. pytest 32 passed. node 25 pass, 0 fail (b88a55d). panelsim 5/5 scenes, 0 new warnings (0b467472).
- Builds (started on a776f332; the 0b467472 change compiled in or not, the same code with `PMR171_CAT`): firmware-pmr171 rc 0, 38 warnings, layout and EEPROM checks ok; base count not compared, new warnings not read. negtest: 5 pin problems found. boot: 4 warnings, pins ok. both: bootloader 5 warnings; its firmware build was still running at hand-back (runner pid 3213795, log `../chanstore-fix-logs/b-both-1.log`).
- Not done: `tools/pinmap/check.py` (needs arguments I did not trace), the full pin check line of firmware-pmr171, flash and RAM growth (not measured).

## Chip facts still unchecked (no ST documents)
A double ECC error gives a bus fault and BFHFNMIGN suppresses it; CFSR records an ignored fault; DTCM keeps its contents over a system reset and holds no valid ECC at power-on; a system reset stops the IWDG (else every boot after a fault resets at 0.5 s); IWDG1's reset timeout is about 0.5 s; the review's list (10,000 cycles, read while writing the other bank, erase times).

## Device runs (each needs the owner's OK: it writes flash)
1. Stop a sector-13 erase mid-way (SWD reset in `Pmr171Chan_PowerOff`), boot: the radio comes up, sector 14's checksum unchanged.
2. Time an erase and a copy in RX.
3. Upload all channels twice: the second makes no program.
4. Force a fault in RX (SWD write of an invalid PC): the radio resets, no loop; three at boot open with "CH STORE CLOSED"; a power cycle reopens. Check the IWDG stops after the reset.

## Next
- Coordinator: pin check and warning comparison on firmware-pmr171, the `both` result, sizes; then the xhigh read of the probe, the fault path and the layout rule.
- Not done from the review: the link check that the image ends below `0x08100000` (the `rom` region runs to `0x0813FFFF`); the config store's own probe.
