# boot-fixes: the rx-review's fix-before-release items, no reset loop

Brief: `docs/briefs/boot-fixes.md`. Fork `boot-fixes` at `554de18e`, here `6acc7b7` (code). No device calls.

## Items
1. **No reset loop** (fork `554de18e`, test `test_fault.c` t_tx_off_first, t_wdg_boot). Chose refresh, not removal, so the watchdog still covers a lock-up inside the TX-off path. The fault path writes a mark ("WDG1", DTCM `0x2001FF0C`, next to the fault count), sets the IWDG to about 0.5 s (/4, reload 0xFFF) and starts it, turns TX off, then stretches it to about 32 s (/256, 0xFFF; capped waits on SR) so the stock bootloader and the boot have time. At boot `Pmr171Hb_Start` calls `Pmr171Fault_WdgBoot`: with the mark and `RCC_CSR.LSIRDY` set (a running IWDG forces the LSI on), it refreshes and stretches it; every stage and main-loop pass refreshes it (`Pmr171Fault_WdgKick`). No mark, no writes. The receive-only image still never starts it.
2. **Flash_Program** refuses with `SWAP_BANK` set, before the HAL (fork `554de18e`; `test_flash_store.c` case_guard: refused and flash still blank, then programs with the banks normal).
3. **Stages:** `0x10` HAL start-up, `0x16` clocks (`SystemClock_Config`), `0x17` peripherals (`MX_*_Init`), `0x18` config and channel stores (just before `ConfigStorage_Init`, to `UiDriver_Init`); `0x13` is now `Board_InitFull` only. Numbers kept, new ones added. `heartbeat` decodes them and, when the counter has stopped, reports `DHCSR` (halted, sleeping, locked up) and three `DWT_PCSR` PC samples: read only, no halt (`test_run.py` stage test, test_heartbeat_stopped_reads_core).
4. **Fault records:** the entries in `stm32h7xx_it.c` write marker, CFSR, HFSR, BFAR, IPSR (new word 10, `0x20000028`) and PC/LR unknown with registers only, then branch to `Pmr171Fault_Record`. NMI, startup's `Default_Handler` (now `b.w Pmr171Fault_Default`, seen in the ELF at `0x08020348`) and a BusFault outside `is_ram_at`'s window (`b.w Pmr171Fault_BusFault`) go through them. `heartbeat` names the exception ("2 NMI", "23 IRQ 7").
5. **Code 14:** brief vs code: 14 is the TX check's `TXP_REFUSED_RX_ONLY`, shown with a PTT refusal; `web/link.js` has no refusal table. Named in `web/oproto.js` `TX_CHECKS` (all 15 codes) and shown by `web/app.js`; test in `web/test/oproto.test.js`.
6. **Layout check 4:** from the ELF's disassembly, functions holding the address of the HAL's `pFlash` (every erase and program takes it, so it finds inlined HAL code, which LTO leaves: no `HAL_FLASH*` symbol is linked) or branching to the HAL erase/program must be `Flash_Erase`, `Flash_Program` or the HAL's own. In the full image: only `FLASH_WaitForLastOperation`, `Flash_Erase`, `Flash_Program`. Negative test `tools/layout-negtest/rogue_erase.c`, run by `firmware-pmr171-negtest`: names Rogue_Direct (a call) and Rogue_Inline (inlined).

## Tests changed
- `test_fault.c`: `stub_iwdg.KR == 0xCCCC` now reads KR when TX goes off (0xCCCC, prescaler 0.5 s), since the final KR is the refresh key; plus the 32 s stretch and the mark.
- `test_run.py`: `0x10` renamed "HAL start-up"; heartbeat commands now 11 words and the core reads.

## Checks (fork `554de18e`, here `6acc7b7`)
- `make -C firmware check test`: exit 0, flash store 14/14, fault 3/3. pytest `tools/swd`: 111 passed. `node --test web/test`: 31/31.
- Builds: `firmware-pmr171`, `-rx`, `-negtest` all rc 0, warnings 37 each (none new); layout, EEPROM, pins checks ok; both negative tests ok.

## Untested until a device run
- That the DTCM mark and the IWDG survive a system reset (`dtcm-reset`, `iwdg-reset` rows), and that `LSIRDY` reads 1 with the IWDG running.
- `DWT_PCSR` without `DEMCR.TRCENA` may read 0xFFFFFFFF: the row then says "none".
- A bad MSP: if exception entry itself locks up while stacking, no handler runs and no marker is written; the marker covers a bad MSP that faults inside the handler.

## Warnings for the review
- An NMI now records and resets the radio (before: ignored). Nothing in `drivers/pmr171` or `uhsdr_flash.c` relies on NMI returning (search); RCC clock security or another NMI source would now reset.
- After a fault, until power-off, any step that blocks over about 32 s without a stage or loop pass resets the radio.
- UHSDR's BusFault probe never runs on the H7 (`Board_RamSizeGet` returns 512 there), so every BusFault records.
- Check 4 misses a call through a pointer and a writer that drives the flash registers without the HAL.

## Docs out of date
`docs/reports/rx-boot.md` § Stages and § Watchdog; `docs/device-runs.md` where it lists heartbeat stages or words.

Next: coordinator merge, then the Opus xhigh read of the fault and flash changes.
