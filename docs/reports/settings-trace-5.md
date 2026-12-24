# settings-trace-5: OUT-BAND-EN, VOX, the VSWR scan's drive, GPS_TRANS

Brief: `docs/briefs/settings-trace-5.md`. Stock V3.7.2 app from the SWD backup, read with `tools/stock-ana.sh` and gps-trace's listing in STOCK_ANA_DIR (corrected 23 Dec 2026: the backup is V3.7.2). Nothing built, no device. `ts` is `0x2405d3a0`.

## 0. The SET list's row order (high)

- The SET screen's step code (`0x08043ce0`) and value draw (`0x0804ce88`) are each one switch on the cursor `ts+0x5b2`, case n = label row n (0 KEY-LED ... 22 HAM_AERA). The `jt` query prints a switch's targets sorted by address, not in case order; settings-trace-4's row numbers came from the sorted list. Decoded in table order: 0 KEY-LED `ts+0x24c`, 1 OUT-BAND-EN `ts+0x1e6` bit 4, 2 TX-EN `ts+0x1e1` bit 0, 3 KEY-VOLUME `ts+0x244`, 4 BACKLIGHT `ts+0x1cc`, 5 LED_BRIGHTNESS `ts+0x5c2`, 6-8 the RTC, 9 FAN-EN-TEMP `ts+0x5b4`, 10 FAN-AUTO `ts+0x5cd`, 11 VSWR-PROTECTION `ts+0x455`, 12 VSWR-TUNER `0x24017014+0x262`, 13 TOT-TIMER `ts+0x5b6`, 14 AUTO-SLEEP `ts+0x1cd`, 15 VOX_EN `0x2405d23c`, 16 VOX_THRESHOLD `0x2405d23c+0x70`, 17 EX_SQL `ts+0x5d4`, 18 DBM_EN `ts+0x259`, 19 GPS_TRANS `ts+0x5e2`, 20 Factory Reset `0x24017014+0x2e5`, 21 FW-VERSION (no step), 22 HAM_AERA `ts+0x5bd`.

## 1. OUT-BAND-EN (TX side, described only; medium)

- Step: the on/off helper (`0x0803fb3c`) toggles bit 4 (mask 0x10) of the flags halfword `ts+0x1e6`; the draw shows ON when the bit is set. Other bits of that halfword: bit 2 is changed by KEY-VOLUME's step, bits 1, 3, 6, 7 elsewhere.
- Readers of bit 4: `0x08049d40` (a band-record helper: with the bit clear, a frequency outside the band is replaced by the band's start + 3 kHz; with it set the frequency is kept), `0x08055296` and `0x080552c6` (with it set, a recalled channel's frequency from the 0x74-byte records at `0x2401773c` is used as is; clear, it goes through the region list `0x240003e4` and the per-band frequency store `0x2403402c`), and the UHSDR-style menu (`0x0804243e`).
- So it neither lifts nor widens the TX gate: the retune gate (settings-trace-4 § 1) never reads it, and OUT-BAND still refuses TX outside the picked list. It lets the VFO and recalled channels sit outside the region's bands instead of being pulled back in. Default and saving: not traced (the halfword is in `ts`; no code default found). UHSDR match: by name, TX on Out-Of-Band Freq. (`FLAGS1_TX_OUTSIDE_BANDS`, 0x2000 in our fork's `ts.flags1`), but that one lifts the TX gate; the stock's bit only stops band snapping.

## 2. VOX (medium)

- Rows: VOX_EN is the byte `0x2405d23c` (on/off), VOX_THRESHOLD `+0x70` (0-100, 0 = off). The block sits outside `ts` and the user block `0x24017014`; saving not traced (one more reference at `0x0808f9ac` not read).
- Source: the USB audio data callback (`0x0805b164`) runs the VOX path only when the TX audio source bytes `ts+0x131` or `ts+0x132` pick USB (1 or 2). With VOX_EN on it passes one byte per packet (`ldrb` of the buffer's first byte, so likely the low byte of the first sample: low) to `0x0806bf04`, which averages 50 packets into `+0x6e`; in mode 2 (`ts+0xb3`) the level is held at 0. When the USB stream state reaches 2 it sets `+0x71` (stream running).
- Keying (`0x0806bff4`, called from the main loop at `0x08059d42`): with VOX_EN on and the threshold not 0, the level over (threshold + 4) × 10, or `+0x71` set, keys TX (`0x0806bf6c(1)`: unless the PTT is already held (`ts+0xaf`), sets `ts+0x1c` to 2, keeps `ts+0x131` and forces it to 1 if 0, keys through `0x08094308`). Otherwise, after 50 ticks of `ts+0x1e8` (the clock counter; 0.5 s if it is UHSDR's 100 Hz sysclock: guess), it unkeys (`0x08094370`) and restores `ts+0x131`. Range: the averaged level is at most 255 if the byte reading holds, so thresholds above 21 could only key through the stream flag (low; a device run settles it). UHSDR match: none (UHSDR has no VOX). Closest place: its TX audio source setting (`ts.tx_audio_source`, Line/USB) and PTT handling.

## 3. The VSWR scan's drive, `ts+0x128` (TX side, described only; medium)

- `ts+0x128` is the power-level index: stepped with wrap by `0x08056c1c` over a 2-entry table at `0x080e6178` (entry 0 named FULL), then applied for the band `ts+0xab` (`0x0804caec`). Other writers: the frequency-range code (`0x08045ee2`, with `ts+0x12c` the frequency), a swap with `ts+0x255` (`0x080477b8`), and a clear at `0x08045704`. UHSDR match: `ts.power_level` (FULL = 0 in both). The scan's key/unkey helper (`0x08057234`): on start (scan flag `ts+0x5b0` set, `ts+0x142` clear) it saves the mode (7 instead when `ts+0x5d3` is set) and the power level, sets mode 2, steps the level once when it is FULL, then keys (`0x08050d6c`). On stop it unkeys when `ts+0x142` is 1, restores the mode, and steps the level back when it differs from the saved one. So it restores the user's level and mode.

## 4. GPS_TRANS (high on the row, medium on the rest)

- SET row 19's step (`0x08044048`) writes `ts+0x5e2` with the generic 0-1 helper; the draw (`0x0804d20a`) shows ON or OFF from it. So `S`+0x5E2 is this row's flag; hop start (`0x0803b108`) also sets it to 1. Default and saving not traced (no code default found). What it forwards: gps-trace § 5 (each USART2 burst whole, to the port that last sent CAT bytes).

## Fork's change list for these items

1. A "keep frequency outside bands" setting (off by default), separate from Region Lock: band changes and recalls snap to band start + 3 kHz when off. 2. VOX for USB audio: enable, threshold 0-100 (0 off), 50-packet average, hang of 50 ticks, keys only when the TX source is USB; off by default. 3. The SWR sweep keys at the low power level and restores level and mode after. 4. GPS forwarding setting, off by default, also on during hopping.

## Commits and checks

- `2a1a1b3` report (rows, OUT-BAND-EN); `c8d28e3` `docs/stock-firmware.md` § 3 cells (OUT-BAND-EN, VOX_EN, VOX_THRESHOLD, GPS_TRANS, VSWR scan); `e9dbc36` and this commit, report. Checks on `e9dbc36` (docs only after it): `make -C firmware check test` exit 0, no suite failed; si5351 and flash store skipped (no `uhsdr/` in the worktree), as on the base. 33 of 38 calls. Not traced: GPS_TRANS's and OUT-BAND-EN's defaults and saving, VOX's saving. Found on the way: the `jt` query sorts a switch's targets, so case numbers read from it are wrong (§ 0).

## Next

Exact next step: none needed for these items; a device run settles VOX's level range and hang time. What a device run would confirm: 1. OUT-BAND-EN off: tune past a band edge with the band keys, watch the frequency return to start + 3 kHz. 2. VOX on USB audio at thresholds 1, 20 and 50 (dummy load, owner's OK), and the hang time. 3. The SWR sweep's power on a meter and the level after. Before using `jt` again, read the table in order (§ 0), and recheck settings-trace-4's row numbers against § 0.
