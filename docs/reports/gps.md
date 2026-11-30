# gps: position, grid and UTC from the radio's GPS

Briefs `docs/briefs/gps.md`, then `docs/briefs/gps-2.md` for the fork side. Branch `gps` in both repositories. 30 Nov 2026.

## Done
1. `firmware/gps` (C11): NMEA GGA, RMC and VTG from GP, GN, GL, GA, BD and GB; a bad or missing `*` checksum drops the line; empty fields read as absent; the fix goes stale 3 s after the last good GGA; the RMC date rolls at midnight; the Maidenhead grid to 4, 6 or 8; `gps_pcas03` builds `$PCAS03,1,0,0,0,1,1,0,0,0,0,,,0,0,,,,0*33`. Commit 1d24ef0, test `build/test_gps` (NMEA example lines, every talker, both hemispheres, midnight rolls, grids at public points). Found: minutes truncated to 1e-7 degree put one point a subsquare off; now rounded.
2. Port glue, fork 090b4841: new `drivers/pmr171/pmr171_gps_glue.[ch]`, USART2 RX on PA3 (AF7) and UART4 TX on PH13 (AF8), 9600 8N1 from PCLK1 (no GPS if the clock set-up gives USART2/UART4 another kernel clock, as the BT glue does for USART1). The interrupts only fill or drain a ring (512 bytes in, 64 out); `Pmr171Gps_Tick()` beside `Pmr171Dec_Tick()` in `ui_driver.c` parses at most 128 bytes a pass. `$PCAS03` goes out once, 1 s after start-up (and again when GPS is turned back on). Pins added to `pmr171_full_pins.h` as `PMR171_FULL_GPS_RX/TX`.
   - PA3 before: `MX_ADC2_Init` (basesw `adc.c`) still sets PA3 analog and converts it as ADC2 input 15; UHSDR's OVI40 read that as forward power, but the PMR-171 path takes power from `Pmr171Meters` (`radio_management.c`), so our image only reads it in the start-up "SWR bridge mod" log when no Si5351 is found. The glue sets PA3 to AF7 after that; ADC2 converting a digital pin is harmless. Nothing else in our image used PA3.
3. Settings, fork 090b4841: `EEPROM_PMR171_GPS` 541 (GPS on, default on), `EEPROM_PMR171_GPS_CLOCK` 542 (clock from GPS, default on), `EEPROM_PMR171_GPS_GRID` 543 (grid from GPS, default on); `EEPROM_FIRST_UNUSED` 544. Menu rows GPS, GPS CLOCK, GPS GRID and the read-only GPS FIX (`NN SAT AB12cd`, `NO FIX NN SAT` or `OFF`) at the end of the PMR-171 group. With grid from GPS on and a fix held, `Pmr171Ft8` sends the GPS grid's 4 characters (`Pmr171Gps_Grid`, RAM only); the stored station grid is never written. GPS off stops both ports.
4. Clock, fork 090b4841: with a fix, date and time and clock from GPS on, checked at most once a minute; the RTC (`ts.rtc_present`) is set with `HAL_RTC_SetTime`/`SetDate` only when 2 s or more off or on another day. Whether this board's RTC runs is unknown until a device run; without it, `Pmr171Gps_UtcMs()` keeps UTC from the GPS time and the tick (resynced once a minute). Nothing reads that clock yet (see Next).
5. Link: GPS 0x99 (R), stream 6, cap bit 16. Codecs, vectors (`gps`, `gps_none`, `gps_short`, `gps_grid_long`) and `docs/protocol.md`: commits 98a3052, 50f43e9, c4fb6aa. Radio side, fork 090b4841: `OP_CAPS` gains bit 16 in both images (0x12E4F receive-only, 0x16E4F full); a SUBSCRIBE to stream 6 is answered with SUBSCRIBED (rate 1 for any non-zero rate, 0 for 0) and one GPS at once; rate 1 sends one a second. The payload carries UTC moved on to the send time; a fix lost sends fix 0 with no position flags. Web, commit aa36e86: `web/gps.js` (pure, `summary()`), `web/gps-ui.js`, a GPS section in `index.html` (fix, satellites, grid, UTC; position, altitude, speed and course only inside a closed-by-default "Position" disclosure, left empty while closed), `link.js` emits `gps`. Test `web/test/gps.test.js` (4 tests, made-up places).
   - Payload: u8 fix, u8 flags, u8 sats, s32 lat and lon (1e-7 deg), s32 altitude (0.1 m), u16 speed (0.1 km/h), u16 course (0.1 deg), u16 year, u8 month, u8 day, u32 UTC ms, grid to the end (8 at most).

## Defaults chosen
- "On request" is a SUBSCRIBE to stream 6; a listen-only client may read it. Protocol version not bumped (coordinator's call).
- `$PCAS03` once at 1 s, not five times as the stock (the brief says once); a module that misses it keeps its own sentence set, and GGA alone still gives fix, grid and time.

## Checks
- Pending: see the last commit of this file.

## Device run would confirm
1. A `$G`/`$B` line on PA3 after `$PCAS03` on PH13, and that the module takes the 18-field form. 2. GPS FIX against a known place; the FT8 grid follows it. 3. Whether the RTC runs (`ts.rtc_present`) and the clock is set within 2 s. 4. The web panel's fields on a real fix.

## Docs out of date
- `web/README.md` does not list `gps.js` and `gps-ui.js`; `docs/coverage.md` row for GPS, if any.

## Next
- Feed the GPS UTC into the FT8 clock (`Pmr171Ft8_State`'s clock source) when the link gives none, and show `Pmr171Gps_UtcMs()` where the RTC line is when there is no RTC.
- Later: the compass on the soft I2C, the PB5 pulse, the hop sync.
