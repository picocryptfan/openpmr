# exp4-pins: expander 4 pins 2-3 driven, the pin check's read resolution fixed, and the step's second argument named

Agent: pmr171-dev, Opus high. Call budget 35, hard: keep the last 8 for the checks and the report. Written 29 Nov 2026 16:10 UTC by the coordinator. Owner's decisions: `STATUS.md` § Decisions in force. Roadmap items 10 and 1 (`docs/roadmap.md`).

## Why

pin-pointers (`docs/reports/pin-pointers.md`) ran out of budget before two items, and its new read rule has a fault.
- From 60 MHz up the stock's expander 4 step writes pins 9, 10 and 3, 2; ours writes 9-12 and 7 only. No TX path was found that moves pins 2-3 or 9-12 apart from the frequency, so, by the coordinator's decision, pins 2-3 are driven in receive as the stock writes them.
- The step's second argument is a setting byte (`+0x1f` of a state struct, stepped with wrap-around at `0x0804e194`, restored from `+0x51a`), not the TX state, as spi4-pll and bk4819 read it. It picks pins 15, 7, 8. Our image holds 15 and 8 low (refused in `tx_side`) and 7 high, which matches the stock only when that setting is 0. What the setting is (an antenna port, an attenuator, a preamp) is not known.
- The pin check now records direct IDR reads, and reports one in `Pmr171Bk_BusFree` as PG4. The source reads PD7 (`PMR171_FULL_LCD_CS_PORT->IDR`, GPIOD pin 7). The analyzer resolves it wrong (0x10, the IDR offset, looks like it was taken as the pin mask).

## Read only

- `docs/reports/pin-pointers.md`, `docs/reports/bk4819.md` § Expander 4.
- `tools/pinmap/` (the IDR read code added in `0077dae`; open by function), `tools/pinmap/check.py`, `tools/check-pmr171-pins.py`.
- `firmware/rfpath/rfp_exp4.[ch]`, `firmware/test/test_exp4.c`.
- Fork, branch `pmr171`: `drivers/pmr171/pmr171_bk4819_glue.c` (`Pmr171Bk_BusFree`), `pmr171_rfpath_glue.c`.
- Stock image: `tools/stock-ana.sh` (its header says how); the step is `0x0806bc70`, the wrap-around step `0x0804e194`.

## What to change

Worktree `~/Work/pmr171-wt/exp4-pins`, branch `exp4-pins` here, the fork at its `uhsdr/` on branch `exp4-pins` from `origin/pmr171` (the coordinator makes both and sets the commit identity).

1. `tools/pinmap/`: IDR reads resolve to the right port and pin; `Pmr171Bk_BusFree` reports PD7. A `tools/pinmap/check.py` case on it. List in the report every IDR read the full check now records, with its function and pin, each compared with the source.
2. `rfp_exp4`: pins 2-3 from 60 MHz up as the stock writes them, the mask per row only the pins the stock writes in that range, keyed by model as now. Host tests at every range edge.
3. From the stock image, with evidence and confidence: what the setting at `+0x1f` is (the menu item, key or string that steps it, its values and their names) and what pins 15, 7, 8 do for each value. Report only: pins 15 and 8 stay refused, pin 7 stays high; the coordinator decides after.
4. `docs/pin-map.md` and `docs/hardware-reference.md`: pins 2-3, and every place that says pins 15 and 8 go high in transmit corrected to the setting, in our own words; the SWD list gains the setting's value on this unit.

## Leave alone

No device, no `openocd`, no flashing. Expander 4 pins 15 and 8, `tx_side`, and every other TX-side bit; the BK4819's writes. `pmr171/`; `tools/panelsim/` must still pass. Commit nothing from `vendor/` or `swd/`, no stock disassembly or byte dumps.

## Checks

- `make -C firmware check test`; `tools/pinmap/check.py`.
- `tools/build-uhsdr.sh both` unchanged (5 and 40 warnings); `firmware-pmr171` passes the layout, EEPROM and full pin checks with no more than 37 warnings, every exception seen; `firmware-pmr171-negtest` fails its pin check on all 5 cases; `firmware-pmr171-boot` passes with 4. Start builds only through `tools/build-uhsdr.sh`; if one gives up (exit 3), run it once more, then report it.
- `~/Work/.venv/bin/python -I tools/panelsim/check.py` passes, 5/5 scenes.
- Small commits, plain one-line messages, no trailers; push each, in both repositories (`git push -u origin exp4-pins` the first time).
- Context: past about 150k tokens with work left, commit, push, list what's left in the report and stop.
- Running record: write `docs/reports/exp4-pins.md` at your first commit and keep it current (findings, items done with their commits, a Next line with the exact next step); commit it docs-only and push it in the same command as each commit, inside a command you run anyway, never a call of its own.

## Done when

All checks pass on the final commits. Report at `docs/reports/exp4-pins.md` (at most 50 lines): commits in both repositories, the IDR reads and the fix, the pins 2-3 table, the setting at `+0x1f` with confidence, Next.

## After

The coordinator merges `exp4-pins`, then the next item in `STATUS.md` § Pick up here.
