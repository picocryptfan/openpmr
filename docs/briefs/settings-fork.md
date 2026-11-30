# settings-fork: the stock's lights, fan, sleep and key beep as settings in our firmware

Agent: pmr171-dev, Opus high. Call budget 60, hard: about 12 for `firmware/lights` and its tests, 14 for the new ids and menu entries, 10 for the drivers (pattern tick, KEY-LED, fan), 6 for AUTO-SLEEP and KEY-VOLUME, the last 18 for the builds, the checks and the report. Written 29 Nov 2026 18:55 UTC, brought up to date 30 Nov 2026 08:37 UTC by the coordinator. Owner's decisions: `STATUS.md` § Decisions in force. Roadmap items 22, 25 and 37 (`docs/roadmap.md`), `docs/reports/settings-trace.md` § Fork change list. Config ids 495-504 are yours (494 was the last id taken on 30 Nov 2026); take only what you need, from 495, and say in the report which you used.

## Why

Release 0.5 keeps every stock setting. settings-trace found what the SET menu's receive and display items do: three lines dimmed in software from one 6-level, 16-step table (the backlight on PD2, the green LED on PB9, the fan on PG12), KEY-LED on an expander pin, a fan rule with 1 °C hysteresis, AUTO-SLEEP on UHSDR's own blanking in 10 s steps, and a key beep that is on whenever its volume is above 0. Ours has none of them yet.

## Read only

- `docs/reports/settings-trace.md` (all of it, 70 lines), `docs/stock-firmware.md` § 3 (the SET rows), `docs/reports/adc-meters.md` (the temperature reading the fan needs), `docs/reports/expander-bus.md` (the expander writes our image allows), `docs/pin-map.md` rows PD2, PB9, PG12.
- `firmware/` for the module and test style; `firmware/eepromcal/eepromcal.c` (the import table).
- Fork, branch `pmr171`: UHSDR's LCD auto blank, key beep (`beep_loudness`) and dBm display code, `ui_configuration.[ch]` (how usb-glue added config id 436 at the end), `drivers/pmr171/pmr171_full_pins.h`, `drivers/pmr171/pmr171_expander_glue.c`, open by function.

## What to change

Worktree `~/Work/pmr171-wt/settings-fork`, branch `settings-fork` here from local `master` (`221ee9c`), the fork at its `uhsdr/` on branch `settings-fork` from local `pmr171` (`14f82dea`: `store-grow` and `link-fixes` merged, their merge check still running; the coordinator tells you if it fails). The coordinator makes both and sets the commit identity. Fork changes under `PMR171_BOARD`; the plain `firmware` build stays as upstream.

1. `firmware/lights` (new, host-tested): the 6-level table as the stock's duty steps (16, 12, 8, 4, 2 and 1 of 16 on), a tick function giving each line's state for its level, the fan rule (on at or above FAN-EN-TEMP, off below it less 1 °C; FAN-AUTO on: level from the temperature as the stock steps it, off: full) and an unknown-temperature input that runs the fan. Lines and pins come from a table keyed by model id and board variant (TBR-119 and Q900 rows unknown, the PMR-171's for now). Host tests: each level's pattern, the hysteresis both ways, the unknown case.
2. Fork, new config ids 495-504 (yours: 505-512 are `settings-tx`'s, 513-522 broadcast FM's; no existing id or default changes): KEY-LED, LED_BRIGHTNESS, BACKLIGHT, FAN-EN-TEMP and FAN-AUTO, each with the stock's range, step and default (settings-trace's table), and menu entries in a PMR-171 group. The stock reused upstream ids 34, 39, 44, 68 and 69 for its own settings: ours keeps UHSDR's meanings for them, and a host test checks the import table takes none of those five stock ids. The menu walk (`MENU_READ`, `firmware/menuwalk`) lists the new entries and SET_VALUE and SET_STEP reach them, as `bt-link` did for ids 492-494.
3. Fork drivers: the pattern from a tick the main loop already has (the stock's tick rate is not traced: pick one with no visible flicker, say which and why), PD2 kept under UHSDR's blanking, PB9 and PG12 put on the full image's allow-list only where the driver sets them up; KEY-LED on expander pin 14 through the expander glue (find which expander from expander-bus; if unknown, leave KEY-LED's driver out and say so); the fan from adc-meters' temperature, or held at the unknown-temperature rule if that reading isn't merged yet.
4. AUTO-SLEEP onto UHSDR's LCD auto blank (id 177) with the stock's range and 10 s step; KEY-VOLUME 0-20 with the beep on whenever it is above 0, as the stock does. DBM_EN is UHSDR's own dBm display: check its menu entry matches the stock's choice and change only the label if not.
5. `docs/hardware-reference.md`: one line each for PD2, PB9 and PG12 as our firmware drives them.

## Leave alone

No device, no `openocd`, no flashing. `firmware/txpolicy/` and every TX-side setting: TOT-TIMER, VOX, VSWR-THRESHOLD, VSWR-TUNER, OUT-BAND-EN, TX-EN and HAM_AERA stay as they are (`settings-tx` takes those next, in the same files). `fm-review` reads broadcast FM and the store meanwhile, read only. EX_SQL, GPS_TRANS, GPS time to the RTC and Factory Reset (not traced far enough, or no driver yet). The config store code, sectors 0, 14 and 15 and the serial EEPROM. Commit nothing from `vendor/` or `swd/`, no stock disassembly or byte dumps, no values from this unit.

## Checks

- `make -C firmware check test`, the new tests included; `make -C firmware hamlib`; `~/Work/.venv/bin/python -m pytest -q` in `pmr171/`; `~/Work/.venv/bin/python -I tools/panelsim/check.py` passes; the web tests (`web/test`).
- `tools/build-uhsdr.sh firmware-pmr171`, then `firmware-pmr171-rx`, then `firmware-pmr171-negtest`, one at a time: the script holds a machine-wide lock, so never start a second build while one of yours runs. The warning counts stay 37, or the report names each new one; the layout, EEPROM and pin checks pass. If a build gives up (exit 3), run it once more, then report it.
- Run anything that can loop under `timeout`. Before handing back, list the processes in your worktree and stop yours by pid.
- Small commits, plain one-line messages, no trailers; push each, in both repositories (`git push -u origin settings-fork` the first time).
- Context: past about 150k tokens with work left, commit, push, list what's left in the report and stop.
- Running record: write `docs/reports/settings-fork.md` at your first commit and keep it current (items done with their commits, the new ids, the warnings, a Next line with the exact next step). Commit it docs-only and push it in the same command as each commit, inside a command you run anyway, never a call of its own. A usage limit can stop you without warning, and the next job carries on from your last push.

## Done when

All checks pass on the final commits. Report at `docs/reports/settings-fork.md` (at most 50 lines): commits in both repositories, each item with its tests, the new config ids, the tick rate chosen, the warnings, what a device run would confirm (each level dims the backlight and green LED visibly, the fan starts and stops around its threshold, the screen blanks after the set time), Next. Hand back at most 10 lines.

## After

The coordinator merges `settings-fork` (fork first), then the next item in `STATUS.md` § Pick up here.
