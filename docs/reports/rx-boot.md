# rx-boot: the full UHSDR image, receive only

Brief: `docs/briefs/rx-boot.md`. Branch `rx-boot`: here `971d1c7` (code), `9df61df` (device plan); fork `7c1500c2` to `eab2844b`.

## What PMR171_RX_ONLY cuts (fork)
- `RadioManagement_Request_TxOn` (PTT, CAT, the link, CW keying, the UI keys) sets no `ptt_req`; it calls `Pmr171TxPolicy_RxOnlyRefuse`, which counts `pmr171_tx_refusals` and sets `pmr171_tx_refused_why` = "receive-only image" (readable over SWD).
- Tune (`RadioManagement_Tune`) refuses before the power swap and the TX switch; `HandlePttOnOff`'s TX call is cut; `RadioManagement_SwitchTxRx` returns at the top for any mode but RX (a last net, never reached).
- `Pmr171TxPolicy_CheckTx` (so `KeyUp`, `Check`, the CAT and link checks) and `Pmr171TxPolicy_DmrPtt` (the DMR gate) return the new `TXP_REFUSED_RX_ONLY` (`firmware/txpolicy`, text "RX-only image": the menu table is 16 characters at most). Link clients see code 14, new to them.
- The DAC is never started and no TX-side pin is touched: already true of the full image, now checked with `check-pmr171-pins.py --full --rx` (no TX-side pin anywhere, not even in the TX switch). BK4819 TX writes stay refused (`firmware/bk4819`, unchanged).
- The fault path starts no IWDG (see Watchdog).
- Makefile: the flag needs `-DPMR171_BOARD`, refuses `-DPMR171_BOOT_TEST`, and the build fails unless `Pmr171TxPolicy_RxOnlyRefuse` is linked.

## Checks (on fork `eab2844b`, here `9df61df`)
- `make -C firmware check test`: rc 0, every suite passed. `pytest -q tools/swd`: 110 passed (2 new) on `971d1c7`; tools unchanged since.
- `tools/build-uhsdr.sh firmware-pmr171-rx`: rc 0, 37 warnings, 0 errors; flash guard 59 checks (sectors 0, 14, 15 refused); layout ok; eeprom ok; pins `--full --rx` ok (44 pins, all allowed); the rx nm check ok.
- `firmware-pmr171`: rc 0, 37 warnings, 0 errors; layout, eeprom, pins, saicheck and the negative tests ok. The two builds' counts match; I did not compare with the count before this branch.
- `build/merge-check.sh` is gitignored (main checkout only), so not changed here. For the coordinator: add `firmware-pmr171-rx` to its `for t in` list, and the line `$py -I tools/check-pmr171-pins.py --full --rx build/uhsdr/fw-i40h7-pmr171-rx.elf >/dev/null 2>&1; echo "pin check on fw-i40h7-pmr171-rx.elf rc=$? (want 0)"`.

## Stages (heartbeat at 0x20000000, both full images)
Same words as the boot test: magic, stage, loop counter, tick, fault record. The stage names the step under way (updated 30 Nov 2026, boot-fixes): `0x10` HAL start-up (`main.c`, before `HAL_Init`), `0x16` clocks (`SystemClock_Config`), `0x17` peripherals (`MX_*_Init`), `0x11` bus and expanders (`Board_InitMinimal`), `0x12` panel (start-up screen), `0x13` `Board_InitFull`, `0x18` config and channel stores (to `UiDriver_Init`), `0x14` audio (to the codec DMA start), `0x15` main loop running (counter and tick each pass). HardFault, MemManage and UsageFault now enter through naked entries in `stm32h7xx_it.c` that pass the stacked frame to `Pmr171Fault_Record`: CFSR, HFSR, BFAR and the marker first, then the old path (TX off), then PC and LR read from the frame (guarded, RAM only), count, reset. Start-up keeps a fault record left before the reset (until power-off), so a fault that reset the radio still shows. `heartbeat` decodes the new stages and passes on `0x15` (test on the stand-in). BusFault keeps UHSDR's handler (it has no fault hook).

## Watchdog and boot
Option bytes: the guards refuse unless `IWDG1_SW` is 1, so no hardware watchdog. Stock bootloader: no IWDG1 address (`0x58004800`) or key in sector 0 of the backup (nor, by boot-review-2 § 2, in sectors 1-9 in a form code uses), so it starts none: a guess from a literal scan, not a trace. Our images start the IWDG only in the fault path; the RX-only image never does, so it cannot loop on watchdog resets (a lock-up in the fault path waits for SWD or a power cycle). The normal image still starts it on a fault, and since boot-fixes and boot-fixes-2 it stretches it to about 32 s once TX is off; every boot, stage and main-loop pass then refreshes it (`docs/reports/boot-fixes-2.md`), so it doesn't restart in a loop. Vectors at `0x08020000` (reset `0x080202f9`), where the stock bootloader jumps.

## Flash written at run time, and the restore
Config store sectors 10-11 (`0x08140000`-`0x0817FFFF`), channel store 12-13; its first-boot copy reads sector 14, never writes it. New row `restore-store --write` puts back sectors 10-13 from the backup and reads them back (never 14 or 15). `flash-boot-test` takes the full ELF (split per bank, the same read-back); stand-in test with a 1 MB image.

## Untested until the device run
The stages and fault record on the radio; the refusals on real keys and CAT; screen, knob, keys, receive, audio; the IWDG question.

## Commits
Here: `971d1c7` code, `9df61df` device plan, this report. Fork: `7c1500c2`, `b6d65d51`, `80ad2e47`, `d302be94`, `eab2844b`.
