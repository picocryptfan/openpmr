# settings-trace: the stock's SET menu and the other settings with no UHSDR match

Agent: pmr171-dev, Opus high. Call budget 55, hard: about 14 for the SET menu's receive and display items, 8 for the clock, fan and lights, 10 for the TX-side items (describe only), 6 for A-CALL, SPLIT long and the VSWR scan, 6 for where each is saved, 4 for the doc, the last 7 for the checks and the report. Written 29 Nov 2026 18:21 UTC by the coordinator. Owner's decisions: `STATUS.md` § Decisions in force. Roadmap items 22, 25, 27, 37, 48 and 50 (`docs/roadmap.md`), gaps 1, 2 and 3 of `docs/stock-firmware.md`.

## Why

Release 0.5 keeps every stock setting, but most of the SET menu has no range, step or default in the manual (gaps 1 and 2), and about half of it has no UHSDR match (`docs/stock-firmware.md` § 3, the rows marked "none"). rx-panels and bw-cat-trace settled the RF, DSP, AF and BW panels; this job does the same for the rest, so a fork job can carry each one as a UHSDR setting or a new config id with the stock's behaviour. This job changes no code.

## Read only

- `docs/stock-firmware.md` § 3 (the menu table) and § 8; `docs/reports/rx-panels.md` (how it traced a panel, its table's columns); `docs/reports/calib-format.md` (the sector 14 block, the descriptor table) and `docs/reports/eeprom-import.md` (the stock's 352 config descriptors); `docs/pin-map.md` rows PD2 and any timer-driven pin.
- Fork, branch `pmr171` (read only, `~/Work/pmr171-open-source/uhsdr/`): UHSDR's menu entries for each match the table names (LCD Auto Blank, Key Beep Volume, dBm display, VSWR Protect.threshold, FM Sub Tone Gen and Det, FM Tone Burst), open by function, for UHSDR's ranges and defaults.
- Stock image: `~/Work/pmr171-re/swd/dump-*/flash_2M.bin` from offset `0x20000`, linked at `0x08020000`, with `tools/stock-ana.sh` (STOCK_ANA_DIR=~/Work/pmr171-ana; the folder is yours alone). Start from each item's menu string (KEY-LED, BACKLIGHT, LED_BRIGHTNESS, HOUR, FAN-EN-TEMP, FAN-AUTO, VSWR-THRESHOLD, VSWR-TUNER, TOT-TIMER, AUTO-SLEEP, VOX_EN, VOX_THRESHOLD, EX_SQL, DBM_EN, GPS_TRANS, CALLSIGN, KEY1, COUNT, DELAY, T-CTSS, L-Voice) and the SET screen's edit handler.

## What to change

Worktree `~/Work/pmr171-wt/settings-trace`, branch `settings-trace` here; the fork is not changed and nothing is built (the coordinator makes the worktree and sets the commit identity).

1. For each SET item and ABOUT › CALLSIGN: range, step, default, how it is shown, and what it writes (a UHSDR `ts.` field or config id, or the stock's own variable). Evidence and confidence per fact; "unknown" is an answer.
2. What the receive and display items drive: KEY-LED and LED_BRIGHTNESS (a pin, an expander bit, a timer's PWM), BACKLIGHT (PD2 or a timer), AUTO-SLEEP (what turns off, after what), EX_SQL (which squelch in which modes), DBM_EN, the clock (the H7's RTC or a counter; whether GPS time sets it), FAN-EN-TEMP and FAN-AUTO (the fan's pin or bit, the temperature source and its hysteresis), GPS_TRANS (which port it sends on; uart-trace has the ports).
3. TX-side items, described only: VSWR-THRESHOLD and VSWR-TUNER (units, where the SWR is read and compared), TOT-TIMER (units, what happens at the limit), VOX_EN and VOX_THRESHOLD (the audio source, hang time), and the PA power steps (gap 3: the steps between 5 W and 20 W, any per-band limit). Change and recommend nothing on the TX side beyond naming the UHSDR setting each matches.
4. A-CALL (KEY1-KEY4 with RTTY's fifth, COUNT, DELAY), SPLIT long (T-CTSS, R-CTSS, L-Voice, L-Time) and the VSWR scan (BAND, Marker, START): ranges, defaults, text lengths, and what each sends to UHSDR's keyer, tone code or RTTY encoder.
5. Where each item is saved: a UHSDR config id (by the descriptor table), a field in the sector 14 block (its offset and size), or not saved. No saved values from this unit.
6. One table: item, stock range, step and default, what it writes, saved where, UHSDR match with its range and default, and the change our fork needs (none, a range or default, a new config id, a new driver). Then `docs/stock-firmware.md` § 3: fill the Options and Default cells and the gaps settled (say which), in our own words.

## Leave alone

No device, no `openocd`, no flashing, no builds. `firmware/`, `pmr171/`, the fork, `docs/hardware-reference.md`, `docs/install.md` (other jobs edit them). Every TX-side setting: describe, change nothing. Commit nothing from `vendor/` or `swd/`, no stock disassembly or byte dumps, no copied tables or strings beyond the menu names, no values from this unit (no callsign, serial number, saved settings or texts from the flash backup; defaults from the code are fine).

## Checks

- `make -C firmware check test` unchanged.
- Run anything that can loop under `timeout`. Before handing back, list the processes in your worktree and stop yours by pid.
- Small commits, plain one-line messages, no trailers; push each (`git push -u origin settings-trace` the first time).
- Context: past about 150k tokens with work left, commit, push, list what's left in the report and stop.
- Running record: write `docs/reports/settings-trace.md` at your first commit and keep it current (findings with evidence and confidence, the table, a Next line with the exact next step). Commit it docs-only and push it in the same command as each commit, inside a command you run anyway, never a call of its own. A usage limit can stop you without warning, and the next job carries on from your last push.

## Done when

The checks pass on the final commit. Report at `docs/reports/settings-trace.md` (at most 70 lines): commits, the table with confidence, the hardware each item drives, the TX-side items as found, the fork's change list (for the next job, whole), what a device run would confirm, Next.

## After

The coordinator merges `settings-trace`, writes the fork job from its change list, then the next item in `STATUS.md` § Pick up here.
