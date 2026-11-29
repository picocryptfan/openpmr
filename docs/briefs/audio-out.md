# audio-out: speaker and handset volume and mute on a codec with no control bus

Agent: pmr171-dev, Opus high. Call budget 52, hard: about 15 for item 1, 10 for item 2, 12 for item 3, 4 for item 4, the last 8 for the checks and the report. Written 29 Nov 2026 16:13 UTC by the coordinator. Owner's decisions: `STATUS.md` § Decisions in force. Roadmap item 11 (`docs/roadmap.md`), release 0.2 (receive).

## Why

UHSDR sets the speaker volume, the line-out level and the mute through the WM8731's I2C registers (`Codec_VolumeSpkr`, `Codec_VolumeLineOut`, `Codec_MuteDAC`). This board's codec has no control bus (audio-sai), so in our image those writes do nothing: the volume control and the mute have no effect, and the speaker plays at whatever level the samples reach. The stock has two volumes, AF › SVOL (speaker) and AF › HVOL (the front handset), so it either scales the samples itself or drives something we haven't found (an amplifier enable, a gain pin, a second output). Mute, power and amplifier bits were never traced.

## Read only

- `docs/reports/audio-sai.md` (§ Findings, the codec stubs, the slot question); `docs/hardware-reference.md`: search "SAI2", "Codec control"; `docs/stock-firmware.md` rows AF › SVOL, AF › HVOL, SET › KEY-VOLUME, BAND long › STG.
- `docs/pin-map.md` and `docs/reports/expander-bus.md` for the free and unnamed pins and expander bits.
- Fork, branch `pmr171`: `drivers/audio/codec/codec.c` (the `PMR171_BOARD` blocks and the three functions above), their callers, `drivers/audio/audio_driver.c` (where the speaker and line-out samples are written to the SAI buffer).
- Stock image: `tools/stock-ana.sh` (its header says how; STOCK_ANA_DIR as the coordinator names it, the folder yours alone). Start from the SVOL and HVOL menu items (`str SVOL`, `str HVOL`) and follow the value to where it is used; then the SAI2 transmit buffer writers.

## What to change

Worktree `~/Work/pmr171-wt/audio-out`, branch `audio-out` here, the fork at its `uhsdr/` on branch `audio-out` from `origin/pmr171` (the coordinator makes both and sets the commit identity).

1. From the stock image, with evidence and confidence ("unknown" is an answer): how SVOL and HVOL reach the hardware (a sample scale, and its curve; a DAC, PWM or timer; an expander bit; a digital pot); which slot of the stereo output carries the speaker and which the handset; any speaker amplifier enable or mute bit, and when the stock moves it (start-up, squelch, receive and transmit, power-off); a headphone or handset detect input. List every pin or bit found, against `docs/pin-map.md`.
2. `firmware/` (a small new module, `firmware/audioout/` or in an existing one): the volume curve as a table, 0 to UHSDR's `CODEC_SPEAKER_MAX_VOLUME` to a sample gain, matched to the stock's curve if item 1 finds it, keyed by model where the outputs differ. Host tests: each end, one step either side, mute.
3. Fork, under `PMR171_BOARD`: the three codec functions set that gain on the matching output slot instead of writing a register, applied in the audio driver's output stage without a new copy of the buffer; mute is a zero gain. The sidetone and key beep go through the same gain as the stock does. A receive-side amplifier enable, if item 1 finds one with medium or better confidence and the stock sets it at start-up, is driven at start-up through the existing glue with the pin check's allow-list updated; any bit the stock changes in transmit is reported, not driven, and joins `tx_side` if it is on an expander.
4. `docs/hardware-reference.md` (the audio out lines) and `docs/pin-map.md`: the facts, in our own words.


Also, first: the adc-meters merge left two `-Wmaybe-uninitialized` warnings in the fork's `basesw/ovi40-h7/Src/adc.c` (`GPIO_InitStruct`, declared at line 219, used in the `PMR171_BOARD` block): zero the struct where it is declared, so `firmware-pmr171` is back at 37 warnings from the base's 39.

## Leave alone

No device, no `openocd`, no flashing. TX keying, the mic path, the PA bias DAC (PA4/PA5) and every TX-side bit; the BK4819's writes. The SAI2 set-up and its check (audio-sai) must still pass unchanged. `pmr171/`; `tools/panelsim/` must still pass. Commit nothing from `vendor/` or `swd/`, no stock disassembly or byte dumps.

## Checks

- `make -C firmware check test`, the new tests included; `make -C firmware hamlib`; `tools/pinmap/check.py` after the builds (it reads `build/uhsdr/fw-i40h7.elf`: keep the build folder until it has run).
- `tools/build-uhsdr.sh both` unchanged (5 and 40 warnings). `firmware-pmr171` passes the layout, EEPROM and full pin checks with no more warnings than at the merge base, each new one seen and named in the report. `firmware-pmr171-negtest` fails its pin check on all 5 cases. `firmware-pmr171-boot` passes with 4. Start builds only through `tools/build-uhsdr.sh`; if one gives up (exit 3), run it once more, then report it. Waiting for a build: one call that returns when it ends; past 10 minutes, hand back with the run's pid and log.
- Run anything that can loop under `timeout`. Before handing back, list the processes in your worktree and stop yours by pid.
- `~/Work/.venv/bin/python -I tools/panelsim/check.py` passes, 5/5 scenes.
- Small commits, plain one-line messages, no trailers; push each, in both repositories (`git push -u origin audio-out` the first time).
- Context: past about 150k tokens with work left, commit, push, list what's left in the report and stop.
- Running record: write `docs/reports/audio-out.md` at your first commit and keep it current (findings with evidence and confidence, items done with their commits, a Next line with the exact next step); commit it docs-only and push it in the same command as each commit, inside a command you run anyway, never a call of its own. A usage limit can stop you without warning, and the next job carries on from your last push.

## Done when

All checks pass on the final commits. Report at `docs/reports/audio-out.md` (at most 60 lines): commits in both repositories, how the stock sets each volume with confidence, the slots, the amplifier and mute bits, the curve, what a device run would confirm (an SWD read list), Next.

## After

The coordinator merges `audio-out`, then the next item in `STATUS.md` § Pick up here.
