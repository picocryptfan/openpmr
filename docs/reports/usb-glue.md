# usb-glue: our USB-C device looks like the stock's to the PC

Brief `docs/briefs/usb-glue.md`. No device, nothing flashed. Fork changes under `PMR171_BOARD` (items 1, 3) or `PMR171_CAT` (item 2); the plain `firmware` build is upstream's.

## Commits
- Main: (filled at the end)
- Fork: (filled at the end)

## Items
1. Ids and strings: `firmware/usbid/usb_ident.[ch]`, keyed by model id and variant A as `rfp_tune` is. PMR-171 row (model 6) from usb-trace: 0x5680/0x5740, "GHDZ Community", "USB  PMR-171", "PMR-171 Audio Com". Q900 (0) and TBR-119 (3) rows: unknown, PMR-171 values, `known = 0` in the code. Any other or unset model gets the PMR-171 row. Fork `usbd_desc.c`: the getters read the row on each request (any-A, as the tune glue: A is kept only in the filter glue); the device descriptor's VID/PID bytes are set in its getter. Host check `test/test_usbid.c` under `make -C firmware test`.
2. Receive split: `CDC_Receive_FS` (under `PMR171_CAT`) hands each packet to `Pmr171Cat_UsbReceive`. A5 A5 packets go to the glue's ring and `cat_rx(..., CAT_IF_USB, ...)`; every other packet, the stock's `--` packets included (that path is not traced), goes to UHSDR's FT-817 driver. The FT-817 driver is built back in, unchanged, through `drivers/pmr171/pmr171_ft817.c`, which renames its seven clashing `cat_driver.h` exports to `Ft817Cat_*` for that file only. A frame split across packets stays with `firmware/cat` until the parser is between frames (ended or dropped); better than the stock, said in the code. Replies from both go out `CDC_Transmit_FS`.
3. USB/SDR: `pmr171_usb_sdr`, config id `EEPROM_PMR171_USB_SDR` 436 (new, at the end; `EEPROM_FIRST_UNUSED` 437), default USB (receive audio). `audio_driver.c` picks I/Q or audio for the radio-to-PC stream from it under `PMR171_BOARD`, not from the TX audio source. Menu: "USB/SDR" in the configuration menu's USB CAT group, beside CAT-DIQ-FREQ-XLAT and PTT via virtual RTS.
4. `docs/hardware-reference.md` § Hardware, USB: the device and host lines; the peripheral table had OTG_HS/OTG_FS the wrong way round, fixed.

## Next
- Build `tools/build-uhsdr.sh both` on the fork commit, then the checks.
