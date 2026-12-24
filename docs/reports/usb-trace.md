# usb-trace: the stock's USB-C device, traced against UHSDR's

Brief `docs/briefs/usb-trace.md`. Stock: the SWD backup's app (V3.7.2, linked at `0x08020000`) through `tools/stock-ana.sh`; every address below is in that image (corrected 23 Dec 2026: the backup is V3.7.2). Fork `pmr171` at `f333c603`, read only. Nothing built, no device.

## Commits
- `2dd7810` first record; `1b30b47` `docs/stock-firmware.md` § 4, the USB-C device in our words; this report after.

## Stock device (confidence high unless marked)
- The stock is UHSDR's ovi40-h7 tree (its strings name `usbd_conf.c`, `usbh_conf.c`); the device code is UHSDR's with new ids, strings and a CDC receive split.
- Core: USBD_LL_Init `0x08030a18` sets OTG_FS (`0x40080000`), internal PHY, full speed, 9 endpoints, no DMA, SOF on, LPM on, VBUS sensing off; FIFOs Rx 0x80, Tx0 0x20, Tx1 0x10 (set twice), Tx3 0x80 words. Pins PA11/PA12 AF10 (`docs/pin-map.md`). The USB-A host is OTG_HS (`0x40040000`) on its internal FS PHY, PB14/PB15 AF12, `0x08030c82`. No ULPI.
- Descriptors are fixed. Device descriptor RAM `0x240005c4`, configuration `0x240007e4`: each pointer appears once, in its getter (`0x0805b5b4`, `0x0805be60`); no other code loads them. Strings come from flash constants.
- Two plain CDC configurations (64- and 512-byte bulk, ST's class defaults) sit in the image unused (no getter found; medium).
- CDC control `0x0805b540` (table `0x08131bcc`): SET_LINE_CODING stores 8 bytes, GET returns them, nothing else reads them that this trace found: the baud rate does not matter (medium-high). SET_CONTROL_LINE_STATE keeps DTR (bit 0) and RTS (bit 1) as UHSDR does, for PTT via virtual RTS.
- CDC receive `0x0805b4cc` sorts each packet by its first two bytes: A5 A5 to the stock CAT buffer (`0x0803b8bc`, `docs/reports/cat-trace.md`); `--` to `0x0803ad80`, which flags the packet at its last byte (a text command path, not traced); anything else to a 256-entry byte ring `0x0803a33c` (likely UHSDR's own CAT input; medium).
- Audio: both directions one 48 kHz stereo 16-bit stream. The RF long USB/SDR setting changes the content, not the descriptors (descriptors fixed, high); that SDR sends I/Q is the manual's word (medium). Where its samples come from: unknown in the stock; UHSDR fills a software ring from the audio interrupt's block (SAI2 DMA on our board), not a USB DMA.

## Stock against our build
| | Stock V3.7.6 | Ours (fork, `tools/build-uhsdr.sh`: TRX_ID=i40h7) |
|---|---|---|
| Core, pins | OTG_FS, internal PHY, PA11/PA12 | same (`basesw/ovi40-h7/Src/usbd_conf.c`, field for field) |
| Started | at power-on | `MX_USB_DEVICE_Init()` on every build (`main.c` 168) |
| USB version, class | 2.01 with BOS (LPM), device class 0/0/1, EP0 64 | same |
| VID / PID | 0x5680 / 0x5740 | 0x0483 / 0x5732 |
| bcdDevice | 0x0200 | 0x0200 |
| Manufacturer | "GHDZ Community" | "UHSDR Community (based on STM Drivers)" |
| Product | "USB  PMR-171" (two spaces) | "USB Interface i40h7" |
| Serial | "00000000002A" | same |
| Configuration string | "AUDIO/COM Config" | same |
| Interface string | "PMR-171 Audio Com" | "i40h7 Audio Com" |
| Configuration | 273 bytes, 5 interfaces, bus powered, 100 mA | same layout (`usbd_composite_desc.c`) |
| CDC | IAD 0-1; IF0 ACM, EP 0x82 interrupt 8 B interval 255; IF1 bulk 0x01/0x81, 64 B | same |
| Audio | UAC 1.0, IAD 2-4; IF3 PC to radio EP 0x02, IF4 radio to PC EP 0x83, iso 192 B, interval 1; PCM 2 ch 16 bit 48 kHz | same (USBD_AUDIO_FREQ 48000, 2 channels each way) |
| Line coding | stored, ignored; default 9600 8N1 | same |
| CDC receive | split by first two bytes (A5 A5, `--`, other) | every byte to UHSDR's CAT driver |
| RX audio to PC | USB: audio; SDR: I/Q (manual) | audio, or I/Q when TX audio source is DIGIQ |

## Changes our device needs (for the next job, whole)
1. `drivers/usb/app/usbd_desc.c`: VID 0x5680, PID 0x5740.
2. Strings: manufacturer "GHDZ Community", product "USB  PMR-171", interface "PMR-171 Audio Com", keyed by model id and board variant (a table, per `CLAUDE.md`). The Q900 and TBR-119 strings are unknown: this image has only the PMR-171 ones.
3. CDC receive: send A5 A5 packets to `firmware/cat`, the rest to UHSDR's CAT driver as now; the `--` path waits for its own trace.
4. A USB/SDR setting (RF long) that picks audio or I/Q for the radio-to-PC stream, independent of the TX audio source.
5. No change to core, pins, FIFOs, configuration layout, formats or line coding.

## What a device run would confirm
1. With the stock firmware: the PC lists 5680:5740 and the strings above (`lsusb -v` on Linux, Device Manager on Windows).
2. The stock PC software finds the COM port with our ids and strings in place.
3. With the SDR setting: the stream carries I/Q.

## Checks
- `make -C firmware check test` on `1b30b47`: exit 0, every suite ok; si5351 skipped (no fork in this worktree, as before).

## Next
- The coordinator merges `usb-trace`; the CAT fix job takes the list above; `docs/hardware-reference.md` takes the table.
