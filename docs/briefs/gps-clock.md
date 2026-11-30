# gps-clock: the GPS time as the FT8 slot clock, and on the screen when there is no RTC

Agent: pmr171-dev, Opus high (code that runs on the radio). Call budget 40, hard: about 8 for reading, 18 for code and tests, 6 for builds, the last 8 for docs and the report. Items are in priority order: if calls run short, the last ones go undone. Written 30 Nov 2026 13:39 UTC by the coordinator. Building lane, both repositories.

## Why

FT8 and FT4 need UTC within about a second. The radio has a GPS (`docs/reports/gps.md`), but the FT8 glue takes its clock only from a link or the RTC (`pmr171_ft8_glue.c`, `clock_src()`), and whether this board's RTC runs is unknown. A radio in the field with no phone attached should still decode and send FT8 on time.

## Read only

- `docs/reports/gps.md` (items 4 and 5, Next), `docs/protocol.md` rows FT8_STATE (0x92) and FT8_CLOCK (0x93).
- The fork: `drivers/pmr171/pmr171_ft8_glue.c` (the clock part, about lines 60-120), `pmr171_gps_glue.[ch]` (`Pmr171Gps_UtcMs()`), `ui_driver.c` near the `ts.rtc_present` clock line (about 7589). Open by function.
- `firmware/oproto/oproto.h` (`enum oproto_ft8_clock`), its Python and JS twins (search `FT8_CLOCK` and the clock names).

## What to do

1. **GPS as a clock source.** A new value `OPROTO_FT8_CLOCK_GPS = 3` in C, Python, JS and `docs/protocol.md`'s FT8_STATE row. The order: a link's UTC (the user set it), then GPS while `Pmr171Gps_UtcMs()` has a fix and GPS CLOCK (id 542) is on, then the RTC, then the local count. Losing the fix falls back to the next source without a jump bigger than the drift since the last sync. Put the choice in a pure function a host test can reach (in `firmware/` if it fits, with tests: each source alone, the order, the fallback). The web app names clock 3 "GPS" where it names the others, with a test.
2. **The screen clock.** Where UHSDR draws the RTC time, show the GPS UTC when there is no RTC and the GPS has a time, so the owner sees the slot clock is right. No change when the RTC runs.
3. **Report** `docs/reports/gps-clock.md`, at most 40 lines: each item with its tests and commits, the warnings, what a device run would confirm, Next.

## Leave alone

No device calls, no new config ids, no change to the TX check or to FT8's send path beyond the clock it reads. `fixes-review` reads the send-fixes merge meanwhile; `web-drops` may run in `web/link.js` and `web/app.js`: keep your web change to the FT8 files and `web/oproto.js`'s clock names.

## Checks

On the final commits:
- `make -C firmware check test`; `make -C firmware hamlib`; `~/Work/.venv/bin/python -m pytest -q` in `pmr171/`; the web tests (`node --test web/test/`).
- `tools/build-uhsdr.sh firmware-pmr171`, then `firmware-pmr171-rx`, one at a time. Before each build, run `p=$(pgrep -o -f '^[^ ]*bash [^ ]*build-uhsdr\.sh') && timeout 1500 tail --pid=$p -f /dev/null` (a merge check may hold the lock until about 14:05 UTC). Warnings stay at 37 for `firmware-pmr171` and `firmware-pmr171-rx`, or the report names each new one; the layout, EEPROM, pin and bool-order checks pass.

## Done when

Branch `gps-clock` is pushed in both repositories, with the checks passing: worktree `~/Work/pmr171-wt/gps-clock` from local `master` (`3ed274e` or later), the fork's at `~/Work/pmr171-wt/gps-clock/uhsdr` from local `pmr171` (`9fc57bcc` or later). Hand back at most 10 lines.

## After

The coordinator merges; the next image review reads the clock choice with the rest.
