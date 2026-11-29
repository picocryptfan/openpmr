# settings-trace-5: OUT-BAND-EN, VOX, the VSWR scan's drive, GPS_TRANS

Brief: `docs/briefs/settings-trace-5.md`. Stock V3.7.6 app from the SWD backup, read with `tools/stock-ana.sh` and gps-trace's listing in STOCK_ANA_DIR. Nothing built, no device. `ts` is `0x2405d3a0`.

## 0. The SET list's row order (high)

- The SET screen's step code (`0x08043ce0`) and value draw (`0x0804ce88`) are each one switch on the cursor `ts+0x5b2`, case n = label row n (0 KEY-LED ... 22 HAM_AERA). The `jt` query prints a switch's targets sorted by address, not in case order; settings-trace-4's row numbers came from the sorted list. Decoded in table order: 0 KEY-LED `ts+0x24c`, 1 OUT-BAND-EN `ts+0x1e6` bit 4, 2 TX-EN `ts+0x1e1` bit 0, 3 KEY-VOLUME `ts+0x244`, 4 BACKLIGHT `ts+0x1cc`, 5 LED_BRIGHTNESS `ts+0x5c2`, 6-8 the RTC, 9 FAN-EN-TEMP `ts+0x5b4`, 10 FAN-AUTO `ts+0x5cd`, 11 VSWR-PROTECTION `ts+0x455`, 12 VSWR-TUNER `0x24017014+0x262`, 13 TOT-TIMER `ts+0x5b6`, 14 AUTO-SLEEP `ts+0x1cd`, 15 VOX_EN `0x2405d23c`, 16 VOX_THRESHOLD `0x2405d23c+0x70`, 17 EX_SQL `ts+0x5d4`, 18 DBM_EN `ts+0x259`, 19 GPS_TRANS `ts+0x5e2`, 20 Factory Reset `0x24017014+0x2e5`, 21 FW-VERSION (no step), 22 HAM_AERA `ts+0x5bd`.

## 1. OUT-BAND-EN (TX side, described only; medium)

- Step: the on/off helper (`0x0803fb3c`) toggles bit 4 (mask 0x10) of the flags halfword `ts+0x1e6`; the draw shows ON when the bit is set. Other bits of that halfword: bit 2 is changed by KEY-VOLUME's step, bits 1, 3, 6, 7 elsewhere.
- Readers of bit 4: `0x08049d40` (a band-record helper: with the bit clear, a frequency outside the band is replaced by the band's start + 3 kHz; with it set the frequency is kept), `0x08055296` and `0x080552c6` (with it set, a recalled channel's frequency from the 0x74-byte records at `0x2401773c` is used as is; clear, it goes through the region list `0x240003e4` and the per-band frequency store `0x2403402c`), and the UHSDR-style menu (`0x0804243e`).
- So it neither lifts nor widens the TX gate: the retune gate (settings-trace-4 § 1) never reads it, and OUT-BAND still refuses TX outside the picked list. It lets the VFO and recalled channels sit outside the region's bands instead of being pulled back in. Default and saving: not traced (the halfword is in `ts`; no code default found).
- UHSDR match: by name, TX on Out-Of-Band Freq. (`FLAGS1_TX_OUTSIDE_BANDS`, 0x2000 in our fork's `ts.flags1`), but that one lifts the TX gate; the stock's bit only stops band snapping.

## Next

Exact next step: VOX from the readers of `0x2405d23c` and `+0x70`.
