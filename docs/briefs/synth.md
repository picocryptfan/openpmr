# synth: the receive synthesizers traced, and UHSDR's Si5351 driver on the PMR-171's bus

Agent: pmr171-dev, Opus high. Call budget 70, hard: keep the last 10 for the checks and the report. Written 28 Nov 2026 04:03 UTC by the coordinator. Owner's decisions: `STATUS.md` § Decisions in force. Roadmap items 10 and 19 (`docs/roadmap.md`), release 0.2 (receive).

## Why

Receive needs a local oscillator on every band. The stock tunes three parts from its frequency-set routine: a Si5351-class synthesizer, an unknown PLL on SPI4, and the BK4819 transceiver. Which serves which range, and on which bus the Si5351 sits, is not traced: the stock's pin map has no hardware I2C pins, and its soft bus on PH7/PH8 carries no 0xC0. UHSDR already has a Si5351 driver (`drivers/ui/oscillator/osc_si5351a.c`); on our image it probes `hi2c1`, which has no pins, and times out. This job finds the buses and the per-range plan, then points UHSDR's driver at the real bus.

## Read only

- `docs/hardware-reference.md`: search "Si5351", "SPI4", "BK4819", "Expander bus", "RF path"; read those ranges only.
- `docs/reports/rf-switch.md` § RF path, § SPI4 device; `docs/reports/board-chips.md` (how the chips were found); `docs/reports/expander-bus.md` § Bus protocol.
- `firmware/softi2c/` (if the Si5351 turns out to be on a soft bus, reuse it); `tools/boardchips/boardchips.py` header.
- Fork, branch `pmr171`: `drivers/ui/oscillator/osc_interface.c`, `osc_si5351a.c` (open by function), the expander glue `drivers/pmr171/pmr171_expander_glue.c`, `drivers/pmr171/pmr171_full_pins.h`.
- Stock image: `~/Work/pmr171-re/swd/dump-*/flash_2M.bin` from offset `0x20000`, linked at `0x08020000`.

## What the code does now

- Our full image starts the expanders (expander-bus) and, after `rx-switch` merges, switches the receive filters. No synthesizer is driven: UHSDR's oscillator probe on `hi2c1` times out.
- The soft bus also carries an 8-bit address 0x22 (7-bit 0x11), a device with 16-bit registers that the start-up doesn't touch. Guess: an RDA5807-class broadcast FM receiver (that family answers 0x11 with 16-bit registers), which would be the stock's FM radio app (roadmap 41).

## What to change

Worktree `~/Work/pmr171-wt/synth`, branch `synth` here, the fork at its `uhsdr/` on branch `synth` from `origin/pmr171` (the coordinator makes both and sets the commit identity).

1. From the stock image, with evidence and confidence per fact ("unknown" is an answer):
   - the Si5351's bus: the write helper `0x08044e4c` and what it calls; pins, protocol, 7-bit address; the crystal frequency the arithmetic assumes; which outputs are enabled and their drive, and what each output feeds where the code shows it (the HF mixer's LO, a ×2 or ×4 quadrature, a clock for another chip);
   - the per-range plan of the frequency-set routine `0x08046fd4`: for each receive range, which of the Si5351, the SPI4 PLL and the BK4819 is tuned, to what (the frequency arithmetic, with any IF offset), and the order;
   - the BK4819's frequency registers (0x38/0x39) and the ranges it serves;
   - the 0x22 device: every write the stock makes to it, when, and whether the register pattern fits the RDA5807 family.
2. Fork, under `PMR171_BOARD`: UHSDR's Si5351 driver talks over the real bus (a soft-bus hook through `firmware/softi2c/` if it shares PH7/PH8 or uses other pins, a HAL I2C instance if hardware), with the crystal frequency from item 1. The pin check's allow-list gains only those pins, only in the bus code. No other UHSDR oscillator change: tuning ranges outside the Si5351's stay untouched this job. Upstream targets unchanged.
3. If the plan for HF is clear: a host test that, for a few HF frequencies, the register values UHSDR's driver computes give the stock's LO frequency within 1 Hz (run the driver's arithmetic on the host; no stock bytes in the test).
4. `docs/hardware-reference.md`: the buses, the per-range plan and the 0x22 device, in our own words; `docs/pin-map.md` for any new pin.

## Leave alone

No device, no `openocd`, no flashing. The SPI4 PLL and the BK4819: trace only, no drivers (later jobs). TX keying and every TX-side bit. The filter switching (`rx-switch`). `pmr171/`, `tools/panelsim/` (it must still pass). Commit nothing from `vendor/` or `swd/`, no stock disassembly or byte dumps.

## Checks

- `make -C firmware check test`.
- `tools/build-uhsdr.sh both` unchanged (5 and 40 warnings); `firmware-pmr171` passes the layout, EEPROM and full pin checks with no more warnings than now; `firmware-pmr171-negtest` still fails its pin check as it should; `firmware-pmr171-boot` passes. Start builds only through `tools/build-uhsdr.sh`; if one gives up (exit 3), run it once more, then report it.
- `~/Work/.venv/bin/python -I tools/panelsim/check.py` passes, 5/5 scenes; `tools/pinmap/check.py`.
- Small commits, plain one-line messages, no trailers; push each, in both repositories (`git push -u origin synth` the first time).
- Context: past about 150k tokens with work left, commit, push, list what's left in the report and stop.

## Done when

All checks pass on the final commits. Report at `docs/reports/synth.md` (at most 80 lines): commits in both repositories, the Si5351's bus and crystal, the per-range plan, the 0x22 device, what the fork now drives, what an SWD read or photo would settle, Next.

## After

The coordinator merges `synth`, then the SPI4 PLL and BK4819 drivers, or the keys (roadmap 8).
