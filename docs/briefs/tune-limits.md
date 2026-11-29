# tune-limits: UHSDR tunes the board's whole receive range, with transmit still bounded

Agent: pmr171-dev, Opus high. Call budget 60, hard: keep the last 10 for the checks and the report. Written 29 Nov 2026 15:15 UTC by the coordinator. Owner's decisions: `STATUS.md` § Decisions in force. Roadmap item 19 (`docs/roadmap.md`), release 0.2 (receive).

## Why

The stock receives 100 kHz-2 GHz (manual, `docs/stock-firmware.md`). Our image tunes the SPI4 PLL on every frequency change (spi4-pll: its ranges run 0-2400 MHz), but UHSDR still takes its tuning limits from the Si5351 driver, which assumes a 4x Johnson counter: 1.8-72.5 MHz. So the board can't be tuned below 1.8 MHz or above 72.5 MHz. Transmit must stay inside what the filters and PA cover whatever the dial allows; that bound is the TX policy check (`firmware/txpolicy/`), not the tuning limits.

## Read only

- `docs/reports/spi4-pll.md` § Findings (the ranges), § The LO plan; `docs/reports/rx-switch.md` (the receive filter edges per model); `docs/reports/tx-policy.md` (where the check sits).
- `docs/stock-firmware.md`: search "Receive", "coverage", "band"; read those ranges only.
- `firmware/spipll/spipll.h`, `firmware/rfpath/` (its tables keyed by model id), `firmware/txpolicy/txpolicy.h`.
- Fork, branch `pmr171`: `drivers/ui/oscillator/osc_interface.c` and `osc_si5351a.c` (the `PMR171_BOARD` blocks, `getMinFrequency`, `getMaxFrequency`), `drivers/ui/ui_driver.c` near its use of them, UHSDR's band table (`bandInfo`) and the general-coverage band, `drivers/ui/radio_management.c` (the TX check's call), the frequency display.
- Stock image, if the dial's own clamp is needed: trace it with `tools/stock-ana.sh` (its header says how).

## What to change

Worktree `~/Work/pmr171-wt/tune-limits`, branch `tune-limits` here, the fork at its `uhsdr/` on branch `tune-limits` from `origin/pmr171` (the coordinator makes both and sets the commit identity).

1. Find, with evidence: the stock's own dial limits (its clamp, or the manual's 100 kHz-2 GHz if no clamp is traced); every place in UHSDR a frequency passes through a type or a check that breaks above 72.5 MHz or below 1.8 MHz on this board (signed 32-bit values, the display's digit count, steps, band look-ups, the spectrum's centre, CAT, memories, the Si5351 still being asked for 4x the dial). List what is fixed here and what is left, with the reason.
2. `firmware/` (in `spipll/`, `rfpath/` or a small new module): the board's receive limits as a table keyed by the model id and board variant (the TBR-119 and Q900 rule in `CLAUDE.md`), from the stock's limits and what the PLL's ranges and the receive filters cover. Host tests: each limit and one step either side, for each model in the table.
3. Fork, under `PMR171_BOARD`: UHSDR's tuning limits from that table, so the dial, the band keys and CAT tune the whole range; the Si5351 kept in its receive state and never asked for a frequency outside what it can do; the general-coverage band and any band UHSDR has inside the range (2 m, 70 cm, 23 cm) reachable. Every fix item 1 calls for. The TX check unchanged and still called on every TX request: a host or build-time check that a TX request outside its table is refused at every new frequency. Upstream targets unchanged.
4. `docs/hardware-reference.md`: the limits, in our own words; `docs/roadmap.md` is the coordinator's.

## Leave alone

No device, no `openocd`, no flashing. TX keying, the TX policy table and every TX-side bit. The SPI4 PLL's words and ranges, the BK4819, the receive filter tables (read them, don't change them). `pmr171/`; `tools/panelsim/` must still pass. Commit nothing from `vendor/` or `swd/`, no stock disassembly or byte dumps.

## Checks

- `make -C firmware check test`, the new tests included.
- `tools/build-uhsdr.sh both` unchanged (5 and 40 warnings); `firmware-pmr171` passes the layout, EEPROM and full pin checks with no more warnings than its base; `firmware-pmr171-negtest` still fails its pin check as it should; `firmware-pmr171-boot` passes. Start builds only through `tools/build-uhsdr.sh`; if one gives up (exit 3), run it once more, then report it.
- `~/Work/.venv/bin/python -I tools/panelsim/check.py` passes, 5/5 scenes; `tools/pinmap/check.py`.
- Small commits, plain one-line messages, no trailers; push each, in both repositories (`git push -u origin tune-limits` the first time).
- Context: past about 150k tokens with work left, commit, push, list what's left in the report and stop.
- Running record: write `docs/reports/tune-limits.md` at your first commit and keep it current (findings with evidence, items done with their commits, a Next line with the exact next step); commit it docs-only and push it in the same command as each commit, inside a command you run anyway, never a call of its own. A usage limit can stop you without warning, and the next job carries on from your last push.

## Done when

All checks pass on the final commits. Report at `docs/reports/tune-limits.md` (at most 60 lines): commits in both repositories, the limits per model and their source, what was fixed and what is left, how TX stays bounded, Next.

## After

The coordinator merges `tune-limits`, then the next item in `STATUS.md` § Pick up here.
