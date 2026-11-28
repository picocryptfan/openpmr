# rx-switch: receive band and filter switching on the expanders, with the board variant traced

Agent: pmr171-dev, Opus high. Call budget 70, hard: keep the last 10 for the checks and the report. Written 28 Nov 2026 03:16 UTC by the coordinator. Owner's decisions: `STATUS.md` § Decisions in force. Roadmap item 10 (`docs/roadmap.md`), release 0.2 (receive).

## Why

Receive needs the right low-pass relays, band-pass/path pattern and HF or VHF/UHF split for each frequency. rf-switch traced the stock's tables from the image; expander-bus gave us the bus and a driver that refuses TX-side bits. Two things stand in the way: the stock picks between two table sets and wirings on two "variant" bytes whose source isn't traced, and the low-pass relays are latching coils pulsed in a sequence, so a wrong pulse leaves a wrong filter in place for the next transmit. This job puts the switching in a portable module with tests, wires it into UHSDR's frequency change, and traces the variant bytes.

## Read only

- `docs/hardware-reference.md`: search "RF switching", "Low-pass filters", "Band-pass/path bank", "Expander output bits", "Straps"; read those ranges only.
- `docs/reports/rf-switch.md` § RF path, § Filter edges, § Expander bits, § What a board photo or SWD read would settle; `docs/reports/expander-bus.md` (the API, the TX-side mask, the start-up table).
- `firmware/expander/`, `firmware/softi2c/`, `firmware/test/` for the module and test style.
- Fork, branch `pmr171`: `drivers/ui/radio_management.c` (find `RadioManagement_SetHWFiltersForFrequency` and where it is called), the expander glue from expander-bus, `drivers/pmr171/pmr171_full_pins.h`.
- Stock image: `~/Work/pmr171-re/swd/dump-*/flash_2M.bin` from offset `0x20000`, linked at `0x08020000`.

## What the code does now

- `firmware/softi2c/` and `firmware/expander/` (expander-bus): the bus on PH7/PH8, the stock's start-up for the eight expanders, and `expander_set`/`expander_set_bit`, which refuse any change that moves a TX-side bit (exp 1 bits 2, 3, 7; exp 2 bits 1-4; exp 5 bits 9, 10, 13, 14; exp 6 bits 12-14) off its start-up level. Expander 3, expander 7 and expander 4's timed sequence are not masked.
- In the fork, `pmr171_expander_glue.c` holds the bus and runs the start-up from board start-up; nothing switches a filter, so the full image receives through whatever the start-up leaves.

## What to change

Worktree `~/Work/pmr171-wt/rx-switch`, branch `rx-switch` here, the fork at its `uhsdr/` on branch `rx-switch` from `origin/pmr171` (the coordinator makes both and sets the commit identity).

1. From the stock image: where the variant bytes (`0x2405d3a0 + 0x5cf` and `+0x5a2`) and the override byte `+0x5bd` are set, and from what: a saved setting, a start-up read of an input (the board's two HW_VERSION straps and its ALL_BAND_TX strap are candidates: `docs/hardware-reference.md` § Straps), or the EEPROM. Also the low-pass sequence's timing (strobe width, delay between coils, bit 10's role) and whether the stock re-pulses the relays when the setting hasn't changed. Evidence and confidence per fact; "unknown" is an answer.
2. `firmware/rfpath/`: portable C11. Given a receive frequency and the variant, the target state: low-pass setting 0-7 (or "leave" above 108 MHz), the expander 7 pattern, expander 3 bits 2-3, and the coil pulse list for a low-pass change. Tables as data in our own form, from the facts in `docs/hardware-reference.md`. A variant that isn't known makes the module refuse, not guess.
3. The module drives the expanders only through `expander_set`; the TX-side mask stays as it is. A transmit later relies on the low-pass relays being where the module says, so keep the setting it last pulsed and report it to the caller (the TX bound check, roadmap 20, reads it).
4. Host tests: every edge and one frequency inside each band of both tables gives the documented pattern; a sweep from 0.1 to 1000 MHz never produces a TX-side write; a low-pass change pulses exactly the documented coils with the strobe back high at the end; an unknown variant refuses.
5. Fork, under `PMR171_BOARD`: UHSDR's filter selection for a frequency change calls the module. The variant comes from the item 1 finding if it can be read on our side without a device; otherwise a config value with no default, and switching stays off until it's set (say so in the report). Upstream targets unchanged.
6. `docs/hardware-reference.md`: the variant source and the sequence timing, in our own words.

## Leave alone

No device, no `openocd`, no flashing. TX keying and every TX-side bit. The synthesizers (Si5351, the SPI4 PLL, the BK4819): a later job. Keys, `pmr171/`, `tools/panelsim/` (it must still pass). Commit nothing from `vendor/` or `swd/`, no stock disassembly or byte dumps.

## Checks

- `make -C firmware check test`, the new tests included.
- `tools/build-uhsdr.sh both` unchanged (5 and 40 warnings); `firmware-pmr171` passes the layout, EEPROM and full pin checks with no more warnings than now; `firmware-pmr171-negtest` still fails its pin check as it should; `firmware-pmr171-boot` passes. Start builds only through `tools/build-uhsdr.sh`; if one gives up (exit 3), run it once more, then report it.
- `~/Work/.venv/bin/python -I tools/panelsim/check.py` passes, 5/5 scenes; `tools/pinmap/check.py`.
- Small commits, plain one-line messages, no trailers; push each, in both repositories (`git push -u origin rx-switch` the first time).
- Context: past about 150k tokens with work left, commit, push, list what's left in the report and stop.

## Done when

All checks pass on the final commits. Report at `docs/reports/rx-switch.md` (at most 80 lines): commits in both repositories, the variant source with confidence, the module and its tables, how TX-side bits stay out of reach and how the tests prove it, what an SWD read would settle, Next.

## After

The coordinator merges `rx-switch`, then the synthesizer job (Si5351 bus and the SPI4 PLL), or the keys (roadmap 8).
