# pa-study: why the stock sets the PA's bias and drive differently by band, and how much power the PA can give safely

Agent: pmr171-dev, Opus xhigh (the PA's safety; a design input for the PA bias settings and the watt limit). Call budget 60, hard: 45 for the study, 15 for the report and the doc rows. Past about 150k tokens of context with work left: commit, push, write what's left at the end of the report and stop. Never guess (a hard rule since 8 Dec 2026): every claim says its source (the stock's code at an address, a datasheet page, a photo, a measurement); what isn't settled is said to be not known, with what would settle it. A reason taken from a datasheet ("the gain falls with frequency") is labelled as the datasheet's, never as the stock's intent. Written 8 Dec 2026 19:57 UTC by the coordinator.

## Why

The owner, 8 Dec 2026 19:57 UTC: "We need a deep dive on the stock's logic for setting difference pa bias for different bands. We need to understand why and the pa physical limitations to see if the radio is capable of producing more power safely as well." Users will be able to set the PA bias from their radio's stock values, guarded by a watt limit (21 W HF, 6 W VHF/UHF by default). On the stock, the owner's ATU meter read 21 W at full HF power and about 1 W at the 10 W setting.

## Read (by search and ranges, never whole long files)

- The stock's DAC formula and its inputs: `git show origin/integ-13:docs/reports/tx-power.md`, `tx-cal.md`, `tx-cal-2.md`; the HF I/Q power factor (min(f, 0.55), table B in the serial EEPROM at 0x1000): `git show origin/tx-hfpower:docs/reports/tx-hfpower.md`; the key-up sequence: `docs/reports/tx-static.md`; the PA temperature NTC and fan: `docs/reports/adc-meters.md`, `docs/hardware-reference.md` (search PA, NTC, fan, bias); `docs/hardware-unknowns.md` rows 8 and 25.
- The stock image, statically, with `tools/stock-ana.sh` (as tx-static did); listings stay outside the repository.
- A lead, not checked against this unit: an independent teardown, https://aramd.net/PMR-171-Teardown/ , says the HF final is one RD06HHF1 after an HMC482ST89 driver, and the VHF/UHF final two RD15HVF1 on a separate board. A 6 W-rated part giving 21 W doesn't add up: say what's settled and what isn't. Fetch with `curl -sL -A "Mozilla/5.0"` into scratch; send nothing about the owner or this project. Datasheets (Mitsubishi RD06HHF1, RD15HVF1, RD16HHF1 if relevant, HMC482ST89) the same way, to scratch only, never committed; describe figures in your own words with the URL and page. The FCC filing 2BEJV-PMR-171 (fcc.report) may hold test reports with measured output power: use it if public.

## Questions

1. **The stock's logic, per band**: every input to the HF and VHF/UHF DAC channels and the HF I/Q factor; where each comes from (factory calibration in the serial EEPROM, a user setting, a constant) by id or address; what the band index's doubling (index 0-3), T[i], g and the +25 do; which DAC channel is gate bias and which is drive, or not known and what settles it.
2. **Why it differs by band and by radio**: what the code shows; what the datasheets show (gain against frequency, gate threshold spread, quiescent current against gate voltage); kept apart and labelled.
3. **The PA's limits**: absolute maxima and recommended operation of each stage (drain voltage, gate voltage, output power, dissipation, channel temperature, load mismatch); the PA's supply voltage on this radio (measured or traced, else not known); heat path (heatsink, the NTC's place, the fan rule's thresholds); the filters' and relays' ratings if knowable.
4. **More power safely**: is there headroom over 21 W HF and the stock's VHF/UHF output, at what duty cycle and temperature, and by which control (I/Q factor above 0.55, drive DAC, bias DAC) — with the risks of each (dissipation, linearity and harmonics, the 0.55 cap's reason if the code shows one). Not known is an answer; then the measurements that would settle it, ready for the planned calibration system (heat against watts): what to read (forward power, PA temperature, supply current if any sensor exists: say whether one does), in what steps, and the stop conditions.

## Deliver

`docs/reports/pa-study.md`, at most 80 lines: the answers with sources, a table of known / not known / what settles it, and a short recommendation for the user PA bias settings' bounds. New rows in `docs/hardware-unknowns.md` for each unknown found (the PA's parts on this unit, the DAC channels' roles, the PA supply voltage, the heat path, a current sensor), each with how it will be found out (the owner's photos of the PA board and the HF PA area square-on, one part per shot, are the likely way for part numbers: say which shots). Commit and push on `pa-study`. Hand back at most 4 lines.

## Leave alone

No device, no `openocd`, no USB serial port, no key-up, no builds. No code changes. Calibration values of this unit never go in the repository. Leave `STATUS.md`, `README.md`, `CHANGELOG.md`, `docs/public/` alone. Scratch under `$CLAUDE_JOB_DIR/tmp/pas-*`. Every run through `tools/capped.sh`.
