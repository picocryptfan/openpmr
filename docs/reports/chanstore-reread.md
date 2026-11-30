# chanstore-reread: an independent read of the channel store's fixes before the first flash

Job of 30 Nov 2026 (UTC), brief `docs/briefs/chanstore-reread.md`. Read only, on master 4f095ef (chanstore-fix-2 merged at ca4432c) and fork 0a8aab2b: fix 2 included, so the fork range read is `35e71fb0...0a8aab2b`, not the brief's `...eac281ac`. No device, no flash, no build; the size is from the merge check's ELF.

## Verdict: go for the first flash, on four conditions
Nothing found blocks it. Every erase and program stays in sectors 10-13, and the store's own in 12-13 (below). Findings 1 and 2 are the review's finding 1 left outside the probe's range: recovery then needs SWD, which the first flash has.
- a. The owner's rules: SWD on `P6`, the restore from the stock backup tested first, the owner there.
- b. Device check 1 reads `IWDG1_SW` = 1. If 0 (hardware watchdog), no-go: this image never refreshes the IWDG, so it resets about every 0.5 s from power-on.
- c. Device check 2: sectors 10-15 read by SWD equal the dump, with no read error (no unreadable word in the config store or the import's source).
- d. Battery charged, no power-off for the first minute: the first boot formats the config store (10-11) and imports into 12.

## Findings
1. **Fix soon.** The config store's reads are not probed: `uhsdr_flash.c:232` `pmr171_fw_equals` and `:245` `pmr171_fw_blank`, used by `pmr171_page_state` (`:379`) at every boot, are plain loads of 10-11. A word torn by a power cut during a format or transfer faults at every boot; the fault count closes only the channel store, so the radio resets for good until SWD. Fix: the probe for `0x08140000`-`0x08180000` too (`Pmr171Flash_ChanReadable`, `:307`, takes 12-13 only).
2. **Fix soon.** The import's source is not probed: `pmr171_chan_glue.c:82` hands sector 14 to `chanimport_valid` (`calib_parse`) and `chanimport_src` as plain loads. A double ECC word there (a stock save cut by a power loss) faults the import: three resets, then "CH STORE CLOSED" at every power-on (a power-off clears the count, and the import runs again), so no channel can ever be saved. Fix: probe the block's flash words (read only) before `calib_parse`; an unreadable one means no block. Condition c covers this unit.
3. **Fix soon.** CAT 0x40 answers a refused save as done: `cat_dispatch.c:312` drops `chan_write`'s result and echoes (left by choice in chanstore-fix, item 3). A PC channel upload loses a refused channel with only the RX-only "CH NOT SAVED" note. `t_channel_refused` (`test_cat.c:329`) checks `chan_write_wire`, not the 0x40 answer. The coordinator's choice: no echo on a refusal (the PC times out), or as now.
4. **Note.** No trace of a fault: `guarded_read` (`pmr171_fault.c:32`) clears CFSR's bus fault bits, and nothing keeps CFSR, HFSR or the stacked PC, so three faulting boots leave SWD nothing to read. Three more no-init words would.
5. **Note.** `pmr171_fault.c:40`: a count of 100 reads as 0, so a boot that keeps faulting elsewhere reopens the store on the 100th reset. Harmless while the store isn't the cause.
6. **Note.** Order: TX off (`pmr171_fault.c:56`) comes after the count's guarded reads; any non-bus fault there locks up with TX as it was until the IWDG (0.5 s). TX off first costs nothing. The expanders are outside the MCU: if TX off doesn't finish, expander 2 bits 3-4 stay set through the reset until our init writes them.
7. **Note.** `pmr171_chan_glue.c:116`: the menu import drops the waiting saves before it knows it will run; if `chanimport_valid` refuses, they go with no note. Rare: saves wait only in TX and until the next poll.
8. **Note.** Fix 2's `__NOP()` loop is compiled out (unreachable after a noreturn call); the ELF's `NVIC_SystemReset` has its own `nop; b` loop at `0x0802FE26`, so the result is the same.
9. **Note.** `rom` (`arm-gcc-link_h7_pmr171.ld:7`, 1152k) runs to `0x0813FFFF`, bank 2's sectors 8-9, and nothing stops the image there. Today it ends at `0x080B5E70`, 296 KB below `0x08100000`.
10. **Note.** The first boot's import limits: `pmr171_rfpath_model` starts unset (`radio_management.c:1238`; set from the menu, `ui_menu.c:2582`, in what I read), and `Pmr171Tune_Limits` ignores `rfp_tune_limits`'s result. Its no-match path starts from the intersection of every model's rows (`rfp_tune.c:26-31`; the rest not read: a guess), so channels this radio covers but another model doesn't may be skipped. After the first boot, read `import_skipped` (`pmr171_chan_glue.c`) by SWD.

## Checked and sound, from the code
- Never-write: `chanstore.c:49` `prog` (read only refused, sector 12 or 13, word < 4096) -> `g_prog` (`0x08000000` + sector x 128 KB + offset) -> `Pmr171Flash_ChanProgram` (`uhsdr_flash.c:287`, `0x08180000`-`0x081C0000`, 32 bytes) -> `Flash_Program` (`:259`: aligned, the guard's sectors 10-13, blank first, read back). `chanstore.c:58` `erase` -> `g_erase` -> `Pmr171Flash_ChanErase` (`:335`, 12 or 13) -> `Flash_Erase` (`:142`: refused with banks swapped, guard 10-13, bank 2 sector 4 or 5). Config store: `Flash_Program` at `:460, 484, 492, 495, 543, 558, 616`, all at page 10 or 11 addresses; erase `:352`, `PAGE0_ID`/`PAGE1_ID` 10 and 11. The upstream writers (`:632`-`:1209`) build only without `PMR171_BOARD`. The import, the fault path and the layout rule write nothing else; nothing calls the serial EEPROM.
- Probe (`:307`): FAULTMASK on, ECC flags cleared, CFSR bus bits cleared, BFHFNMIGN on, DSB/ISB, the 8 loads, DSB, BFHFNMIGN off, DSB/ISB, then SR2 DBECCERR or CFSR's bus bits mean unreadable, both cleared, FAULTMASK off. Run at open on every word of both sectors (`sector_blank`, `scan_active`); later reads are of probed or just read-back words. A half-written word: a double error is caught, a miscorrected one fails the header CRC (`chanstore.c:106`) or the entry's.
- MPU: region 2, `0x08100000` 1 MB (exactly bank 2, aligned), TEX 1 C 0 B 0; the highest region (0 is FMC, 1 SRAM1), set at `main.c:115` before the caches (`:119`, `:123`), so no bank-2 line is ever allocated; program and erase also invalidate by address.
- `0x2001FF00`: the image links `rom`, `ram` (AXI, stack top `0x2407FFF8`) and `sram1`; objdump shows no section in DTCM; startup zeroes `.bss` in `ram`. The stock bootloader's initial SP is `0x2407FFF8` (the dump's word 0); its data in DTCM is unknown (device check 3).
- Three faults: `Pmr171Chan_Init` returns before `chanstore_open`; no flash access, loads give nothing, saves refused with the note; the boot goes on to RX. `Pmr171Fault_BootDone` (glue `:191`, 15 s) keeps a count of 3 or more.
- Layout and import: kind 2 (`chanstore.c:110`) sets read only, and `prog`, `erase`, `append`, `rebuild`, `service` refuse; our magic with a bad CRC still blocks the import (`:105`, `:183`). A record outside the tune limits or past DMR is skipped and counted; other bytes are imported as they are (review 9).
- Saves: MEM_SET gives OP_ERROR 10 (`memmap.c:110, 290`); a ninth waiting channel refused (`wait_save`); an identical save writes nothing (`append`'s compare); "CH NOT SAVED" in RX (`ui_driver.c:7439`).
- Wear: 1000 channels and 55 exts are 4,056 live words, 40 free, 10 edits per copy; 182,500 edits / 10 / 2 sectors = 9,125 (9,131 with 365.25-day years). The test's 9,121 counts from its first copy. 8.8 % under 10,000 cycles, itself unchecked.

## Tests on the old code (master 859e3e8)
The new `test_chanstore.c` does not compile there (16 errors). Run instead with the new headers, the old `chanstore.c` and `chanimport.c`, a shim with the old behaviour (`import_ok` = blank, `readonly` = false), one test per process: the 6 old tests pass; `t_probe` segfaults (reads the protected page); `t_tx_copy` 2 checks fail, `t_same` 3, `t_layout` 8, `t_import_range` 1; `t_wear_ext` fails (`:444`) with the old reserve 32 (it passes with 40 on the old code, as it must). All 6 new tests fail before; on 4f095ef all 12 pass. Not run on the old code: `t_not_stored`, `t_channel_refused`, the two new flash store cases.

## Size
`build/uhsdr/fw-i40h7-pmr171.elf` of the merge check (its log names no commit; 37 warnings): text 610,692, data 3,308, bss 122,896.

## Chip facts: if wrong, and the cheapest check
- A double ECC read gives a bus fault: if not, SR2's flag still marks it and the CRCs catch the rest. RM0433 only.
- BFHFNMIGN ignores it: if not, the probe's load faults at priority -1, a lockup with no IWDG: the radio hangs at every boot until SWD. The worst of the set. Check 5.
- CFSR records an ignored fault: if not, SR2's flag decides alone. Check 5.
- DTCM kept over a reset: if not, the count never reaches 3, and findings 1 and 2 loop for good. Check 3.
- A system reset stops the IWDG: if not, each boot after a fault resets at 0.5 s until a power cycle. Checks 1 and 4.
- IWDG about 0.5 s: `mdw 0x58004804 2` gives PR 0 and RLR `0xFFF` (4096 x 4 / 32 kHz); the LSI rate only from the datasheet.
- 10,000 cycles, reads of bank 1 during a bank-2 write, erase times: the datasheet, or chanstore-fix's run 2 (a flash write).

## Device checks (SWD reads, RAM and register writes only; the radio on its battery)
1. `mdw 0x5200201C` (FLASH_OPTSR_CUR): bit 4 `IWDG1_SW` must be 1; bit 31 `SWAP_BANK` 0 (if 1, every erase is refused: saves fail).
2. `dump_image` of `0x08140000`, `0xC0000` bytes; `cmp` with the same range of `flash_2M.bin`. A read error or a difference stops the flash.
3. Halt; `mww 0x2001FF00 0x464C5431`, `0x2001FF04 1`, `0x2001FF08 0xFFFFFFFE`; `reset run`; 3 s; halt; `mdw 0x2001FF00 3` must match. If not, repeat with a hardware breakpoint at the stock app's reset vector (`mdw 0x08020004`) to see whether the bootloader writes it.
4. Halt; set then clear `RMVF` (bit 16) in RCC_RSR `0x580244D0`; `mww 0x58004800 0xCCCC`; `mww 0xE000ED0C 0x05FA0004`; 3 s; `mdw 0x580244D0`: `SFTRSTF` (24) set and `IWDG1RSTF` (26) clear. Run it once first without the `0xCCCC`: 26 must stay clear.
5. Halt; `mwh 0x24070000 0x6808` (`ldr r0,[r1]`), `mwh 0x24070002 0xE7FE`; `reg r1 0x00200000` (reserved); `reg faultmask 1`; set CCR bit 8 (`0xE000ED14`); `reg pc 0x24070000`; `step`; pc must be `0x24070002`, then read CFSR `0xE000ED28`; `reset`.

## Next
Done: all seven brief items. Left: the end of `rfp_tune_limits` (finding 10) and whether the model is loaded before `Pmr171Cat_Init`. Next step: the coordinator's fix job for findings 1-3, then device checks 1-5 before the first flash.
