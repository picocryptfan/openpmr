# app-gps: the GPS app (DIR in the stock)

Main 53335d2a (code), fork 0d807565. Written 07 Dec 2026 UTC.

- Shows: tile 3 (GPS) opens "GPS": ten rows (status with fix kind and satellites, latitude, longitude, height, speed, heading, UTC, time from GPS / the laptop / set by hand, sunrise, sunset in UTC), a 108 px compass rose (N E S W, needle on the GPS course at 3 km/h or more, caption "GPS course", else "No compass"), and the 6-character locator under it. "No GPS data" (amber) when no NMEA line in 5 s or the port is off. Redrawn once a second in bands; hold MENU or the knob goes back.
- New: gps_sun in firmware/gps (NOAA solar position, -0.833 degrees, up/down all day at the poles); ua_gps_t, ua_gps_rows, ua_gps_heading, UA_K_GPS/UA_V_GPS in firmware/uiapps; fork Pmr171Gps_Screen in pmr171_gps_glue.c (line age, the fix, the kept clock, sun times cached per date and 0.01 degree), draw_gps in pmr171_uiapps_glue.c. Reuses gps_now, gps_grid, Pmr171Gps_Now/UtcMs, the strip, text, fit. No UHSDR drawing or menu code.
- Compass: no magnetometer driver exists, so ua_gps_t.compass stays 0. A driver would need: the soft I2C bus at 0x68 (MPU-class), its I2C bypass on (INT_PIN_CFG 0x37 bit 1) to reach the AK8963-class part at 0x0C, the WIA check (0x48), continuous 16-bit mode (CNTL1 0x16), the fuse ROM's sensitivity, a hard/soft iron calibration turn by the user, tilt from the accelerometer, and the declination for true north.
- Tests: test_gps sun cases: London 20 Jun 2024, New York 21 Dec 2024, Sydney 21 Dec 2024 within a minute of almanac times (taken from memory of published tables, not looked up this job), Svalbard up/down, bad input, equator day length. test_uiapps 22742 checks, 0 failed (on 53335d2a).
- Results: pending (run pid 1840981, log folder /home/user/.claude/jobs/8d7d82b5/tmp/app-gps-2).

## Owner checks on the radio
1. The GPS tile opens the screen; with no module or antenna it says "No GPS data" within 5 s.
2. With a fix outdoors: latitude, longitude, height and the locator match a phone; sunrise and sunset match a table for today (UTC).
3. Walking or driving at 3 km/h or more: the needle and "GPS course"; standing still: "No compass".
4. Hold MENU: back to the apps, nothing of the GPS screen left drawn.
