# settings-trace-4: the band lists, the TX gate, TX-EN's date stamp

Brief: `docs/briefs/settings-trace-4.md`. Stock V3.7.2 app from the SWD backup, read with `tools/stock-ana.sh` (`xref`, `jt`, `who`, `str`) and settings-trace-3's linear listing in STOCK_ANA_DIR (corrected 23 Dec 2026: the backup is V3.7.2). Nothing built, no device. `ts` is `0x2405d3a0`.

## 1. HAM_AERA's band lists and the TX gate (TX side, described only)

- RAM init (high): the startup code (`0x080303e8`) copies `0x24000000`-`0x24001e48` from flash `0x08131638`, so the lists are plain initialized data. The pick pointer `0x240003e4` starts at ITU_R3's list; the saved setting replaces it later. Each list is 18 pointers (band 0-17) to 16-byte records in flash (`0x080e61c4`-`0x080e6464`): start in Hz, width in Hz, name pointer, band index. Band 17 is "Gen", start 0 width 0.
- Bands as found, kHz, lower and upper edge (high). Same in R1, R2, R3 except where named:
  - 160m 1800-2000 (R1 1810-2000); 80m 3500-3800 R1, 3500-4000 R2, 3500-3900 R3; 60m 5332-5405; 40m 7000-7200 (R2 7000-7300); 30m 10100-10150; 20m 14000-14350; 17m 18068-18168; 15m 21000-21450; 12m 24890-24990; 10m 28000-29700; 6m 50000-54000.
  - Index 11 ("4m") 26000-28000; 12 ("2m") 118000-225000; 13 ("70cm") 300000-520000; 14 ("23cm") empty (width 0) in R1 and R3, 70000-74000 in R2; 15 2200m 135.7-137.8; 16 630m 472-479.
  - ALL: contiguous slices 1000-3500, 3500-5351.5, 5351.5-7000, 7000-10100, 10100-14000, 14000-18068, 18068-21000, 21000-24890, 24890-28000, 28000-50000, 50000-74000, 74000-118000, 118000-230000 (index 12), 400000-520000 (13), 230000-330000 (14), 330000-400000 (15), 472-479 (16). AIR is ALL with index 12 118000-134000 and 14 225000-330000 (so 134-225 MHz is outside every AIR band).
- The gate (high): the retune code (`0x080470d0` on, UHSDR's ChangeFrequency place) clears bit 2 of `ts+0x1e1` (UHSDR's `tx_disable`, bit 2 = out of range), looks the frequency up in the picked list into `ts+0xab`, then sets bit 2 again when the frequency is in neither the BAND pick's band (`ts+0xa9`) nor the found band. With split on (`ts+0x214` bit 7, from the CAT reply at `0x0803a214`) it sets bit 2 when the lookup gives 17. When `ts+0x27c` is 2 or more it sets bit 2 without a lookup (meaning not traced; low).
- 10 MHz lock (high on the code, medium on the meaning): after the band test, a frequency inside list band 4 (30 m, 10100-10150 kHz) sets bit 2 when `ts+0x5c1` is set; the text shown is "10M-DISABLE".
- Order and refusals (high): the keying path (`0x0803a26c`) keys only when the whole `ts+0x1e1` byte is 0; CAT TX (`0x0803a790`, `0x0803a87a`) answers 0xff instead when it isn't. The status text (`0x080516c4`): VSWR-HIGH first (`ts+0x5d`); then with bit 1 set, a reason from `ts+0x1ce`: 1 HIGH_VOLTAGE, 2 LOW_VOLTAGE, 4 HIGH_TEMP, else NO TX; then bit 2: OUT-BAND, or 10M-DISABLE in the 10 MHz band; else (bit 0, TX-EN off) NO TX.
- TX-EN (high): bit 0 of `ts+0x1e1`, stepped by the on/off helper at `0x08043d58`; set means TX off. So TX-EN is UHSDR's TX disable bit 0 and the region pick is the out-of-band limit, through bit 2.
- OUT-BAND-EN: its flag is not read anywhere in this gate; the gate runs on every retune (medium). Guess: picking ALL is the stock's way to transmit outside the ham bands, since ALL covers 1-520 MHz except 330-400 and gaps above. Not settled: the row's step code (Next).
- Receive: the gate touches only the TX disable byte; no receive limit (medium).
- UHSDR match: `tx_disable` bits 0 (Transmit Disable, our TX Lock) and 2 (out of band, our Region Lock with the region's list). Ours compared: our region rule takes the list per region; the stock's ITU lists also hold a wide 118-225 and 300-520 MHz span as single bands, and 26-28 MHz.

## 3. TX-EN's first-enable date stamp (high)

- Set at `0x08043d8c`: when the TX-EN row is changed to enabled (bit 0 clear), the stamp flag `ts+0x5b5` is set and the year byte `0x24017014+0x1b3` still holds 1, it reads the RTC date (`0x0802934c`, HAL_RTC_GetDate, binary) and stores year, month, day in `0x24017014+0x1b3`, `+0x1b4`, `+0x1b5`.
- `ts+0x5b5` is menu item 95 of the stock's UHSDR-style menu (`0x08042180`, 0-1): set it shows "SET", clear it shows "RESET" and writes 1 into all six bytes `+0x1b0`-`+0x1b5`, so the next enable stamps again. `+0x1b0`-`+0x1b2` is a second date of the same form (its writer not traced).
- Read by the System Info list (`0x0803fde4`, UHSDR's GetSystemInfo): rows 11 and 12 print `+0x1b0`-`+0x1b2` and `+0x1b3`-`+0x1b5` as `YY-MM-DD`.
- Saved: `0x24017014` is the stock's user-settings block (settings-trace-3: saved to sector 14 with the user block). UHSDR match: none.
- Update, 10 Dec 2026 (stock-377-3 § 1): the boot dispatcher's non-code choice writes the RTC date into `+0x1b0`-`+0x1b2` (year, month, day), sets id 40 and TX Disable (V3.7.2 ts+0x1e1 bit 0), then saves.

## Not reached

Items 2 (VOX), 4 (the scan's power, `ts+0x128`), 5 (dimming tick, GPS_TRANS) are not done. Found on the way: `ts+0x128` is reported to CAT as FT-817 EEPROM 0x79 (3, 4, 5 give 1, 2, 3; `0x0803a23c`), which looks like UHSDR's `power_level` (medium).

## Commits and checks

- `25815e5` report; `9d655db` `docs/stock-firmware.md` § 3 cells (HAM_AERA, OUT-BAND-EN, TX-EN; item 6 in part).
- Checks on `9d655db` (docs only): `make -C firmware check test` exit 0, every suite 0 failures; si5351 and flash store skipped (no `uhsdr/` in the worktree), as on the base. Budget: 40 calls; items 2, 4 and 5 not reached.

## Fork's change list (for the region-lock job)

1. Region lists keyed by region as above (bands 0-16 per region, edges in kHz), the out-of-range bit set on retune when the frequency is in no band of the picked list; the Region Lock setting (off by default) decides whether that bit refuses TX. 2. A 30 m TX block flag with its own text, off by default. 3. Refusal texts by cause: high or low voltage, high temperature, out of band, VSWR high. 4. TX Lock's first-enable date (RTC) in the user block, a reset item, and two date rows in System Info.

## What a device run would confirm

1. With TX-EN on, keying outside the picked region's bands shows OUT-BAND and stays in receive (dummy load, owner's OK). 2. ALL versus ITU_R2 at 5.4 MHz and 145 MHz. 3. The System Info date rows after enabling TX-EN with the stamp reset (made-up RTC date).

## Next

Exact next step: a settings-trace-5 job of about 35 calls: OUT-BAND-EN's step in `0x08043ce0` and its readers; VOX from the readers of `0x2405d23c` (36 code refs, all in `0x08043ce0`: find the audio path's users of `+0x70`); the scan's drive and `ts+0x128`'s writers; the PWM tick; GPS_TRANS's port (`0x0803a768`).
