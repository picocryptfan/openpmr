# rx2-review: is the second receive-only image safe to flash

Brief `docs/briefs/rx2-review.md`. Read only: fork `5580785f` against `eab2844b`, main `a841d61` against `7f098ea` (firmware, `tools/swd`). ELF `build/flash/rx-5580785f.elf`: not yet read (draft). No builds, no device calls. Fork lines are at `5580785f`.

## 1. TX: does a new linked path key TX or drive a TX-side line? No key-up path; one TX-side expander bit moves by design
- Every new TX source asks through `RadioManagement_Request_TxOn`, which under `PMR171_RX_ONLY` only calls `Pmr171TxPolicy_RxOnlyRefuse` and never sets `ts.ptt_req` (`radio_management.c:1602`): VOX (`pmr171_vox_glue.c:52`), the Bluetooth mic PTT (`pmr171_bt_glue.c:171`), the link's PTT (`pmr171_oproto_glue.c:270`). The FT8 send returns `OPE_RX_ONLY` (`pmr171_ft8_glue.c:152-157`), the APRS beacon and send are stubs (`pmr171_aprs_glue.c:264-267`), and the link's PACKET frame answers `OPE_RX_ONLY` (`pmr171_oproto_glue.c:765`). The TX audio hooks for FT8 and APRS sit under `!PMR171_RX_ONLY` (`tx_processor.c:32`, `:947`, `:1018`). `SwitchTxRx` keeps its RX-only return and adds the broadcast FM refusal (`:1074`). The new `Pmr171TxRecheck` (`:1015`) acts only while `txrx_mode` is TX.
- Note: broadcast FM moves a TX-side expander bit on purpose. Expander 5 bit 13 (bit 9 on variant A 2 and 3) is in that expander's `tx_side` mask 0x6600 (`firmware/expander/expander.c:18`) and selects the FM chip as the audio source, under `expander_fm_audio`'s hold (`expander.c:76-89`, `fmchip.c:241-252`). Only the FM menu step opens it (`pmr171_fm_glue.c:182`), and TX is refused while it is open. The pin and bus checks don't see it. Bluetooth's route uses expander 0 bits 8 and 14 and expander 2 bits 11 and 12 (`btmod.c:10-11`): none is TX-side, nor expander 2 bits 5 and 6 (the power-on step).

## 2. Power
- Hold: `Pmr171Power_HoldEarly` is `main`'s first call (`main.c:134`): level first, then push-pull output with pull-up (`pmr171_power_glue.c:12-25`). Before it run the stock bootloader (sector 0), `SystemInit`, the data copy and the `.bss` fill: none waits on hardware.
- No hand on the radio: off needs `Pmr171Power_Poll` to read PC8 low for 3 s, after 50 ms released since start, in RX (`firmware/power/power_key.c:10-36`, `ui_driver.c:7554`). PC8 floating reads released (input, pull-up): never off. Held low from start: never seen released: never off. Held high: never off. Another line: only if PC8 is not Power (rx-power's warning). UHSDR's `BUTTON_PWR` paths stay unmapped; the low-voltage shutdown stays off by default (`ui_configuration.h:120`, no enable bit).
- Can it fail to power off: yes, if PC8 is not Power. Then the battery or a restore turns it off.
- Note: a fault or UHSDR's restart still resets the MCU and releases PC13 until `main` runs again; with no watchdog in this image, a fault on every boot is a reset loop. The 30 Nov cut-off came with Power held, and Power held with a halted core kept it on at 14:58, so it looks like something the image ran, not a reset alone (a guess); rx-power found no code path.

## 3. Flash and EEPROM: still nothing for sectors 0, 14, 15 or the serial EEPROM; the settings fit
- `Flash_Program` now refuses with the banks swapped (`uhsdr_flash.c:325`), the last review's finding. The diff adds no other flash writer. The FM chip is at I2C 0x11 on the expander bus (`pmr171_expander_glue.h:39`), not an EEPROM address.
- Settings: `EEPROM_FIRST_UNUSED` 548, `MAX_VAR_ADDR` 547 (`ui_configuration.h:659-664`), under `NB_OF_VAR` 0x3FF (`config_storage.h:20`). Virtual addresses run 0xAA01 to 0xADFF (`uhsdr_flash.c:83`), clear of the page marks; 1023 records and 2 marks fit a page's 4096 slots.

## 4. Stalls and the diag block
- Early enough: magic and `RCC_RSR` are written in `main`'s first call, before `HAL_Init`. The heartbeat now splits `0x10` HAL, `0x16` clocks, `0x17` peripherals and `0x18` stores. A stall: the stage stops, magic ok, polls 0. A reset loop: the heartbeat counter starts over. A dark backlight: the loop runs, polls move, PD2's level and mode show.
- Faults: none expected. `pmr171_diag` is `.bss` in AXI SRAM, live at reset; GPIOC's clock is on before `HAL_GPIO_Init`. The fault entries write the heartbeat's record from registers before any stack use (`stm32h7xx_it.c:381-386`); NMI and unhandled IRQs now record too.
- Fix before release: `RCC_RSR` is never cleared (no `RMVF` in the fork), so its flags pile up from the last power-on, and the stock bootloader runs before `main`. Plan step 5's "the same `RCC_RSR`: a change means the image restarted" misses a second reset of the same kind. A restart shows as `dim_ticks` and polls lower than in step 3, but `decode_diag` prints a drop between its two reads as "moving, 4294967xxx in 1 s" (`run.py`, `(w2 - w1) & 0xFFFFFFFF`).
- The `diag` row: address from `nm -S`, at least 32 bytes, word-aligned RAM; its fields follow `pmr171_diag_t` (`pmr171_power_glue.h`) and the packing in `Pmr171Power_Poll`.

## 5. Runner and plan
- `restore-all --write`: sectors 10-13 (`STORE_LO` to `STORE_W_HI`), then 1-9; `check_bound` refuses anything outside 1-13 in `write_cmds` and again in `check_ops` (`run.py:338`, `:581`, `:713`). It can't touch 0, 14 or 15.
- "wrote N bytes" (`landed`, `run.py:1949`) catches a part openocd stopped short of or never wrote; a write openocd reports done that didn't land is caught by `verify_image` and the readback after it. Note: it has never run against the real openocd; a format mismatch fails safe (exit 3), and step 10's verify settles it.

Verdict: draft, ELF not yet read.
