# stock-cmp-d: memory and links, the stock's code against ours

Job `stock-cmp`, area D, 29 Dec 2026 (UTC), on master `7bfd6cae2`. Reading only: no radio, no build, no code changed. The stock is V3.7.2 from the SWD backup (`tools/stock-ana.sh`), each routine named here read again from its instructions, not from our reports. Our own words, no copied code. `ts` = `0x2405d3a0`, d0 = a CAT frame's first data byte. "Dispatcher" is `0x08057b28` and its table `0x08057b4a`. Reached: the CAT dispatcher case by case, the USB frame parser, what we write to flash and the EEPROM, and the region band lists. Not reached: channels, USB as a computer sees it, GPS, RS232, the update from a stick (Next).

## Mistakes, most harmful first

1. **CAT 0x0C switches our radio off; on the stock it only sends it to sleep, and the same command wakes it.** The stock (`0x0806d374`) ignores d0. Each 0x0C turns over the byte `ts+0x5d7`: asleep, the backlight (PD2) stays dark (`0x0805a17c` reads the byte) and expander 0 pin 3, which our reports take for the speaker amplifier, goes low. The next one puts both back. The routine has no power-off in it: the processor runs on and still takes CAT. Ours: d0 = 0 saves and cuts the power (`cat_dispatch.c:315`, `glue_power_off`), and d0 = 1 does nothing. `docs/reports/cat-fill.md` says the stock's routine was read only in part and not matched.
   - A user notices: Hamlib's PMR-171 driver sends 0x0C 00 for "power off" and 0x0C 01 for "power on". On ours the first can't be undone from the computer: someone has to press POWER. On the stock either one wakes a sleeping radio (and either one puts a waking radio to sleep).
   - How sure: high for both sides. What pin 3 does is taken from `docs/hardware-reference.md`, which marks it a guess.
   - Smallest mend: the owner's choice first, since a real power-off over CAT may be wanted. As the stock: d0 = 0 darkens the screen and mutes the speaker, d0 = 1 wakes, any key wakes. Until then, one line in `docs/protocol.md` that 0x0C 00 needs a hand on the radio afterwards.
2. **CAT 0x33 is the USB audio or I/Q switch, and ours ignores it.** The stock stores d0 + 1, held to 1-5, in `ts+0x131`, the sound source (`docs/reports/stock-377-7.md`: 1 USB audio, 2 USB I/Q), and redraws the USB / SDR item. Its frequency command (`0x08052f1c`) tests the same byte for 2 to take off the I/Q shift. Ours keeps the byte as an "untraced" value that nothing reads (`pmr171_cat_glue.c:895`, `:922`) and gives it back in 0x2E's last byte, so a program believes the switch was made. Our own setting for it exists: `pmr171_usb_sdr` (Settings row `ST_R_USB_SDR`).
   - A user notices: a program that sends 0x33 01 to get I/Q still gets receive audio, and 0x2E tells it that it has I/Q. Which programs send it is not known.
   - How sure: high for the byte, its values 1 and 2, and that ours does nothing.
   - Smallest mend: 0x33 0 and 1 set `ST_R_USB_SDR` (audio, I/Q), refused while transmitting, and 0x2E byte 29 reads the setting, not the kept byte. Values 2 and up: leave alone.
3. **CAT 0x1D can't reach the stock's last three band slots.** The stock takes d0 1-11 as slots 0-10 and 12 and up as that number, and the routine (`0x08051ea4`) accepts slots to 16. Ours stops at 13 (`cat_dispatch.c`, `band_rows`). By the lists below, 15 is 2200 m and 16 is 630 m with ITU region 1, 2 or 3 chosen, and 14 is 4 m in region 2.
   - A user notices: a program's button for 630 m, 2200 m or region 2's 4 m does nothing, though the reply looks normal.
   - How sure: high for the numbers accepted, medium for what the stock shows after it (the slot's stored frequency was not followed).
   - Smallest mend: rows for 14, 15 and 16 by region, only for the bands our own band list has.

## What to learn from the stock

- **Its band lists, open until now** (`docs/reports/settings-trace-3.md`, Next), can be read without a radio: the start-up copies its RAM tables unpacked from `0x08131638` to `0x24000000`. Each list holds 18 (start, width) pairs. In kHz, all three ITU lists: 60 m 5332-5405, 30 m 10100-10150, 20 m 14000-14350, 17 m 18068-18168, 15 m 21000-21450, 12 m 24890-24990, 10 m 28000-29700, 6 m 50000-54000, slot 11 26000-28000, slot 12 118000-225000, slot 13 300000-520000, slot 15 135.7-137.8, slot 16 472-479. By region, 160 m: region 1 1810-2000, regions 2 and 3 1800-2000. 80 m: 3500 to 3800, 4000, 3900 (regions 1, 2, 3). 40 m: 7000 to 7200, 7300, 7200. Slot 14: 70000-74000 in region 2, empty in the others. ALL and AIR have no gaps from 1 to 118 MHz; slot 11 is 74000-118000 there. They are tuning slots: a slot is wider than the band it is named for on 2 m and 70 cm. Whether the stock's transmit check reads them was not followed.
- **So slot 11 is not 4 m** in any list. The comment in `cat_dispatch.c` ("Band 11 (4 m)") and the "4 m slot" line of `docs/stock-firmware.md` are wrong; that no CAT number reaches slot 11 is right.
- **What CAT 0x02 and 0x07 do around the broadcast radio.** 0x02 d0 = 0 opens it, and 0x02 d0 = 1 and 2 move its frequency and are answered with it; with it open, 0x07 01 (the unkey) closes it. Ours has a RADIO screen but none of this. No loss for programs that only key and unkey.
- **Two frames close together.** The stock holds one command, and a second frame that comes before the main loop has run the first replaces it. Ours runs both. A program written for the stock leaves gaps, so nothing to change; a reason not to copy the stock here.

## Table

| Item | Ours | The stock's | Verdict |
|---|---|---|---|
| USB frame: four A5, LEN, checksum over LEN to data; five bytes or fewer skipped | `cat_proto.c` | `0x0803ba64` | same |
| A frame split over two USB packets | put together | `0x0803ba64`: lost, its state ends with the packet | different on purpose (`cat-resync.md`) |
| Two commands before the main loop runs | both run | `0x080945e0`: the newer replaces the older | different on purpose (ours is the better one; no report decides it) |
| Echo of a set command | the frame's own length | dispatcher end: the length of the last built reply | different on purpose (`cat-trace.md`) |
| 0x07 key and unkey, their reply | `cat_dispatch.c:283` | cases 0, 1 | same |
| 0x02, 0x03, 0x04, 0x05: broadcast radio | echo or nothing | cases 3-5, `0x080579ac`, `0x080528b8` | different on purpose (`cat-parity.md` item 5, left open) |
| 0x09 both VFOs' frequencies, receive | `glue_set_freq` | `0x08052f1c`: both VFOs of the band in use | same |
| 0x09, 0x0A while transmitting | ignored, echoed | `0x08052f1c`, `0x08054f28`: no transmit check, taken | different on purpose (review-fixes, tx-vu-2) |
| 0x0B's 24 bytes, their order and offsets | `cat_status.c`, `glue_fill_status` | `0x08052fb8` | same |
| 0x0C | off for good | `0x0806d374`: sleep and wake | **mistake 1** |
| 0x1D numbers 1-13 | `band_rows` | case 0x1D, `0x08051ea4` | same |
| 0x1D numbers 14-16 | nothing | slots 14-16 | **mistake 3** |
| 0x23, 0x24: 21 - d0 in 1-20, 31 - d0 in 1-30 | `cat_dispatch.c:361-364` | cases 0x23, 0x24 | same (31 as "off" is ours) |
| 0x28: d0/5 of 20 steps, or d0/10 of 10 | `cat_power_step` | case 0x28 | same |
| 0x28 on 2 m and 70 cm, high range | sets the step | case 0x28 with `0x0804ee70`: changes nothing | different, no decision found (harmless) |
| 0x29, 0x2A: d0 - 60, 0-120 | +/-60 steps | cases 0x29, 0x2A | same (the step's 20 Hz not proven here) |
| 0x2C: steps the range when d0 names the one in use | the scale of 0x28 and of the power bar only | case 0x2C: the real range; ignored while keyed and on 2 m and 70 cm | different, no decision found (harmless: ours moves no power) |
| 0x33 | kept, read by nothing | case 0x33, `ts+0x131` | **mistake 2** |
| 0x53, 0x66, 0x67: model number 0-7 | `cat_dispatch.c:415-437` | cases 0x53, 0x66, 0x67 | same |
| 0x54: region 0-3 and its reply | `glue_region` | case 0x54, table `0x080e6198` (5 entries) | same |
| 0x54: region 4 (AIR) | refused | taken | different on purpose (comment at `glue_region`) |
| 0x55-0x64: ids, which carry + 100, reply byte | `cat_cal_id`, `cat_cal_offset` | `0x08058970`, `0x08058a36`, get `0x08048e10`, set `0x08049010` | same (0x62 carries it on both ways) |
| 0x61 to 0x63: +/-1499, +/-100, 0-200 | Settings rows' clamps | `0x08049010` cases 7, 5, 6 | same |
| 0x55-0x64: how long a set lasts | until power-off | saved with the settings | different on purpose (`docs/protocol.md`) |
| 0x43, 0x45, 0x50, 0x51, 0x65 | echo, or nothing for 0x50 | own handlers | different on purpose (`cat-unknown.md`, `cat-0x45-rxlo.md`) |
| 160 to 10 m edges by region, but 60 m | `txpolicy_plans.c` | lists above | same |
| 60 m in the ITU regions | 5351.5-5366.5 | 5332-5405 | different on purpose (ITU Article 5, cited in the plan) |
| 6 m, region 1 | 50-52 MHz | 50-54 MHz | different on purpose (same) |

Counts: same 13, different on purpose 10, mistake 3, different with no decision found 2, not known 0. What was not read is under Next, not counted.

## The way back to the stock: nothing of ours found in its path

- **Serial EEPROM, never written.** Every UHSDR routine that writes or probes it is left out of our build (`serial_eeprom.c`, `config_storage.c`, `#ifndef PMR171_BOARD`), and the bus driver refuses any write to addresses 0x50-0x57 beyond the two address bytes of a read (`softi2c_refused`). The codec, expanders, Si5351, broadcast chip and tuner go through that same driver.
- **Flash sectors 0, 14 and 15, never erased or written.** The settings store goes through `Flash_Erase`, which asks `pmr171_flash_sector_writable`, and the channel store takes only 12 and 13. The updater's guard takes 1-11, or in its go-back-to-stock mode 1 to the model's last stock sector (`fw_guard_sector`, `fw_stock_sector`). The RAM programmer asks the same guard before each erase (`fw_hw_sector_ok`, `fwprog_main.c`). The settings store's guard allows 12 and 13 only (`pmr171_flash_guard.h`; its test tries every sector), and the programmer's refuses 0 and everything from 12 up in both modes.
- **What stays behind:** our store in sectors 12 and 13. The stock's code holds no address in them; its flash addresses start at sector 14. Option bytes: nothing of ours writes them (`fwprog` only reads the bank-swap bit).
- **Bluetooth module:** ours sends the stock's own set-up commands, and the stock asks for the name and writes its own at each start. Whether the module keeps other settings through power-off is not known.

## Docs this makes out of date (not changed here)

- `docs/stock-firmware.md`: the "4 m slot" line, 0x33 "unknown 1-5 item", and 0x0C (not described). `docs/reports/bw-cat-trace.md` line 27 and `cat-fill.md`'s 0x0C lines. In code, the comments at `band_rows`, `cwpanel.h:22` and `pmr171_cat_glue.c:895`.

## Next (not reached)

1. CAT rows not compared: the receive levels 0x0D-0x17 against `firmware/rxpanel/rxpanel.c`, the filter 0x18, tones 0x26, the CW panel 0x2F-0x37 against `cwpanel.c` (all but 0x33), 0x2E's order, the clock 0x52, channels 0x40, 0x41, 0x44, and 0x08. The dispatcher's side of each: 0x0E is d0 + 50 held to 50-80; 0x10 d0 - 1; 0x11, 0x12, 0x14 d0 - 20; 0x13 0-100, or 0-48 with `ts+0x1f` set; 0x26 0-56, 0-56, 0-2; 0x30 0-15; 0x31 d0 x 10 in 400-2000; 0x32 0-50, drawn as x 40; 0x35 5-48; 0x37 1-50 x 1000.
2. The RIT step in Hz (`ts+4`), and who reads it. The FT-817 commands the stock answers, against `cat_driver.c`.
3. Defaults (`0x08095580`) against ours, and whether the stock's transmit check reads the band lists.
4. Channels as stored (`docs/reports/calib-format.md`) and as the stock clamps them on 0x40 (`0x08055d3c`, `0x0804e050`).
5. USB descriptors and the sound streams (`usb-trace.md`), GPS (`gps-trace.md`), RS232 at 9600 (`0x08093e60`), the update (`usb-update.md`) against ours.
