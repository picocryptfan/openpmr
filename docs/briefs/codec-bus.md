# codec-bus: the codec's control writes on the soft I2C bus, so receive and audio can work

Agent: pmr171-dev, Opus high. Call budget 52, hard: about 10 for `firmware/codec` and its tests, 10 for the fork's write path and bus sharing, 8 for the start-up sequence against the SAI set-up, 6 for volume and mute, the last 18 for the builds, the checks and the report. Items are in priority order: if calls run short, the last ones go undone. Written 29 Nov 2026 19:47 UTC by the coordinator. Owner's decisions: `STATUS.md` § Decisions in force. Roadmap item 11 (`docs/roadmap.md`), `docs/reports/audio-out.md` § Stopped.

## Why

audio-out found that the stock drives a WM8731-class codec with UHSDR's own mcHF codec driver, over the soft I2C bus on PH7/PH8 at write address 0x34 (7-bit 0x1A), through a wrapper earlier traces missed. Our image never writes it (`docs/reports/audio-sai.md`: `Codec_WriteRegister` does nothing). The part then stays in its reset state: outputs powered down and the DAC muted, and, since the one codec carries the IQ in receive (`CODEC_NUM 1`), likely no receive at all. This job is first in the building lane.

## Read only

- `docs/reports/audio-out.md` (all of it, 64 lines), `docs/reports/audio-sai.md` (§ The codec and the SAI2 table: the format the codec must match), `docs/reports/expander-bus.md` (how the glue holds the bus), `docs/hardware-reference.md` (search "WM8731", "0x34", "PH7").
- `firmware/softi2c/` (the EEPROM rule: 0x50-0x57 and the reserved addresses refused; 0x1A is outside both), `firmware/` for the module and test style.
- Fork, branch `pmr171`: `codec.c` and `codec.h` (UHSDR's mcHF branch, `Codec_Reset`, `Codec_VolumeSpkr`, `Codec_ReadyForIrqCall`, the line-in gain), `drivers/pmr171/pmr171_expander_glue.[ch]` (the one bus handle; how the Si5351 calls share it), open by function. The WM8731 datasheet's register map is public.

## What to change

Worktree `~/Work/pmr171-wt/codec-bus`, branch `codec-bus` here, the fork at its `uhsdr/` on branch `codec-bus` from `origin/pmr171` (the coordinator makes both and sets the commit identity). Fork changes under `PMR171_BOARD`; the plain `firmware` build stays as upstream.

1. `firmware/codec` (new, portable C11, host-tested): a WM8731-class register write as the two bytes the part takes (7-bit register, 9-bit value), over a write callback, to 7-bit 0x1A only. The part has no register reads: keep a shadow of each value written, for the glue and the tests. Host tests: the bytes for a few registers against the datasheet, a value over 9 bits refused, only 0x1A on the bus, the shadow after a sequence.
2. Fork glue: `Codec_WriteRegister` sends through the expander glue's soft I2C handle, the same way the Si5351 calls share it, so `softi2c`'s EEPROM rule covers every codec write. `Codec_ReadyForIrqCall` returns false while the expander, Si5351 or EEPROM code holds the bus, so an audio interrupt never starts a codec write mid-transaction. A missing ACK is counted and shown where UHSDR shows a codec fault (no hang, no retry loop without a cap).
3. Fork, start-up: UHSDR's own mcHF sequence in `Codec_Reset` (its register values, not the stock's), checked against the SAI2 set-up audio-sai found (the codec slave to the MCU's clocks, 256 fs, 32-bit I2S slots): the interface format, word length and sampling control must match it. Name any mismatch and what you set. The line-in gain for the IQ input from UHSDR's own setting.
4. Fork, volume and mute: `Codec_VolumeSpkr` and the handset output on UHSDR's mcHF branch, left output the speaker and right the handset (audio-out's slot finding), UHSDR's line-out rule in TX, the DAC mute as UHSDR uses it. No sample gain and no copied volume table. Expander 0 bit 3 stays undriven (its meaning is a guess): say so.
5. `docs/hardware-reference.md`: one line for the codec as our firmware drives it.

## Leave alone

No device, no `openocd`, no flashing. `firmware/softi2c/`'s EEPROM rule (no change to what it refuses), `firmware/txpolicy/` and every TX-side bit beyond UHSDR's own line-out rule. The SAI and DMA set-up audio-sai made. The config store code, sectors 0, 14 and 15 and the serial EEPROM. Commit nothing from `vendor/` or `swd/`, no stock disassembly or byte dumps, no copied tables, no values from this unit.

## Checks

- `make -C firmware check test`, the new tests included; `make -C firmware hamlib`; `~/Work/.venv/bin/python -m pytest -q` in `pmr171/`; `tools/pinmap/check.py` after the builds (it reads `build/uhsdr/fw-i40h7.elf`: keep the build folder until it has run); `~/Work/.venv/bin/python -I tools/panelsim/check.py` passes, 5/5 scenes.
- `tools/build-uhsdr.sh both` unchanged (5 and 38 warnings). `firmware-pmr171` passes the layout, EEPROM, full pin and SAI checks with no more warnings than at the merge base (37), each new one seen and named in the report. `firmware-pmr171-negtest` fails its pin check on all 5 cases. `firmware-pmr171-boot` passes with 4. Start builds only through `tools/build-uhsdr.sh`; if one gives up (exit 3), run it once more, then report it. Waiting for a build: one call that returns when it ends; past 10 minutes, hand back with the run's pid and log.
- Run anything that can loop under `timeout`. Before handing back, list the processes in your worktree and stop yours by pid.
- Small commits, plain one-line messages, no trailers; push each, in both repositories (`git push -u origin codec-bus` the first time).
- Context: past about 150k tokens with work left, commit, push, list what's left in the report and stop.
- Running record: write `docs/reports/codec-bus.md` at your first commit and keep it current (items done with their commits, the warnings, a Next line with the exact next step). Commit it docs-only and push it in the same command as each commit, inside a command you run anyway, never a call of its own. A usage limit can stop you without warning, and the next job carries on from your last push.

## Done when

All checks pass on the final commits. Report at `docs/reports/codec-bus.md` (at most 50 lines): commits in both repositories, each item with its tests, the start-up sequence in words with any format mismatch, the warnings, what a device run would confirm (the codec ACKs at 0x1A, the spectrum shows signals, audio plays from the speaker and the handset, volume steps, the EEPROM's bytes unchanged before and after), Next.

## After

The coordinator merges `codec-bus` (fork first). Its bus-sharing change gets an Opus xhigh review before any image holding it is flashed, since the bus carries the calibration EEPROM. Then the next item in `STATUS.md` § Pick up here.
