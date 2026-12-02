# usb-cable: firmware updates over the USB-C cable from the web app

Brief `docs/briefs/usb-cable.md`, branch `usb-cable` from `a85c919`. Design only: code read, no build, no device. K = known (source given), G = guess.

## 1. Can the chip's ROM USB updater run here?

- Entry (K, fork `bootloader_main.c` 387-417, `ovi40-h7/Src/main.c` 113): the bootloader checks `0x38000000` (`SRAM2_BASE`, `hardware/uhsdr_mcu.h` 48) as the first thing in `main`, before HAL, clocks or GPIO set-up. On `0x99` it clears the word and calls `UhsdrBl_JumpToApplication(0x1FF09800)`: interrupts off, SysTick off, `HAL_RCC_DeInit` (HSI, PLLs and HSE off), NVIC cleared, MSP from the ROM's first word, jump. VTOR is not set. This is ST's documented jump to the system bootloader. The stock bootloader does the same (`docs/reports/usb-update.md`, high). G: the stock's code matches the fork line for line.
- Blocker to rule out first (K, `bootloader_main.c` 244-250, linker `arm-gcc-link-bootloader_h7.ld` 7, 13): the jump only goes ahead if the ROM's first word (its stack pointer) falls in `0x24000000`-`0x24100000`. If the ROM's stack is in DTCM (`0x2000xxxx`), the jump is skipped without a word and the radio boots normally. G: the value is not in any file here. Fallback (K, same code): our app can jump to `0x1FF09800` itself, using the same steps plus resets of the peripherals it started.
- Clock (K, `docs/hardware-reference.md` 224): HSE is 16 MHz from an oscillator (bypass), not a crystal. G: whether the H743's ROM runs USB from HSE or from HSI48 with CRS. If it uses HSE, 16 MHz is a common value; whether it enables HSE in crystal mode with an oscillator wired in is open. Source to check: AN2606, the STM32H74xxx/75xxx section's configuration table.
- VBUS (K): no VBUS sense pin: PA9 drives TX (below). Our own USB stack runs with `vbus_sensing_enable = DISABLE` (`ovi40-h7/Src/usbd_conf.c` 324) and enumerates. G: the ROM does not need VBUS sensing either.
- **Safety, PA9** (hardware-reference 465-467): PA9 is likely the VHF/UHF TX enable (G there). The ROM also listens on USART1 (PA9 TX, PA10 RX) and USART2 (PA2/PA3) (G, AN2606, H74x/75x interface list). If the ROM sets PA9 as a USART TX pin, it sits high when idle: a possible key-up with nobody there. PA3 carries GPS NMEA (hardware-reference 536). NMEA is ASCII and never has the ROM's `0x7F` sync byte, so it is low risk (G). PB10 (USART3 TX) is the PLL select, and idle-high just deselects it (harmless).
- Power (K, hardware-reference 258-273): PC13 low alone leaves the rail on, and a reset leaves the I2C expander's power bits alone (G: the expander has no reset line from the MCU). So the radio should stay on in the ROM.
- The test that settles it (device test 1 below): an SWD read of `0x1FF09800` (2 words), then with the owner there and a dummy load fitted: halt, write `0x99` to `0x38000000` (RAM, not flash), reset. Check for USB id `0483:df11` on the laptop, the DfuSe interface string (the flash layout), PA9 (GPIOA `0x58020000`: MODER, ODR, IDR) and the rail.

## 2. Design (ROM route)

- Entry: a SET row "Firmware update (USB)" and a protocol command from the web app (the next free id in `docs/protocol.md`). Both open a confirm on the radio that needs a key press, so a page alone can't start it. Then: refuse while transmitting, save settings, write `0x99`, `__DSB`, `SCB_CleanDCache`, `NVIC_SystemReset`, as `Board_Reboot` does for `0x55` (K, `hardware/uhsdr_board.c` 442-451; without the cache clean the word is lost).
- Web app: the serial port goes away. The page asks for the DFU device with `navigator.usb.requestDevice({filters:[{vendorId:0x0483, productId:0xdf11}]})` and speaks DfuSe (K, ST AN3156): `0x21` set address, `0x41`+address sector erase, data blocks from block number 2, UPLOAD for reads, then leave with a zero-length DNLOAD. Plan: leave at `0x08000000` so the stock bootloader boots normally (G, test it).
- Guards in the page: the image passes `tools/make-update.py`'s checks, ported to JS (SP, reset vector, end at or below `0x08140000`, 32-byte padding). Every address is inside `0x08020000`-`0x0813FFFF`. Erase only by explicit sector address, never a mass erase (`0x41` alone) or `0x92` read-unprotect. Refuse unless the interface string matches the 16 x 128 KB layout.
- Order: back up what's on the radio (below), erase only the sectors the image spans, write everything except the first 32 bytes, read it all back and compare, then write the vectors last and read them back. A cut cable leaves the ROM running: plug back in and start again. A flat battery or power-off mid-write leaves erased vectors, so the stack check fails and the bootloader never jumps into half an image (K, usb-update.md). Recovery is the stick (hold the update key, `FW-NEW.bin`) or SWD. Sector 0 is never touched, so both always work.
- Platforms (G): laptop Chrome/Edge on macOS and ChromeOS work as is. Linux needs a udev rule for `0483:df11`. Windows needs WinUSB bound to the ROM's DFU device (Zadig), because the ROM has no Microsoft OS descriptors. Android Chrome has WebUSB. iPhone and iPad have no WebUSB: they get the stick, and later the LAN page once an in-firmware updater exists (below).
- Write protection: guard in the page now, and leave the option bytes alone. Changing option bytes risks an RDP slip: level 1 mass-erases on the way back, and level 2 locks SWD out for good (K in general, RM0433, the option bytes and RDP sections). WRP on sector 14 would also break the stock's channel saves if the owner goes back to stock (K, flash map: the stock writes its store there). Worth a later SWD job with the owner's OK: WRP on sector 0 alone, the one sector whose loss needs SWD.

## 3. Rollback

- In-flash A/B doesn't fit. Our image is 5 sectors (568,064 bytes, K, usb-update.md), two copies need 10, and only sectors 1-9 are free. The stock bootloader also only boots `0x08020000`, so a B slot would need a copier.
- Simplest that works: before each write, the page reads sectors 1-9 back over DfuSe UPLOAD, then stores that image (IndexedDB) and offers it as a download. Rollback means flashing that file. It takes no flash space. The last resort is the stock file on a stick. `docs/coverage.md` 84 ("rollback needs our own bootloader") is then out of date.

## 4. Libraries

- `devanlai/webdfu` (`dfu.js`, `dfuse.js`): ISC, works with GPLv3, last pushed 2021 (K, GitHub API). `betaflight-configurator`: GPL-3.0, its DFU code now TypeScript with a build step (K, repo listing), so not drop-in. The web app has no build step and loads nothing from the internet (K, `web/README.md` 3), so code would be copied in either way. Recommend our own `web/dfu.js`: DFU 1.1 requests plus the four DfuSe commands are about 400-500 lines (G), tested on the host against a mock device. webdfu serves as a reference.

## 5. Plan

1. Device test 1 (owner there, dummy load, OK for a possible key-up): the SWD reads and `0x99` entry from item 1. About 15 min. This decides ROM versus fallback.
2. Fork job (Opus high, small, about 150 lines): SET row, protocol command, confirm screen, `0x99` reset, host test of the command.
3. Web job (Opus high, medium): `web/dfu.js`, guards, backup, write order, verify, mock-device tests.
4. Device test 2 (owner's OK, SWD backup first): flash our image from Chrome on the laptop, then on Android. Pull the cable mid-write and recover. Then power off mid-write and recover by stick, which also covers the stick's first run.
5. Fallback if test 1 fails (SP, PA9, clock) or for Windows/iPhone: our own updater over the CDC link, with its writer in RAM while it writes sectors 1-9. Large.
6. Later, optional: WRP on sector 0 by SWD, owner's OK.

Next: coordinator review; then device test 1 with the owner.
