# gps: position, grid and UTC from the radio's GPS, on the screen and over the link

Agent: pmr171-dev, Opus high (a new serial port, pins and a link type). Call budget 45, hard: about 6 for reading, 24 for code and tests, 6 for builds, the last 9 for docs and the report. Items are in priority order: if calls run short, the last ones go undone. Written 30 Nov 2026 12:17 UTC by the coordinator. Building lane, both repositories.

## Why

Roadmap 39: the stock reads GPS only for a screen, the clock and the hop sync, parses GGA alone and never checks the checksum (`docs/reports/gps-trace.md`). Ours parses it properly, gives the grid locator FT8 and APRS need, sets the clock, and sends position and time to the phone or laptop, which the owner wants to control everything from.

## Read only

- `docs/reports/gps-trace.md` (54 lines; § Lines for a GPS job), `docs/reports/uart-trace.md` (USART2 and UART4), `docs/pin-map.md` rows PA3 and PH13, `docs/protocol.md` § links and the last types.
- `firmware/oproto/`, `firmware/ft8/` (the station grid), `firmware/decrx/` for the module and test style.
- The fork: `drivers/pmr171/pmr171_bt_glue.c` (how USART1 is read: copy its pattern), `pmr171_oproto_glue.c`, `pmr171_ft8_glue.c` (the station), `ui_configuration.h` (ids at the end), UHSDR's RTC code, open by function.

## What to do

Worktree `~/Work/pmr171-wt/gps`, branch `gps` here from local `master` (`854f9c4` or later), the fork at its `uhsdr/` on branch `gps` from local `pmr171` (`ab611ebb` or later); the coordinator makes both and sets the identity. Fork changes under `PMR171_BOARD`.

1. **`firmware/gps`** (new, portable C11, host-tested): an NMEA line parser for GGA, RMC and VTG from any talker (`GP`, `GN`, `GL`, `GA`, `BD`, `GB`), the `*` checksum checked (a bad or missing one drops the line), fields that may be empty, a fix state that goes stale after 3 s with no good GGA, the Maidenhead grid to 6 and 8 characters, and the `$PCAS03` command that turns on GGA, RMC and VTG at one a second. Tests: good, bad-checksum, empty-field and cut-off lines from each talker, both hemispheres, the date roll at midnight, grids at known points (use made-up places and public reference points only).
2. **Fork glue:** USART2 receive on PA3 and UART4 transmit on PH13, 9600 8N1, set up as the stock does (uart-trace). The interrupt only puts bytes in a ring; lines are parsed from a tick the main loop already has, never in the interrupt. Send `$PCAS03` once after start-up. The pin check must pass with both pins in our image: say in the report whether anything in our image used PA3 before (UHSDR's OVI40 reads it as an ADC input).
3. **Settings,** new config ids from 541 at the end (aprs-rx, not merged yet, takes none): GPS on/off (default on), clock from GPS (default on), grid from GPS (default on). With grid from GPS on and a fix held, FT8 and anything else that reads the station grid gets the GPS grid, held in RAM only: the store is never written by GPS. Menu entries in the PMR-171 group, plus a read-only line with fix, satellites and the 6-character grid.
4. **Clock:** with a fix and clock from GPS on, set UHSDR's clock to the GPS UTC, at most once a minute and only when it's off by 2 s or more. If the board has no RTC crystal UHSDR can use, say so and keep a clock from the GPS time and the tick instead.
5. **Link:** a GPS type at 0x99 (`aprs-rx` takes 0x98 and capability bit 15, not merged yet: take bit 16), sent once a second while a link has it on, and on request: fix, satellites, latitude and longitude, altitude, speed, course, UTC date and time, grid. Vectors in `vectors.json`, the Python and JS codecs and their tests, and a small GPS panel in the web app (fix, grid, UTC, satellites; position shown only when the user opens it).
6. **Report** `docs/reports/gps.md`, at most 50 lines: each item with its tests and commits, the new ids and defaults, the warnings, what a device run would confirm, Next (the compass on the soft I2C is a later job).

## Leave alone

- No device calls. The compass and motion sensor, the PB5 pulse and the hop sync (later jobs). The TX check, `firmware/txpolicy`, the receive-only image's TX refusal. `build-tidy` is running in the fork's Makefile and `pmr171_vox_glue.[ch]`: keep out of those, except adding your new source file to the Makefile's list.
- No position, time or other data captured from this unit in any file, commit, test or report.

## Checks

On the final commits:
- `make -C firmware check test`; `make -C firmware hamlib`; `~/Work/.venv/bin/python -m pytest -q` in `pmr171/`; the web tests (`node --test web/test/`).
- `tools/build-uhsdr.sh firmware-pmr171`, then `firmware-pmr171-rx`, one at a time. Before each build, run `p=$(pgrep -o -f '^[^ ]*bash [^ ]*build-uhsdr\.sh') && timeout 1500 tail --pid=$p -f /dev/null`. The warnings stay at `tools/warnings-baseline`, or the report names each new one; the layout, EEPROM and pin checks pass.
- Run anything that can loop under `timeout`. Before handing back, list the processes in your worktree and stop yours by pid.
- Small commits, plain one-line messages, no trailers; push each, in both repositories. Keep `docs/reports/gps.md` current from your first commit (a Next line with the exact next step), pushed with your commits.

## Done when

Branch `gps` is pushed in both repositories with the checks passing. Hand back at most 10 lines.

## After

The coordinator merges (fork first), then the next item in `STATUS.md`.
