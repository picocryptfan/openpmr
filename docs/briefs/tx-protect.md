# tx-protect: SWR, PA temperature, battery and TX timer protection in our firmware

Agent: pmr171-dev, Opus high. Call budget 52, hard: about 14 for `firmware/txprotect` and its tests, 12 for the fork glue and the trip actions, 4 for the status texts, 4 for the settings, the last 18 for the builds, the checks and the report. Items are in priority order: if calls run short, the last ones go undone. Written 29 Nov 2026 20:11 UTC by the coordinator. Owner's decisions: `STATUS.md` § Decisions in force. Roadmap item 22 (`docs/roadmap.md`), `docs/reports/protect-trace.md` § Fork's change list.

## Why

`firmware/meters` reads the SWR, PA temperature and battery, and nothing acts on them: ours would transmit into a bad match, a hot PA or a flat battery. protect-trace found what the stock does at each limit. Ours carries those limits and improves three of them (the coordinator's defaults below; the owner may change them): an SWR trip also unkeys, a hot PA steps the power down while keyed, and the TX timer applies at every power level. The temperature and battery limits protect the hardware and are bounds, not settings.

## Read only

- `docs/reports/protect-trace.md` (all of it, 43 lines), `docs/reports/tx-policy.md` (the TX check and its order), `docs/reports/adc-meters.md` (the three readings, their units and scales), `docs/reports/expander-bus.md` (the expander writes our image allows).
- `firmware/txpolicy/`, `firmware/meters/`, `firmware/` for the module and test style.
- Fork, branch `pmr171`: the TX check hook and PTT entry points the glue already has, UHSDR's PA bias and TX enable code, its own TX timeout and low-battery code if any, `ui_configuration.[ch]` (how earlier jobs added config ids at the end), open by function.

## What to change

Worktree `~/Work/pmr171-wt/tx-protect`, branch `tx-protect` here, the fork at its `uhsdr/` on branch `tx-protect` from `origin/pmr171` (the coordinator makes both and sets the commit identity). Fork changes under `PMR171_BOARD`; the plain `firmware` build stays as upstream.

1. `firmware/txprotect` (new, portable C11, host-tested), fed each tick with keyed, the SWR result, the PA temperature, the battery voltage, the band, and the model id and board variant. It returns whether a key-up is allowed, the reason if not, and the trip actions while keyed:
   - SWR: over VSWR-THRESHOLD for 25 results in a row trips: PA bias to 0, the TX enables off, unkey, VSWR-HIGH shown; held until PTT is released. No trip during a VSWR scan (a flag for the later scan job).
   - PA temperature: key-up refused at or above 70 °C until it falls below 64 °C (HIGH_TEMP); crossing 70 °C while keyed steps the power to the lowest level for the rest of that transmission.
   - Battery: key-up refused below the low limit or above the band's high limit (LOW_VOLTAGE, HIGH_VOLTAGE), with the stock's hysteresis. protect-trace's values are in the meters' raw units: convert them with adc-meters' scale and say how; if the scale isn't known, keep the raw values in the table and mark them unconfirmed until a device run reads the battery.
   - TX timer: counts only while keyed, restarts at each key-up, unkeys at the limit at every power level, and a PTT still held at the limit doesn't key again until it is released.
   - An input that reads as unknown or out of range refuses key-up with its own reason (fail safe).
   - Every limit and the band's high-voltage step in a table keyed by model id and board variant (the PMR-171's values; TBR-119 and Q900 rows unknown).
   Host tests: each limit both ways with its hysteresis, the 25-in-a-row count reset by one good result, the trip latch and its release, the step-down while keyed, the timer at the limit with PTT held, unknown inputs, the scan flag.
2. Fork glue: the module's key-up answer goes into the TX check as part of the hardware-bound stage (before TX lock and region lock, as `tx-policy` orders them), so PTT, CAT and every later key source get it. The trip actions use UHSDR's own PA bias and TX enable calls and the expander glue for expander pins 3 and 4 (already allowed, or added to the allow-list only for this). Polled from a tick the main loop already has; the readings from `firmware/meters` through the glue.
3. The status texts in UHSDR's TX status area, named as the stock names them.
4. Settings: VSWR-THRESHOLD (OFF or 2-10; the stock's default is OFF, ours 3 so the PA is covered from the first key-up: say so in the menu text) and TOT-TIMER (40-60 s or off, default 60 s). Use UHSDR's own config id where one already does the job; otherwise new ids at the end (no existing id or default changes), menu entries in the PMR-171 group.
5. `docs/stock-firmware.md`: one line on how ours differs at each limit.

## Leave alone

No device, no `openocd`, no flashing. `firmware/txpolicy/`'s TX lock and region lock and their defaults; the hardware bound's band edges. The VSWR scan itself (roadmap 26). The per-band SWR and forward trims (calibration, ids untraced: ours passes them as x1). UHSDR's low-battery power-down stays its own setting. The config store code, sectors 0, 14 and 15 and the serial EEPROM. Commit nothing from `vendor/` or `swd/`, no stock disassembly or byte dumps, no copied tables, no values from this unit.

## Checks

- `make -C firmware check test`, the new tests included; `make -C firmware hamlib`; `~/Work/.venv/bin/python -m pytest -q` in `pmr171/`; `tools/pinmap/check.py` after the builds (it reads `build/uhsdr/fw-i40h7.elf`: keep the build folder until it has run); `~/Work/.venv/bin/python -I tools/panelsim/check.py` passes, 5/5 scenes.
- `tools/build-uhsdr.sh both` unchanged (5 and 38 warnings). `firmware-pmr171` passes the layout, EEPROM, full pin and SAI checks with no more warnings than at the merge base, each new one seen and named in the report. `firmware-pmr171-negtest` fails its pin check on all 5 cases. `firmware-pmr171-boot` passes with 4. Start builds only through `tools/build-uhsdr.sh`; if one gives up (exit 3), run it once more, then report it. Waiting for a build: one call that returns when it ends; past 10 minutes, hand back with the run's pid and log.
- Run anything that can loop under `timeout`. Before handing back, list the processes in your worktree and stop yours by pid.
- Small commits, plain one-line messages, no trailers; push each, in both repositories (`git push -u origin tx-protect` the first time).
- Context: past about 150k tokens with work left, commit, push, list what's left in the report and stop.
- Running record: write `docs/reports/tx-protect.md` at your first commit and keep it current (items done with their commits, the new ids, the warnings, a Next line with the exact next step). Commit it docs-only and push it in the same command as each commit, inside a command you run anyway, never a call of its own. A usage limit can stop you without warning, and the next job carries on from your last push.

## Done when

All checks pass on the final commits. Report at `docs/reports/tx-protect.md` (at most 50 lines): commits in both repositories, each item with its tests, the limits as built and their units, the config ids, the warnings, what a device run would confirm (key-up refused with each status shown, by forcing a reading in a test build or with the owner at the radio; the SWR trip unkeys on a mismatched load; the timer unkeys at 40 s), Next.

## After

The coordinator merges `tx-protect` (fork first). It gets an Opus xhigh review before any image holding it is flashed, since it decides when the PA is driven. Then the next item in `STATUS.md` § Pick up here.
