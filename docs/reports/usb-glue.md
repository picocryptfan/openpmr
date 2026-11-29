# usb-glue: our USB-C device looks like the stock's to the PC

Brief `docs/briefs/usb-glue.md`. No device, nothing flashed. Fork changes under `PMR171_BOARD` (items 1, 3) or `PMR171_CAT` (item 2); the plain `firmware` build is upstream's.

## Commits
- Main `usb-glue`: `fedbdf0` usbid table and host test; `23bdaa2` hardware reference; `cd2e31a` and this report after.
- Fork `usb-glue`: `84b5e843` ids, strings, receive split, FT-817 driver back; `dcf85c89` USB/SDR setting; `aefbc5a3` its unused-variable warning (a build found it).

## Items
1. Ids and strings: `firmware/usbid/usb_ident.[ch]`, keyed by model id and variant A as `rfp_tune` is. PMR-171 row (model 6) from usb-trace: 0x5680/0x5740, "GHDZ Community", "USB  PMR-171", "PMR-171 Audio Com". Q900 (0) and TBR-119 (3) rows: unknown, PMR-171 values, `known = 0` in the code. Any other or unset model gets the PMR-171 row. Fork `usbd_desc.c`: the getters read the row on each request (any-A, as the tune glue: A is kept only in the filter glue); the device descriptor's VID/PID bytes are set in its getter. Host check `test/test_usbid.c` under `make -C firmware test`.
2. Receive split: `CDC_Receive_FS` (under `PMR171_CAT`) hands each packet to `Pmr171Cat_UsbReceive`. A5 A5 packets go to the glue's ring and `cat_rx(..., CAT_IF_USB, ...)`; every other packet, the stock's `--` packets included (that path is not traced), goes to UHSDR's FT-817 driver. The FT-817 driver is built back in, unchanged, through `drivers/pmr171/pmr171_ft817.c`, which renames its seven clashing `cat_driver.h` exports to `Ft817Cat_*` for that file only. A frame split across packets stays with `firmware/cat` until the parser is between frames (ended or dropped); better than the stock, said in the code. Replies from both go out `CDC_Transmit_FS`.
3. USB/SDR: `pmr171_usb_sdr`, config id `EEPROM_PMR171_USB_SDR` 436 (new, at the end; `EEPROM_FIRST_UNUSED` 437), default USB (receive audio). `audio_driver.c` picks I/Q or audio for the radio-to-PC stream from it under `PMR171_BOARD`, not from the TX audio source. Menu: "USB/SDR" in the configuration menu's USB CAT group, beside CAT-DIQ-FREQ-XLAT and PTT via virtual RTS.
4. `docs/hardware-reference.md` § Hardware, USB: the device and host lines; the peripheral table had OTG_HS/OTG_FS the wrong way round, fixed.

## Defaults and notes
- A partial PMR-171 frame idle 500 ms is dropped (`cat_parser_init`), so FT-817 packets are not held behind it for good.
- With the FT-817 driver back, PTT over virtual RTS runs in its loop (UHSDR's own code, through `RadioManagement_Request_TxOn`, as before); the glue's copy of it is gone. `CatDriver_CatPttActive` is either driver's CAT PTT. FT-817 clone mode (menu) works again: the glue forwards it.
- The `--` path is untraced: those packets go to the FT-817 driver.
- Both drivers send on `CDC_Transmit_FS`; a reply sent while the other's is still in flight gets USBD_BUSY and is lost, as each driver already does alone. Not seen as a problem while a PC talks one protocol at a time.
- Ids: USB may enumerate before the config store loads the model; the getters read the row per request, and unset gives the PMR-171 row, the same values.
- `audio_convolution.c` has the same I/Q choice but is not built (`USE_CONVOLUTION` off); left as upstream.
- Stock: USB/SDR is on a long press of RF. Our panel UI would need that long press mapped (`firmware/keys`) to toggle `pmr171_usb_sdr` and a status label; today it is only in the menu.

## Checks (main `cd2e31a`, fork `aefbc5a3`)
- `make -C firmware check test`: exit 0 on `fedbdf0` (no `firmware/` change after), `test_usbid: ok`.
- `tools/pinmap/check.py` (venv python): 4/4 cases pass. `tools/panelsim/check.py`: 5/5 scenes, 0 new fork warnings.
- `build-uhsdr.sh both`: 5 and 40 warnings, unchanged.
- `firmware-pmr171`: rc 0, 37 warnings (none from the FT-817 driver, its wrapper or the glue); layout, EEPROM, full pins (38 on the allow-list), SAI and both negative tests ok. First build had 38: the 38th was `audio_driver.c` unused `tx_audio_source`, fixed in `aefbc5a3`. The image holds the GHDZ strings.
- `firmware-pmr171-negtest` and `firmware-pmr171-boot`: not run to the end. The machine's load stayed near 10 of 8 threads and the script was waiting; handed back running, pid 2246986 (group 2246986), logs `build/usb-glue-logs/build5.log` (negtest) and `build6.log` (boot, ends `ALLDONE`).

## What a device run would confirm
1. `lsusb -v`: 5680:5740, "GHDZ Community", "USB  PMR-171", interface "PMR-171 Audio Com".
2. The stock PC software finds the port and talks A5 A5 CAT.
3. hamlib's FT-817 model answers (frequency, mode, PTT).
4. USB/SDR set to SDR: the radio-to-PC stream carries I/Q in receive, whatever the TX audio source.

## Next
- Read `build5.log` (pin check must fail all 5 cases) and `build6.log` (4 warnings, no USB device or flash writer linked; `ALLDONE` last); if either gave up (exit 3), run it once more. Then the coordinator merges, fork first.
