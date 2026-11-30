# gps: position, grid and UTC from the radio's GPS

Brief `docs/briefs/gps.md`. Branch `gps` here; the fork's `gps` is unchanged at `ab611ebb` (items 2-4 not started: the call budget ran out first). 30 Nov 2026.

## Done
1. `firmware/gps` (new, C11): NMEA GGA, RMC and VTG from GP, GN, GL, GA, BD and GB; a bad or missing `*` checksum drops the line; empty fields read as absent; a fix goes stale 3 s after the last good GGA (`gps_fixed`, `gps_now`); the date from RMC rolls on at midnight from later times (month ends, leap years); speed and course from RMC (knots) or VTG (km/h); the Maidenhead grid to 4, 6 or 8 (`gps_grid`, from 1e-7 degree integers); `gps_pcas03` builds `$PCAS03,1,0,0,0,1,1,0,0,0,0,,,0,0,,,,0*33` (GGA, RMC, VTG once a second). Commit 1d24ef0. Test `build/test_gps`: the NMEA standard's GGA, RMC and VTG example lines with their published checksums; good, bad-checksum, no-checksum, cut-off and empty lines from each talker, both hemispheres; midnight rolls (year end, 29 Feb 2028, 1 Mar 2027); grids at public points (Munich JN58td, Montevideo GF15vc, 0/0, both far corners); an over-long line and noise before `$`.
   - Found while testing: truncating minutes to 1e-7 degree put 11 deg 31.000 min E one extended square off (JN58sc18 for sc28); coordinates now round to the nearest 1e-7 degree.
5. Link, codec side only: GPS 0x99 (R), stream 6 (`OPS_GPS`), cap bit 16, in `firmware/oproto`, `pmr171/pmr171/oproto.py`, `web/oproto.js`; vectors `gps`, `gps_none`, `gps_short`, `gps_grid_long`. Commits 98a3052 (code), 50f43e9 (`docs/protocol.md`), c4fb6aa (web test counts 66 to 68 good, 36 to 38 bad: they count the vectors; no assertion weakened).
   - Payload: u8 fix, u8 flags (position, altitude, speed, course, date, time), u8 sats, s32 lat and lon (1e-7 deg), s32 altitude (0.1 m), u16 speed (0.1 km/h), u16 course (0.1 deg), u16 year, u8 month, u8 day, u32 UTC ms, grid to the end (8 at most); 27-byte head.
   - Defaults chosen: "on request" is a SUBSCRIBE to stream 6 at any rate, answered by one GPS at once; rate 0 asks for one and stops the stream. This keeps one table entry per type in the Python and JS codecs. Not a control message: a listen-only client may read the position. Protocol version not bumped (the doc calls it 1.4; the coordinator's call).

## Not done (priority order)
2. Fork glue (USART2 RX PA3, UART4 TX PH13, 9600 8N1, ring in the interrupt, parse from the main loop, `$PCAS03` once at start-up).
3. Settings ids 541-543 (GPS on, clock from GPS, grid from GPS; all default on), menu lines, the RAM-only grid for FT8.
4. Clock from GPS.
5. The radio's side of 0x99 (stream 6, cap bit 16 in HELLO_ACK) and the web app's GPS panel.
- No fork build ran, so no warnings, layout, EEPROM or pin check results.

## PA3 in our image
- Not settled: `hardware/uhsdr_board*` have no PA3 or ADC2 reference (grep count 0), and the pin check passes today without PA3 on its allow list, so nothing in our image sets up or writes PA3 as a GPIO. Whether an ADC channel on PA3 is still read: for the glue job to confirm.

## Device run would confirm
1. A `$G`/`$B` line on PA3 after `$PCAS03` on PH13, and whether the module takes the 18-field form. 2. Fix, satellites and grid on the menu line against a known place. 3. Whether the board's RTC runs (`ts.rtc_present`).

## Checks
- On c4fb6aa: `make -C firmware check test` rc 0, no FAIL line (31 suites print ok); `make -C firmware hamlib` rc 0; pytest 33 passed; `node --test web/test/` 44 pass, 0 fail. No fork build (fork unchanged).

## Next
- Fork glue: new `drivers/pmr171/pmr171_gps_glue.[ch]` copying `pmr171_bt_glue.c`'s USART1 pattern (lines 40-135): USART2 RX on PA3 AF7, UART4 TX on PH13 AF8 (pin-map rows), both added to `pmr171_full_pins.h`. Tick beside `Pmr171Dec_Tick()` at `drivers/ui/ui_driver.c:7442`. Source on one new Makefile line beside line 244 (build-tidy owns the rest). Ids 541-543 after `EEPROM_PMR171_DECODER` (540) in `ui_configuration.h` (and `EEPROM_FIRST_UNUSED` to 544), entries beside `ui_configuration.c:346`, menu rows beside `ui_menu_structure.c:477`, cases beside `ui_menu.c:2711`. Grid: override `c.mygrid` at `pmr171_ft8_glue.c:184` with `gps_grid(..., 4)` while `gps_fixed` and grid-from-GPS is on. Clock: `ts.rtc_present` (`uhsdr_board.c:321`) picks the RTC (`HAL_RTC_SetTime`/`SetDate` on `hrtc`, at most once a minute, 2 s off or more) or a GPS-plus-tick clock. Link: stream 6 in `pmr171_oproto_glue.c` `streams_poll` (line 748; `sub[]` is sized `OPS_SPECTRUM + 1`) and cap bit 16 in HELLO_ACK. Then the web panel, both builds, this report.
- Later: the compass on the soft I2C.
