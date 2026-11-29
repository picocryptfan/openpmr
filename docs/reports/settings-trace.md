# settings-trace: the stock's SET menu and the settings with no UHSDR match

Static reading of the SWD backup's app (`0x08020000`), no device, no build. Confidence: high (read in the code), medium (one anchor or an API guess), low (guess). No values from this unit: every default below is the code's.

## Commits

- `b3cb4e3` this report; `d14f3ca` `docs/stock-firmware.md` § 3 cells (SET rows, A-CALL COUNT and DELAY, new rows Factory Reset and HAM_AERA) and gaps 1, 2 (settled for SET) and 3 (still open).
- Checks on `d14f3ca`: `make -C firmware check test` exit 0, 9 suites passing, 0 failures; si5351 and flash store skipped (no `uhsdr/` in this worktree), as on the base. HAM_AERA's region names are option labels read from the image.

## How the SET screen works (high)

An emWin list of 23 rows, three columns (number, name, value). The labels are set at `0x080919c0`; the values at `0x0804ce88` (one case per row); a step (encoder or key) goes to `0x08043ce0(row, dir)`, which calls the stock's copy of UHSDR's `UiDriverMenuItemChangeUInt8` (`0x0803f878`: pointer, min, max, default, step) or its on/off flag helper (`0x0803fb3c`). `0x08049400` takes the same 13-byte packet of values (an outside set command) and clamps each with `0x0804d6d2`; its limits agree with the menu's. Rows 0-22: KEY-LED, OUT-BAND-EN, TX-EN, KEY-VOLUME, BACKLIGHT, LED_BRIGHTNESS, HOUR, MINUTE, SECOND, FAN-EN-TEMP, FAN-AUTO, VSWR-THRESHOLD, VSWR-TUNER, TOT-TIMER, AUTO-SLEEP, VOX_EN, VOX_THRESHOLD, EX_SQL, DBM_EN, GPS_TRANS, Factory Reset, FW-VERSION, HAM_AERA. Factory Reset (YES/NO, then `0x080499a0`) and HAM_AERA (region: ALL, ITU_R1, ITU_R2, ITU_R3, AIR; default 3 = ITU_R3) are not in the manual. `ts` is at `0x2405d3a0`.

## Table (saved = the stock's config descriptor: id, default, min, max)

| Item | Stock range, step, default (menu) | Shown | Writes | Saved | UHSDR match | Fork change |
|---|---|---|---|---|---|---|
| KEY-LED | 0-1, def 0 | ON/OFF | `ts+0x24c`; expander object `0x24000b24` pin 14 (`0x0806ccf8`) | id 68 (0, 0-1) | none | new id, expander pin driver |
| KEY-VOLUME | 0-20 step 1, def 10 | `%u` | `ts.beep_loudness` (+0x244); >0 sets flags2 bit 2, re-inits the beep | id 309 (10, 0-20) | Key Beep Volume 0-21, def 10 | range 0-20; beep on iff >0 |
| BACKLIGHT | 0-5 step 1, def 0 stored (dir reversed) | 5-v (5 brightest) | `ts.lcd_backlight_brightness` (+0x1cc) | id 69 (0, 0-5) | LCD dimming level (range not read) | PD2 16-step pattern; new id |
| LED_BRIGHTNESS | 0-5, def 0 stored, reversed | 5-v | `ts+0x5c2` | id 482 (0, 0-5) | none | new field, id, PB9 pattern |
| HOUR, MINUTE, SECOND | 0-23, 0-59, 0-59 step 1 | `%u` | the H7 RTC (`HAL_RTC_SetTime`, handle `0x240021c8`) | RTC only | UHSDR's RTC items | none (menu rows) |
| FAN-EN-TEMP | 30-70 step 1, def 45 | `%u` (°C, guess) | `ts+0x5b4` | id 44 (45, 30-70) | none | new id, fan driver |
| FAN-AUTO | 0-1, def 1 | ON/OFF | `ts+0x5cd`; off sets fan level 3 | id 484 (1, 0-1) | none | same |
| VSWR-THRESHOLD | 1-10 step 1, def 1 | 1 = OFF, else `%u` | `ts.vswr_protection_threshold` (+0x455) | id 426 (1, 1-10) | VSWR Protect.threshold 1-10, def 1 (off) | none (TX side) |
| VSWR-TUNER | 150-800 step 10, def 300 | v/100 `%.1f` (1.5-8.0) | u16 at `0x24017276` | id 480 (300, 100-1000) | none | describe only (TX side) |
| TOT-TIMER | 40-61 step 1, def 60 | 61 = OFF, else `%u` | `ts+0x5b6` | id 39 (60, 40-61) | none | describe only (TX side) |
| AUTO-SLEEP | 0-15 step 1, menu def 8 | 0 OFF, else n×10 `%02d sec` | `ts.lcd_backlight_blanking` (+0x1cd): n, bit 7 when n>0 | id 177 (0, 0-255) | LCD Auto Blank, same byte, 1 s per unit | unit 10 s, show ×10 |
| VOX_EN, VOX_THRESHOLD | 0-1 def 0; 0-100 step 1 def 1 | ON/OFF, `%u` | `0x2405d23c`, `+0x70` | ids 490, 495 | none | describe only (TX side) |
| EX_SQL | 0-1, def 0 | ON/OFF | `ts+0x5d4` | id 491 (0, 0-1) | none | new id; squelch outside FM |
| DBM_EN | 0-1, def 0 | ON/OFF | `ts.display_dbm` (+0x259) | id 359 (0, 0-1) | dBm display 0-2 (off, dBm, dBm/Hz), def 0 | range 0-1 or keep 0-2 |
| GPS_TRANS | 0-1, def 0 | ON/OFF | `ts+0x5e2` | id 581 (0, 0-1) | none | new id, forwarder |
| HAM_AERA | 0-4 step 1, def 3 | region name | `ts+0x5bd` | id 34 (3, 0-4) | ours: Region | check our Region list |
| Factory Reset | 0-1 | YES/NO | byte `0x24017014+0x2e5`, then the reset | not checked | none | none |
| ABOUT › CALLSIGN | text; "NOCALL" after a block reset | text | sector 14 block (calib-format) | sector 14 | none | not traced further |

OUT-BAND-EN (flags2 bit 4, id 298) and TX-EN (`ts+0x1e1` bit 0, id 169 = UHSDR's Transmit Disable) are ours already; TX-EN's first enable also stamps the RTC date into `0x24017014+0x1b3..0x1b5` when a flag is set (medium). Ids 34, 39, 44, 68 and 69 are upstream ids for band modes and frequencies: the stock reused them, so the fork needs new ids (high).

## Hardware each drives

- BACKLIGHT: PD2 (the display backlight) by a 16-tick on/off pattern from a 6-entry table at `0x080e8768` (16, 12, 8, 4, 2, 1 of 16 on), in a tick routine at `0x0805a17c`; blanking forces PD2 low (high). The tick's rate is not traced.
- LED_BRIGHTNESS: PB9 (pin map: green LED) by the same table and routine (high); KEY-LED: expander pin 14 (`0x0805ecec`), which expander not checked (medium).
- Fan: PG12 (`HAL_GPIO_WritePin`, `0x0806d620`) by the same table, row 3 - level. Temperature from a voltage through `0x0806d660` (an NTC-style v/(2.5-v), medium), called from `0x080567b8`. On at or above FAN-EN-TEMP (or when the state byte `0x24017014` is 6, meaning unknown); off below FAN-EN-TEMP - 1 (1 °C hysteresis). FAN-AUTO on: level (t-30)/10, 3 above 69; off: level 3 (full) (high).
- AUTO-SLEEP: deadline = sysclock + 1000 ticks × n (`0x0804ffd8`); at the deadline PD2 goes off, as UHSDR's blanking does (medium).
- Clock: the H7's RTC. GPS sets it: with GPS on and a fix, `0x080562c4` writes the GPS hours, minutes and seconds (high); an outside command also sets it (`0x08058902`).
- EX_SQL: in the receive audio chain, outside FM (`0x08033eb8`), it calls `0x08031ee8`, a level squelch using RF › SQL's threshold (`ts+0x23a`) (medium-low).
- DBM_EN: UHSDR's own dBm display field (high).
- GPS_TRANS: with GPS on (`ts+0x59d` 1 or 2) each parsed sentence is passed to `0x0803a768` (`0x080603c2`); the port it sends on is not traced.

## TX side, as found (no change, no advice)

- VSWR-THRESHOLD: UHSDR's check; over the threshold (float SWR at `0x24016fc0+0x20`) 25 times running, it trips (`0x080469a8`).
- VSWR-TUNER: SWR × 100 the tuner accepts; read by the tuner code at `0x0805d6d2` (not traced).
- TOT-TIMER: seconds; counted in the once-a-second clock update (`0x080578f4` from `0x08059dd4`); past the limit while transmitting it unkeys (`0x08094370`, cat-trace) (medium on the unit).
- VOX_EN, VOX_THRESHOLD: source and hang time not traced. PA power steps (gap 3): not traced.

## A-CALL, SPLIT long, VSWR scan (partly)

- A-CALL dialog (`0x08092154`): KEY1-KEY4 texts; COUNT a spinbox 1-1000, start 1; DELAY 1-100, start 5 (emWin spinbox calls guessed by shape, medium). Text lengths, saving and what it sends: not traced.
- SPLIT long (the FM_SET dialog: T-CTSS, R-CTSS, L-Voice, L-Time) and VSWR scan (BAND, Marker, START, dialog array `0x080ec5f0`): not traced.

## What a device run would confirm

1. The PWM tick rate and that BACKLIGHT and LED_BRIGHTNESS dim PD2 and PB9. 2. The fan on PG12 and the temperature scale. 3. TOT in seconds. 4. EX_SQL in SSB and AM.

## Fork change list (for the next job)

New ids for KEY-LED, LED_BRIGHTNESS, BACKLIGHT, FAN-EN-TEMP, FAN-AUTO, TOT-TIMER, EX_SQL, GPS_TRANS, VOX pair, VSWR-TUNER (never upstream 34, 39, 44, 68, 69); a 16-step pattern driver for PD2, PB9 and PG12; fan control with the 1 °C hysteresis and levels; expander pin 14 for KEY-LED; AUTO-SLEEP at 10 s per unit; KEY-VOLUME 0-20 with beep on iff >0; DBM_EN choice; a level squelch outside FM; GPS sentence forwarder; GPS time to the RTC. Model-specific pins go in the board tables.

## Next

Trace the FM_SET and VSWR scan dialogs and A-CALL's texts and sending; the PWM tick rate; GPS_TRANS's port; VOX; PA steps.
