# audio-sai: the stock's SAI audio and IQ paths traced, and UHSDR's audio start-up matched to them

Agent: pmr171-dev, Opus high. Call budget 70, hard: keep the last 10 for the checks and the report. Written 28 Nov 2026 04:05 UTC by the coordinator. Owner's decisions: `STATUS.md` § Decisions in force. Roadmap item 11 (`docs/roadmap.md`), release 0.2 (receive).

## Why

UHSDR's DSP takes IQ in and puts audio out over SAI, with codecs it sets up over I2C (WM8731 on OVI40). The PMR-171 runs SAI1 (voice: mic and speaker) and SAI2/SAI3 (the IQ stream) at 48 kHz from a 12.288 MHz clock, and board-chips found no codec control bus at all: the codecs are likely set by their pins. UHSDR's codec start-up would wait on a bus that isn't there, and its SAI set-up assumes OVI40's slots and formats. Receive audio needs both to match the board.

## Read only

- `docs/hardware-reference.md`: search "SAI", "codec", "Clocks", "ADDAC"; read those ranges only. `docs/pin-map.md`: the SAI rows (search "SAI").
- `docs/reports/board-chips.md` § the codecs; `docs/reports/full-pins.md` (the allow-list and how a pin is added).
- Fork, branch `pmr171`: `drivers/audio/codec/uhsdr_hw_i2s.c`, `codec.c` (open by function), `drivers/audio/audio_driver.c` (find the start-up and the DMA callbacks; don't read it whole), `drivers/pmr171/pmr171_full_pins.h`, the OVI40 board header's SAI pins.
- Stock image: `~/Work/pmr171-re/swd/dump-*/flash_2M.bin` from offset `0x20000`, linked at `0x08020000`.

## What the code does now

- Our full image builds UHSDR's OVI40 audio start-up under `PMR171_BOARD`; the full pin check passes because the SAI pins are not set up there yet, or are on the allow-list only where full-pins put them (check). The codec probe on I2C times out.
- After `rx-switch` and `synth` merge, filters and the Si5351 are driven; no audio path is.

## What to change

Worktree `~/Work/pmr171-wt/audio-sai`, branch `audio-sai` here, the fork at its `uhsdr/` on branch `audio-sai` from `origin/pmr171` (the coordinator makes both and sets the commit identity).

1. From the stock image, with evidence and confidence per fact ("unknown" is an answer): for each SAI block in use, its role (IQ in, IQ out, audio in, audio out), master or slave, protocol and data size, slot count and active slots, frame length, clock strobe, MCLK output, sync between blocks, the DMA stream and request, buffer size and the half/full callbacks; the pins and their alternate functions; any GPIO or expander bit that mutes, powers or resets a codec or the speaker amplifier; and whether anything ever talks to a codec over a bus.
2. The codecs: from item 1 and the photos' ADDAC section, the likely part class (a pin-strapped I2S ADC and DAC pair, or a codec in hardware mode), with confidence.
3. Fork, under `PMR171_BOARD`: UHSDR's SAI start-up matches item 1 (formats, slots, master/slave, DMA), the I2C codec start-up is left out, and the pins go on the full-image allow-list only in the SAI set-up. Mute and amplifier bits only if they're not TX-side; anything TX-side stays at its receive level. Upstream targets unchanged.
4. A check that holds it: a table of the SAI register values our start-up computes (from the HAL init structures, run on the host or under `qemu-arm-static` as panelsim does, whichever is cheaper) compared with the stock's in item 1, in `make -C firmware check test` or as a `tools/` check run by `firmware-pmr171`.
5. `docs/hardware-reference.md` and `docs/pin-map.md`: the SAI facts, in our own words.

## Leave alone

No device, no `openocd`, no flashing. The DSP chain itself, TX audio and keying, the mic path beyond its SAI set-up. `pmr171/`, `tools/panelsim/` (it must still pass). Commit nothing from `vendor/` or `swd/`, no stock disassembly or byte dumps.

## Checks

- `make -C firmware check test`.
- `tools/build-uhsdr.sh both` unchanged (5 and 40 warnings); `firmware-pmr171` passes the layout, EEPROM and full pin checks with no more warnings than now; `firmware-pmr171-negtest` still fails its pin check as it should; `firmware-pmr171-boot` passes. Start builds only through `tools/build-uhsdr.sh`; if one gives up (exit 3), run it once more, then report it.
- `~/Work/.venv/bin/python -I tools/panelsim/check.py` passes, 5/5 scenes; `tools/pinmap/check.py`.
- Small commits, plain one-line messages, no trailers; push each, in both repositories (`git push -u origin audio-sai` the first time).
- Context: past about 150k tokens with work left, commit, push, list what's left in the report and stop.

## Done when

All checks pass on the final commits. Report at `docs/reports/audio-sai.md` (at most 80 lines): commits in both repositories, the SAI table with confidence, the codecs, what the fork changed and the check that holds it, what an SWD read or photo would settle, Next.

## After

The coordinator merges `audio-sai`, then the BK4819 and SPI4 PLL drivers, or the keys (roadmap 8).
