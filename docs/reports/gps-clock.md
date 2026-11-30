# gps-clock: the GPS time as the FT8 slot clock, and on the screen when there is no RTC

Brief `docs/briefs/gps-clock.md`. Branch `gps-clock` here (from master 3d07e7e) and in the fork (from pmr171 9fc57bcc).

## Done

1. GPS as a clock source. Commits fd4ea39 (here), 8469bc83 (fork).
   - `OPROTO_FT8_CLOCK_GPS = 3` in `oproto.h`; Python `FT8_CLOCK_LOCAL/RTC/LINK/GPS` and `FT8_CLOCKS` (there were no clock names in Python before); `web/oproto.js` `FT8_CLOCKS[3]` is "GPS"; `docs/protocol.md` FT8_STATE row.
   - The choice is `fx_clock_pick()` in new `firmware/ft8/fx_clock.[ch]` (pure, host-tested): link, then GPS, then RTC, then the local count. While a link or GPS is the source it records the offset and the time ("the sync"). Losing GPS with no RTC: the local count goes on from the last GPS offset (no jump). Losing GPS with an RTC: the offset moves toward the RTC's by at most 100 ppm of the time since the sync (`FX_CLOCK_PPM`), and once within that it is the RTC's alone. Offsets are compared the short way round midnight.
   - Fork: `Pmr171Gps_ClockSync()` gives the last GPS sync (UTC and tick) only while the port runs, GPS and GPS CLOCK are on and `gps_now` reports a fix; `clock_src()` in the FT8 glue feeds link, GPS and RTC into `fx_clock_pick()`. A `_Static_assert` ties the ids to `oproto.h`. The send path still reads the same `clock_src()` offset: no other change there.
   - Tests: `firmware/test/test_fxclock.c` (each source alone, the order, GPS lost with and without an RTC, the 100 ppm walk and hand-over, midnight, the fix back, link over GPS); `pmr171/tests/test_oproto.py::test_ft8_clock_sources`; `web/test/ft8.test.js` (clock 3 is "GPS").
2. The screen clock, fork 8469bc83: in `ui_driver.c`'s RTC line, with no RTC and `Pmr171Gps_UtcMs()` holding a time, the GPS UTC is drawn at `RTC_IND` as `HH:MM:SS`. Unchanged when the RTC runs. PMR-171 builds only (`PMR171_CAT` and `PMR171_BOARD`).

## Defaults chosen

- 100 ppm as the drift bound: above a plain crystal's 20 to 50 ppm, so the walk never outruns the real drift by much. A 2 s RTC difference (the most the GPS glue leaves it) is reached in about 5.5 hours.
- With GPS lost and no RTC the source reads 0 (the local count), though it carries the GPS offset.
- The screen shows the GPS clock once it has been set, also after the fix is lost (it counts on from the tick, as `Pmr171Gps_UtcMs()` does).

## Checks

On fd4ea39 and fork 8469bc83: `make -C firmware check test` passed (fw exit 0, `fxclock: all passed`); `make -C firmware hamlib` 33 of 33 (6 answers differ from the radio, as before); pytest in `pmr171/` 35 passed; `node --test web/test/` 57 of 57. `tools/build-uhsdr.sh firmware-pmr171` and `firmware-pmr171-rx` rc 0, layout, EEPROM, pin and bool-order checks ok.

## Warnings

37 in each image, as before: none new.

## Device run would confirm

1. FT8_STATE reads clock 3 with a fix and GPS CLOCK on, 1 or 0 with it off. 2. Decodes on time with no link and no RTC. 3. Covering the antenna: no step in the slot clock. 4. The screen's `HH:MM:SS` at `RTC_IND` with no RTC, and that nothing else draws there on the PMR-171 layout.

## Next

- The coordinator merges both branches; the next image review reads `fx_clock_pick()` and `Pmr171Gps_ClockSync()`.
- `sync_ms` is 32-bit: a fallback to the RTC still walking 49.7 days after the sync would start its walk again (it is done within hours for any difference the GPS glue leaves).
