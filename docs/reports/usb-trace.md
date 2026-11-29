# usb-trace: the stock's USB-C device, traced against UHSDR's

Brief `docs/briefs/usb-trace.md`. Stock image: the SWD backup's app (V3.7.6, linked at `0x08020000`), read with `tools/stock-ana.sh`. Addresses below are in that image. Fork: `pmr171` at `f333c603`.

## Commits
- (this file, running record)

## Stock device (confidence high unless marked)
- Core: device on OTG_FS (`0x40080000`) with the internal full-speed PHY, set up at `0x08030a18` (USBD_LL_Init): 9 endpoints, full speed, no DMA, SOF on, LPM on, VBUS sensing off; FIFOs Rx 0x80, Tx0 0x20, Tx1 0x10 (set twice), Tx3 0x80 words. Pins PA11/PA12 AF10 (`docs/pin-map.md`, from the stock's GPIO table). The USB-A host is OTG_HS (`0x40040000`) on its internal FS PHY, PB14/PB15 AF12, set up at `0x08030c82`. No ULPI.
- Source tree: the stock is UHSDR's ovi40-h7 tree (`usbd_conf.c`, `usbh_conf.c` paths in its strings) with the device code left almost as UHSDR has it.
- Device descriptor (getter `0x0805b5b4`, RAM `0x240005c4`, only that getter loads it): USB 2.01 (LPM, BOS descriptor present), class 0/0/1 at device level, EP0 64 bytes, VID 0x5680, PID 0x5740, bcdDevice 0x0200, strings 1/2/3, one configuration.
- Strings (fixed, the same at both speeds): manufacturer "GHDZ Community", product "USB  PMR-171" (two spaces), serial "00000000002A", configuration "AUDIO/COM Config", interface "PMR-171 Audio Com". LANGID 0x0409.
- Configuration (getter `0x0805be60`, RAM `0x240007e4`): 273 bytes, 5 interfaces, bus powered, 100 mA. IAD 0-1 CDC: IF0 CDC ACM (AT commands), notify EP 0x82 interrupt 8 bytes interval 255; IF1 data, EP 0x01 OUT and 0x81 IN bulk 64. IAD 2-4 audio: IF2 Audio Control (UAC 1.0); IF3 streaming OUT (PC to radio), EP 0x02 iso 192 bytes, interval 1; IF4 streaming IN (radio to PC), EP 0x83 iso 192 bytes, interval 1. Both: PCM type I, 2 channels, 16 bits, one rate, 48 kHz.
- Audio topology: PC stream -> feature unit -> speaker terminal; microphone terminal -> feature unit -> selector -> PC stream.
- Two plain CDC configurations (64 and 512 byte bulk) also sit in the image: ST's CDC class defaults, not served (no getter found; medium).

## UHSDR (fork `pmr171`, as our PMR171_BOARD build has it)
- Same core and settings: OTG_FS, PA11/PA12 AF10, `basesw/ovi40-h7/Src/usbd_conf.c` matches the stock field for field. `MX_USB_DEVICE_Init()` runs on every build (`main.c` line 168), PMR171_BOARD included.
- `drivers/usb/app/usbd_desc.c`: VID 0x0483, PID 0x5732, manufacturer "UHSDR Community (based on STM Drivers)", product "USB Interface ovi40", serial "00000000002A", configuration "AUDIO/COM Config", interface "ovi40 Audio Com".
- Configuration `drivers/usb/device/class/composite/usbd_composite_desc.c`: same 5 interfaces, endpoints and 48 kHz stereo 16-bit formats.

## Next
- Trace CDC line coding and control lines, the audio path, the USB/SDR mode and run-time changes; then the doc.
