# gps-trace: the GPS module, the compass and the clock, as the stock drives them

Agent: pmr171-dev, Opus high. Call budget 44, hard: about 9 for the compass, 8 for the NMEA parser, 5 for the clock, 4 for the pulse, 4 for GPS_TRANS, 4 for the screen, 2 for the doc, the last 8 for the checks and the report. Items are in priority order: if calls run short, the last ones go undone. Written 29 Nov 2026 19:21 UTC by the coordinator. Owner's decisions: `STATUS.md` § Decisions in force. Roadmap items 39 and 42 (`docs/roadmap.md`), `docs/reports/uart-trace.md` § GPS.

## Why

The stock shows GPS time, position, speed, heading, altitude and attitude, sets its clock from GPS, and times frequency hopping from it. A GPS job in our firmware (roadmap 39) needs the module's port and sentences (uart-trace has them), the compass chip's bus and how heading is worked out, and the clock rule. Neither the GPS nor the compass is confirmed fitted on this unit; the stock's code is the guide. This job changes no code.

## Read only

- `docs/reports/uart-trace.md` § GPS (the ports, the boot probe, the module types, the sentences), `docs/hardware-reference.md` (search "MPU", "GPS", "I2C"), `docs/reports/dmr-trace.md` (search "PB5", "hop"), `docs/stock-firmware.md` rows for menu 3, HOUR/MINUTE/SECOND and HFSS.
- Stock image: `~/Work/pmr171-re/swd/dump-*/flash_2M.bin` from offset `0x20000`, linked at `0x08020000`, with `tools/stock-ana.sh` (STOCK_ANA_DIR as the coordinator names it; the folder is yours alone). Its header lists the call-graph queries: `reach`, `path` and `listing` (written under STOCK_ANA_DIR only). Use them; don't write your own. Start at the sentence strings uart-trace names and the I2C3 users near `0x0806d950`-`0x0806da64` (a guess: they may be the compass).

## What to change

Worktree `~/Work/pmr171-wt/gps-trace`, branch `gps-trace` here; the fork is not changed and nothing is built (the coordinator makes the worktree and sets the commit identity).

1. The compass and motion sensor: the bus (a hardware I2C, the soft I2C or SPI), the address and the id check, which chip the code expects (MPU6050, MPU-9250 or another), the registers it reads and how often, how heading and attitude are worked out (tilt compensation, declination, any calibration routine and where its result is kept; say where, never copy values), and what shows when the chip is absent.
2. The NMEA parser: for GGA, RMC and VTG, the fields kept and where; whether the checksum is checked; the fix flag; with the CASIC module set to GGA only, where speed and heading come from.
3. The clock: when GPS time sets the RTC (each fix, once, on a setting), the offset or time zone setting if any, and what the CAT 0x0B GPS bit (d21) reflects.
4. The pulse: confirm PB5 as the GPS pulse and what each edge drives (the hop restart, the clock, anything else).
5. GPS_TRANS (SET row, on/off): the port and format it sends on (`0x0803a768`, the 5-byte reply sender uart-trace found: whether it forwards each sentence whole), and that `S`+0x5E2 is its flag.
6. Menu 3's screen: each field, its units and format.
7. `docs/stock-firmware.md`: the GPS and compass rows, in our own words. Hardware facts go in a "Hardware facts for docs/hardware-reference.md" section of your report, not in that file.

## Leave alone

No device, no `openocd`, no flashing, no builds. `firmware/`, `pmr171/`, the fork, `docs/hardware-reference.md`, `docs/install.md`. The cellular APRS-IS path (describe nothing past what uart-trace has). Commit nothing from `vendor/` or `swd/`, no stock disassembly or byte dumps, no copied tables, no values from this unit (no position, time, compass calibration or settings from the flash backup).

## Checks

- `make -C firmware check test` unchanged.
- Run anything that can loop under `timeout`. Before handing back, list the processes in your worktree and stop yours by pid.
- Small commits, plain one-line messages, no trailers; push each (`git push -u origin gps-trace` the first time).
- Context: past about 150k tokens with work left, commit, push, list what's left in the report and stop.
- Running record: write `docs/reports/gps-trace.md` at your first commit and keep it current (findings with evidence and confidence, a Next line with the exact next step). Commit it docs-only and push it in the same command as each commit, inside a command you run anyway, never a call of its own. A usage limit can stop you without warning, and the next job carries on from your last push.

## Done when

The checks pass on the final commit. Report at `docs/reports/gps-trace.md` (at most 50 lines): commits, each item with confidence, the hardware facts, the lines for a GPS job in our firmware (the port and probe, the sentences and fields, the compass chip and its reads, the clock rule), what a device run would confirm (whether the module and compass are fitted at all), Next.

## After

The coordinator merges `gps-trace`, moves its hardware facts into `docs/hardware-reference.md`, writes the GPS job from its lines, then the next item in `STATUS.md` § Pick up here.
