# rx-review: is the receive-only image safe to flash

Brief: `docs/briefs/rx-review.md`. Read only: this repo at `c0e2a83`, fork `78945280` (same tree as `eab2844b`), ELF `~/Work/pmr171-wt/rx-boot/build/uhsdr/fw-i40h7-pmr171-rx.elf` (30 Nov 01:42). No builds, no device calls, checks not re-run.

## 1. TX: can the linked image transmit? No path found
- Source: the one `ts.ptt_req = true` is cut (`radio_management.c:1539`); no other code sets `ts.txrx_mode` to TX (only SwitchTxRx, `:1211`). The only TX calls of SwitchTxRx (Tune `:553`, HandlePttOnOff `:1580`) are compiled out. No VOX, VSWR scan or DMR TX code exists in the fork (`Pmr171TxPolicy_DmrPtt` has no caller).
- ELF: SwitchTxRx (`RadioManagement_SwitchTxRx.part.0`, `0x080428c4`) has four callers (ChangeFrequency, Tune.part.0 at `0x080429b0`, HandlePttOnOff at `0x08042adc`, MainTasks), and the part itself never calls `Pmr171TxPolicy_RxOnlyRefuse` (`0x080684f0`). That means LTO dropped the RX-only guard as dead: every linked call passes RX. I did not read r0 at each call.
- `RxOnlyRefuse` is called from CAT (`CatDriver_HandleProtocol`, `glue_set_ptt`), the link (`handle`, `tx_policy`), CW and the keyer memories (`CwGen_Process`, `UiAction_PlayKeyerBtnN`), the PTT and tune keys (`UiAction_ToggleTxRx`, `UiAction_ToggleTuneMode`), the USB keyboard, and frequency changes.
- DAC: `Board_Dac_Init` returns (`uhsdr_board.c:134`) and `MX_DAC1_Init` is cut (`main.c:151`); no `HAL_DAC_*` symbol is linked. TX switch and TX/RX pin: they return at once (`uhsdr_board.c:806`, `:115`).
- Note: two TX controls are outside every check. Expander 2 bits 3 and 4 (the TX path) go out over the bus, and the pin check sees MCU pins only. `bk4819_write_is_tx` refuses only register 0x30 bits 1-3 (`firmware/bk4819/bk4819.h:10-19`). If a BK4819 GPIO (register 0x33) drives a TX switch on this board, that write would pass. I did not trace the expander's TX-side mask (`pmr171_rfpath_glue.c:3`). Confidence: high for the UHSDR paths, medium for these two.

## 2. Flash and EEPROM: can it write sector 0, 14 or 15, or the serial EEPROM? No
- In the ELF, only `Flash_Erase`, `Flash_Program`, `Flash_UpdateVariable`, `g_prog`, `Pmr171Flash_ChanErase` and `FLASH_WaitForLastOperation` load the flash register base `0x52002000`. So do `pmr171_fw_read_n` (ECC), `main` and `SystemClock_Config`. No option-byte code is linked (0 `OB` symbols).
- Guards: `Flash_Erase` takes only sectors 10-13 and refuses when the banks are swapped (`uhsdr_flash.c:142-152`). `Flash_Program` takes only 0x08140000-0x081BFFFF and blank flash words (`:318-338`, `pmr171_flash_guard.h`). The channel store (`:346`, `:392`) takes only sectors 12-13.
- So it writes sectors 10-13 only, and the plan covers all of them: `restore-store` puts back 10-13, `restore-app` puts back 1-9, and `verify-app` plus `verify-store` read 1-15 back.
- Note: `Flash_Program` has no bank-swap check. With the banks swapped, its window would land on the app's sectors 2-5 (blank words only), never 0, 14 or 15. The runner refuses a write unless `SWAP_BANK` is 0 (`tools/swd/run.py:57`). Fix before release, to match `Flash_Erase`.
- EEPROM: the EEPROM check passed (rx-boot); I did not re-run it. `CatDriver_Ft817_EEPROM_Write` is linked. It appears to be the FT-817 emulation's settings table (`cat_driver.c:659`), not the serial EEPROM (a guess from the table).

## 3. Stalls: partly
- Stages: yes, every boot stage records one, but two are coarse. `0x10` spans all of `main()`'s HAL, clock and peripheral set-up. `0x13` spans `Board_InitFull`, `ConfigStorage_Init` (the first write to sector 10/11), the channel store import and `UiDriver_Init`. A stall in the store would read as "PLL and receive". Fix before release: a stage just before `ConfigStorage_Init`.
- Fault handlers: HardFault, MemManage and UsageFault are naked entries at `0x08023f28`, `0x08023f3c` and `0x08023f50`, which branch to `Pmr171Fault_Record` (`0x08069a64`): yes. Three handlers don't record. BusFault (`0x08030df0`) is UHSDR's probe handler: it sets a flag at `0x24011b38` and skips 2 bytes, and is active only between `uhsdr_board.c:519` and `:529`; outside that window a bus fault escalates to HardFault and is recorded. NMI (`0x08020ea0`, `bx lr`) and the default IRQ handler (`0x08020348`, `b.n` to itself) record nothing.
- So a stall there shows only as a counter that stopped with no fault, and only the PC read over SWD says where. Note: the `heartbeat` row could read PC and `DHCSR` when the counter stops.
- `Pmr171Fault_Record` starts with `push {r3, lr}` on the faulting stack. If MSP is bad, the core locks up before the marker is written, and with no IWDG it waits for SWD. Note. Stack and fault words don't collide: `_estack` is `0x2407fff8` (AXI SRAM), and no section or symbol is linked in DTCM.
- Watchdog: none. The RX image never starts the IWDG (`pmr171_fault.c:68`), and the runner requires `IWDG1_SW` = 1. A fault on every boot gives a reset loop at boot speed. After 3 faults the channel store stays closed (`pmr171_fault.h:8`); the config store does not. SWD can still halt the core, since a system reset leaves the debug link up (from the Cortex-M design, untested here). So the radio is unusable until the restore, which is the restore's job, but it is not cut off from it.

## 4. The checks: yes, each for what it names; one miss each
- Pins (`--full --rx`): misses an expander 2 bit 3/4 write from a bus hook (bus bytes are not inspected).
- Layout: misses a new direct `HAL_FLASHEx_Erase` of sector 14 that bypasses `Flash_Erase`. In full mode it checks sections and the guard table, not who calls the HAL; it lists writer names only with `--no-flash-writes`.
- EEPROM: misses a bus call edited to skip `softi2c_refused`. Check 3 finds the names and the table, not that each call runs the refusal.
- RX nm check: misses a new TX entry that sets `ts.ptt_req` itself. It checks only that `RxOnlyRefuse` is linked.

## 5. The device plan (`docs/device-runs.md`, rx-boot plan)
- Blocks the flash: `restore-store` has run only on a stand-in and never on this radio, and step 2 lets the image write sectors 10-13 on first boot. The project's rule requires a tested restore first. Fix: before step 2, run `restore-store --write` on the stock radio (it writes the backup's own data) and `verify-store`.
- Blocks the flash: "stop at the first one that fails". Steps 2-4 can fail after sectors 1-13 have changed. Fix: after any failure from step 2 on, still run steps 5 and 6.
- Fix before the flash: step 5 restores the app before the stores. If the core runs between the two, stock boots on our store data. I did not check whether stock code or data sits in 10-13, or whether `run.py` leaves the core halted after a write row. Fix: `restore-store` first, or state that the core stays halted until step 6 passes.
- Owner steps: all run on our image, where every TX request is refused, so a stock single-key action can't fire. PTT is already ruled out. No step needs a long press.

Verdict: the image is safe to flash as built. The device plan is not, until its two blocking findings are fixed (restore-store proven on the radio first, restore after any failure).
