# audio-ear: our volume, gains and NR set from the owner's listening session

Agent: pmr171-dev, Opus high (audio code that runs on the radio). Call budget 40, hard: about 9 for reading, 18 for code and tests, 5 for builds, the last 8 for docs and the report. Items are in priority order: if calls run short, the last ones go undone. Written 30 Nov 2026 17:48 UTC by the coordinator. Building lane, both repositories.

## Why

The owner went through the stock's audio by ear (`docs/reports/audio-stock.md`, all of it). What they found on the stock: HVOL can't go low enough for strong stations; HVOL above 64 goes silent (the speaker amp's mode 2); AMP A needs SVOL at its maximum to be loud enough; NR at its maximum sounds far away and echoey, 6-8 steps below it is best. Their best: BW 650 Hz-3.2 kHz, AGC 3, IFG 25, RFG 54, AMP A, HVOL 50. Ours must do at least as well (roadmap 14, `docs/roadmap.md`).

## Read only

`docs/reports/audio-stock.md`; `docs/reports/audio-out.md`, `docs/reports/codec-bus.md` § Item 4 and `docs/reports/rx-panels.md` (the stock's SVOL, HVOL, AMP, RFG, IFG and AGC ranges and what each drives); `docs/reports/rx-dsp.md`. Then the fork code they name: `Codec_VolumeSpkr`, `Codec_VolumeLineOut`, the speaker amp's expander bit, UHSDR's AGC, RF and IF gain, filter and NR settings and their defaults (`ui_configuration.c`).

## What to do

1. **Volume:** one control from very quiet to the loudest clean level on the speaker, with fine steps at the quiet end (codec output plus digital gain as needed). Ours never selects the speaker amp state that is silent on this unit. Host tests for the mapping: monotonic, the quiet end below the stock's HVOL 50, the top at the stock's loudest clean level, never the silent state.
2. **Defaults from the owner's ear:** map the stock's AGC 3, IFG 25, RFG 54 and AMP A to our nearest settings, and BW 650 Hz-3.2 kHz to our nearest SSB filter. Make them the defaults for a fresh config, and change no config id. Say each mapping in the report, with how sure you are.
3. **NR:** the default strength for UHSDR's LMS NR at the step the owner liked, mapped from the stock's slider (`rx-panels.md`). Say under Next what the spectral NR choice in roadmap 14 needs.
4. **Report** `docs/reports/audio-ear.md`, at most 40 lines: each item with its tests and commits, the mappings, the warnings, what the owner would check by ear on our image, Next.

## Leave alone

No device calls. `rx-screen` runs meanwhile in the display and power code, `tools/swd/`, `docs/device-runs.md`, `docs/hardware-reference.md` and `docs/reports/rx-power-run.md`: keep out of those. Leave `build/flash/`, `firmware/txpolicy/` and the TX path alone. No new config ids unless item 1 can't be done without one (then the next is 549, said in the report).

## Checks

On the final commits:
- `make -C firmware check test`; `make -C firmware hamlib`; `~/Work/.venv/bin/python -m pytest -q` in `pmr171/`.
- `tools/build-uhsdr.sh firmware-pmr171`, then `firmware-pmr171-rx`, one at a time. Before each build, run `p=$(pgrep -o -f '^[^ ]*bash [^ ]*build-uhsdr\.sh') && timeout 1500 tail --pid=$p -f /dev/null`. Warnings stay 37, or the report names each new one; the layout, EEPROM, pin and bool-order checks pass.

## Done when

Branch `audio-ear` is pushed in both repositories, with the checks passing (the worktrees and base commits are in the start message). Hand back at most 10 lines.
