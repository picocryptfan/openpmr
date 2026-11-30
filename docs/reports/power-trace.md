# power-trace: the stock's power-off and panel start (read only)

Job `power-trace`, 30 Nov 2026, from master `f3ac7f1`. Static reading of the stock app from the SWD backup (`tools/stock-ana.sh`). No device, no builds, no code changes. Addresses are the stock's; descriptions in our own words.

## 1. Power-off (high confidence on the sequence, medium on the key path)

The routine at `0x0806cd24` is real and is the power switch, `f(on)`: on sets PC13 (BSRR low half) then exp 2 bit 5 low, bit 6 high (`0x0806cb2c(1)`, expander handle `0x24000b28`); off writes exp 2 bit 5 high, bit 6 low first, then clears PC13 (BSRR high half). Only two callers: start-up (`0x0802fd72`, on) and the final cut `0x0806d304` (off). `rx-screen`'s "did not disassemble" was wrong; the order it guessed (PC13 first) is the reverse of the stock.

Path, in order:
1. Key: PC8 is read active-low in the key scan (`0x0806ddec`), setting bit 16 of the key bitmap. The off action `0x08056348` is reached only through two key-action tables (`0x080e8868`, `0x080e8a3c`); the 3 s timing is in the generic key handler, not traced (medium). A second caller, `0x08056858`, is the auto power-off: a counter passing a setting (medium).
2. `0x08056348`: unless a state check (`0x0804b9e4(3)`) or a state byte blocks it, calls the off start `0x0805624c(1)`.
3. Off start `0x0805624c`: sets an off-pending flag; mutes the DAC (`0x08036144(1)`); `0x0803c7c4(0)` (not traced); draws a three-line box with the power-off text mid-screen (an error text instead when called with 0); with 1, the settings save (`0x08051048`, the bulk EEPROM save `0x0804a440`, and an optional extra save when a setting is on); exp 0 bit 3 low (`0x0806d21c(2)`); waits 1000 ms (HAL delay); returns. No wait for the key's release.
4. The main loop calls the tick `0x0806d350` (after a 30 ms delay at `0x08056414`, and from `0x08059cdc`): while the flag is set it counts, and on the 31st call runs the cut. The counter is never cleared (one reference). About 1 to 2 s after the message.
5. Cut `0x0806d304`: interrupts off (`cpsid i`); SysTick interrupt off; RCC back to its reset state (HSI, `0x080268e4`); every NVIC line disabled and its pending bit cleared; exp 0 bit 3 low; PB9 low (green LED); PD2 low (backlight); then `0x0806cd24(0)`: exp 2 bit 5 high, bit 6 low, then PC13 low. Then it spins forever (`nop; b .`): no WFI, no low-power mode, no reset. The rail drop is what stops it.
- PC13's mode (GPIO init, `0x0802f75a`): output push-pull, pull-up, high speed. Not open-drain, never made an input.
- The expander writes in the cut run with interrupts off and the clock back on HSI, so the expander bus must work without interrupts or SysTick (ours is bit-banged on the DWT counter: check the DWT timing still holds after a clock change, or skip the RCC reset).

## 2. Panel start

(in progress)

## 3. What ours must change

(in progress)

Next: item 2, the stock's writes from reset to the first SPI2 panel command; then compare with `Board_InitMinimal`.
