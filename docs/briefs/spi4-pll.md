# spi4-pll: the receive LO on SPI4 traced and driven from our firmware

Agent: pmr171-dev, Opus high. Call budget 70, hard: keep the last 10 for the checks and the report. Written 28 Nov 2026 04:59 UTC by the coordinator. Owner's decisions: `STATUS.md` § Decisions in force. Roadmap item 10 (`docs/roadmap.md`), release 0.2 (receive).

## Why

synth found that the stock tunes the PLL on SPI4 (select PB10) on every receive range, so it, not the Si5351, is the receive LO. Its word layout is known (24-bit words, MSB first, a register number in the low bits: 0, 2, 3, 5 seen, two fixed words), and so is its likely reference (the Si5351's CLK1, 22 MHz; the stock's arithmetic uses 88 MHz, 4 x 22). Its part, its per-range table and whether it adds an IF are not. Receive can't work until our image tunes it.

## Read only

- `docs/hardware-reference.md`: search "SPI4", "Synthesizers per range", "Clocks", "expander 4"; read those ranges only. `docs/pin-map.md`: rows PB10, PE2, PE6 and the SPI4 notes (one row guesses the panel shares SPI4: check it against the code).
- `docs/reports/rf-switch.md` § SPI4 device; `docs/reports/synth.md` § Per-range plan and § What an SWD read or photo would settle; `docs/reports/synth-match.md`.
- `firmware/si5351/` and `firmware/rfpath/` for the module and test style.
- Fork, branch `pmr171`: `drivers/ui/oscillator/osc_interface.c` and `osc_si5351a.c` (the `PMR171_BOARD` blocks, and how an oscillator is registered as UHSDR's LO), `drivers/pmr171/pmr171_full_pins.h`.
- Stock image: `~/Work/pmr171-re/swd/dump-*/flash_2M.bin` from offset `0x20000`, linked at `0x08020000`.

## What the code does now

- Our image starts the expanders, switches the receive filters (once the model setting is set) and starts the Si5351 in the stock's receive state; a frequency change writes nothing to the Si5351. Nothing drives SPI4 or PB10.

## What to change

Worktree `~/Work/pmr171-wt/spi4-pll`, branch `spi4-pll` here, the fork at its `uhsdr/` on branch `spi4-pll` from `origin/pmr171` (the coordinator makes both and sets the commit identity).

1. From the stock image, with evidence and confidence per fact ("unknown" is an answer):
   - the RAM table `0x24000ca4`: what fills it and from where (a flash table copied at start-up, or computed); its entries, their frequency bounds, and what each of the 24 bytes holds;
   - the tune routine `0x0806bed4`: the arithmetic for each word (N, R, fraction, output divider), the 88 MHz constant's role, whether the LO sits at the dial frequency, a multiple of it (a quadrature divider) or dial plus an IF, the word order, the fixed words and when they're sent, any lock-detect read after a tune;
   - the start-up writes to this chip, and whether anything else shares SPI4;
   - the expander 4 timed sequence beside the write (`0x0806bc70`): which bits, which levels, the delays, and whether any is TX-side;
   - the flags `0x2405e1ec` and `0x24016f8c` that gate this branch: what sets them;
   - the part: from the word layout (a 4-bit register number in the low bits fits the Si4112/Si4133 family; check others too), with confidence.
2. `firmware/spipll/` (or the part's name, once known): portable C11. Given a receive frequency, the words to send, from tables in our own form; a frequency outside every entry is refused. Host tests: every range edge and one frequency inside each range give the frequency item 1 says, computed independently in the test (no stock bytes); a refused frequency sends nothing.
3. Fork, under `PMR171_BOARD`: SPI4 and PB10 set up as the stock does (mode, clock, word size), with the start-up writes from item 1. If item 1 settles where the LO sits, register the PLL as UHSDR's LO so a receive frequency change tunes it, within UHSDR's current tuning limits; if it doesn't, leave it untuned and say what's missing. The expander 4 sequence only through `expander_set` and only if it has no TX-side bit; otherwise left out and listed. The pin check's allow-list gains exactly SPI4's pins and PB10, only in this code. Upstream targets unchanged.
4. `docs/hardware-reference.md` and `docs/pin-map.md`: the facts, in our own words.

## Leave alone

No device, no `openocd`, no flashing. TX keying and every TX-side bit; the transmit side of the tune routine is traced, not driven. The Si5351 and its receive state, the BK4819 (a later job), UHSDR's tuning limits (a later job), `firmware/rfpath/`, `pmr171/`, `tools/panelsim/` (it must still pass). Commit nothing from `vendor/` or `swd/`, no stock disassembly or byte dumps.

## Checks

- `make -C firmware check test`, the new tests included.
- `tools/build-uhsdr.sh both` unchanged (5 and 40 warnings); `firmware-pmr171` passes the layout, EEPROM and full pin checks with no more than 39 warnings; `firmware-pmr171-negtest` still fails its pin check as it should; `firmware-pmr171-boot` passes. Start builds only through `tools/build-uhsdr.sh`; if one gives up (exit 3), run it once more, then report it.
- `~/Work/.venv/bin/python -I tools/panelsim/check.py` passes, 5/5 scenes; `tools/pinmap/check.py`.
- Small commits, plain one-line messages, no trailers; push each, in both repositories (`git push -u origin spi4-pll` the first time).
- Context: past about 150k tokens with work left, commit, push, list what's left in the report and stop.
- Running record: write `docs/reports/spi4-pll.md` at your first commit and keep it current (findings with evidence and confidence, items done with their commits, a Next line with the exact next step); commit it docs-only and push it in the same command as each commit, and at least every 10 calls while tracing, inside a command you run anyway, never a call of its own. A usage limit can stop you without warning, and the next job carries on from your last push.

## Done when

All checks pass on the final commits. Report at `docs/reports/spi4-pll.md` (at most 80 lines): commits in both repositories, the part with confidence, the table and the LO plan, what the fork now tunes, the expander 4 sequence, what an SWD read or photo would settle, Next.

## After

The coordinator merges `spi4-pll`, then `keys` or the BK4819.
