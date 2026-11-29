# adc-meters: the battery, PA temperature and SWR inputs traced and read by our firmware

Agent: pmr171-dev, Opus high. Call budget 60, hard: keep the last 10 for the checks and the report. Written 29 Nov 2026 14:22 UTC by the coordinator, updated 29 Nov 2026 19:01 UTC. Owner's decisions: `STATUS.md` § Decisions in force. Roadmap item 16, and the sensing half of item 22 (`docs/roadmap.md`).

## Why

The meters need the ADC inputs. pin-map found the battery on ADC1 input 3 (PA6), as UHSDR's supply sense, and ADC3 reading inputs 1, 7 (PF8) and 10 (PC0), with PB0 another analog pin; the roles of the ADC3 inputs (forward and reflected power, PA temperature) and their scales are not traced. UHSDR reads its supply, its SWR bridge and its PA temperature in its own way, set up for OVI40's pins. Reading these inputs is harmless, and SWR protection and the low-battery and temperature limits (item 22) need them before any transmit.

## Read only

- `docs/pin-map.md`: rows PA6, PB0, PC0, PF8, PF9 and the ADC notes; `docs/hardware-reference.md`: search "ADC", "Battery", "PA temperature"; read those ranges only.
- `docs/reports/calib-format.md` § The calibration (voltmeter id 178, the SWR coupling ids 91-96 and 311-312); `docs/reports/settings-trace.md` (search "fan", "FAN-AUTO": the fan rule reads a temperature, and settings-fork will take it from your module).
- `firmware/` for the module and test style.
- Fork, branch `pmr171`: UHSDR's supply sense, SWR and PA temperature code (find the ADC handles and `ADC1_PWR` in `drivers/` and `hardware/`; open by function), the OVI40 board header's ADC pins, `drivers/pmr171/pmr171_full_pins.h`.
- Stock image: `~/Work/pmr171-re/swd/dump-*/flash_2M.bin` from offset `0x20000`, linked at `0x08020000` (not `vendor/.../FW-NEW.bin`, which differs). Trace it with `tools/stock-ana.sh` (its header says how; STOCK_ANA_DIR as the coordinator names it, the folder yours alone).

## What to change

Worktree `~/Work/pmr171-wt/adc-meters`, branch `adc-meters` here, the fork at its `uhsdr/` on branch `adc-meters` from `origin/pmr171` (the coordinator makes both and sets the commit identity).

1. From the stock image, with evidence and confidence per fact ("unknown" is an answer): each ADC in use, its inputs, resolution, sampling time, trigger and DMA; the role of each input (battery, forward, reflected, PA temperature, anything else), followed to where its value is shown or compared; the arithmetic from counts to volts, watts, SWR and degrees (divider ratios, the reference, the sensor's curve), with the calibration ids it uses; the stock's thresholds (low battery, high temperature, high SWR) and what each does.
2. `firmware/meters/` (or a better name): portable C11. Counts to battery volts, PA temperature, forward and reflected power and SWR, from tables keyed by the model id (the TBR-119 and Q900 rule in `CLAUDE.md`). One call gives the PA temperature in °C or "unknown" (no reading yet, or out of range), which settings-fork's fan rule takes; say which input the stock's fan rule reads. Host tests on made-up counts: each conversion at its ends and in the middle, computed independently in the test; the thresholds' edges; reflected above forward and zero forward handled.
3. Fork, under `PMR171_BOARD`: the ADC set up as the stock does, feeding UHSDR's supply voltage, SWR and PA temperature readings through the module; the pins go on the full image's allow-list only in that set-up. Read only: no threshold acts yet (the TX protection job wires them), and nothing on the TX-side list is driven. Upstream targets unchanged.
4. `docs/hardware-reference.md` and `docs/pin-map.md`: the facts, in our own words.

## Leave alone

No device, no `openocd`, no flashing. TX keying, PA enable and bias, the DACs on PA4 and PA5. The shutdown routine and power holding (PC13). `pmr171/`; `tools/panelsim/` must still pass. No calibration or user-store values from this unit in any file, commit, test or message. Commit nothing from `vendor/` or `swd/`, no stock disassembly or byte dumps.

## Checks

- `make -C firmware check test`, the new tests included.
- `tools/build-uhsdr.sh both` unchanged (5 and 40 warnings); `firmware-pmr171` passes the layout, EEPROM and full pin checks with no more warnings than its base; `firmware-pmr171-negtest` fails its pin check on all 5 cases; `firmware-pmr171-boot` passes with 4 warnings. Start builds only through `tools/build-uhsdr.sh`; if one gives up (exit 3), run it once more, then report it. Waiting for a build: one call that returns when it ends; past 10 minutes, hand back with the run's pid and log.
- `~/Work/.venv/bin/python -I tools/panelsim/check.py` passes, 5/5 scenes; `tools/pinmap/check.py`.
- Run anything that can loop under `timeout`. Before handing back, list the processes in your worktree and stop yours by pid.
- Small commits, plain one-line messages, no trailers; push each, in both repositories (`git push -u origin adc-meters` the first time).
- Context: past about 150k tokens with work left, commit, push, list what's left in the report and stop.
- Running record: write `docs/reports/adc-meters.md` at your first commit and keep it current (findings with evidence and confidence, items done with their commits, a Next line with the exact next step); commit it docs-only and push it in the same command as each commit, and at least every 10 calls while tracing, inside a command you run anyway, never a call of its own. A usage limit can stop you without warning, and the next job carries on from your last push.

## Done when

All checks pass on the final commits. Report at `docs/reports/adc-meters.md` (at most 80 lines): commits in both repositories, the inputs and their roles with confidence, the conversions and thresholds, what the fork now reads, what an SWD read would settle, Next.

## After

The coordinator merges `adc-meters`, then the next item in `STATUS.md` § Pick up here.
