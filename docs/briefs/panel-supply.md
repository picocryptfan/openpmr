# panel-supply: what else the stock does for the panel, and the pins ours leaves different

Agent: pmr171-dev, Opus high (reading the stock's code). Call budget 26, hard: about 18 for reading, the last 8 for the report. Written 30 Nov 2026 19:36 UTC by the coordinator. Read only.

## Why

Our receive image leaves the screen black with the backlight working (`docs/reports/rx-power-run.md` A). `power-trace` and `panel-trace` found the reset pulse, the command framing, D/C, the chip selects and SPI2's mode the same as the stock's (`docs/reports/panel-trace.md`). Not yet compared: the command table after 0x11 (power-trace § 2: "then the table", low confidence on the full order), what the stock's display set-up does before the panel init, the pins at rest, and SPI2's kernel clock. The owner's second run (not yet approved) reads `diag` and a `gpio` record of ours; this job makes both quick to judge.

## Read only

- `docs/reports/panel-trace.md`, `docs/reports/power-trace.md` § 2, `docs/reports/rx-screen.md` (the diag words).
- Ours, in `uhsdr/` (branch `pmr171`, `ebc3f03b`; read only): `drivers/ui/lcd/ui_lcd_hy28.c` by function (the ST7789 init and the `_ST7789` prepare functions near 2377, `UiLcdHy28_Init`, the window and pixel writes), `drivers/pmr171/pmr171_full_pins.h`, `pmr171_boot_pins.h`, `pmr171_expander_glue.c`, `hardware/uhsdr_board.c` (`Board_InitMinimal`), `basesw/ovi40-h7/Src/main.c` and `gpio.c` (the PMR-171 gates), the clock set-up.
- Stock image: `~/Work/pmr171-re/swd/dump-*/flash_2M.bin` from offset `0x20000`, linked at `0x08020000`, with `tools/stock-ana.sh` (STOCK_ANA_DIR=~/Work/pmr171-ana-power: the listing is there; the folder is yours alone now).
- The stock's pins at rest in receive: `~/Work/pmr171-re/swd/runs/20261130T012941Z-gpio-rx.txt` (the runner's `gpio` row; `docs/device-runs.md` names its columns).

## What to find

1. **The command table** the stock sends after 0x11 (`0x0803d0de` on) against ours: each command in order, its parameter count and the waits. Name each difference (a command ours lacks or adds, a different pixel format, inversion, address order, display on, waits) and whether it could leave the screen black (display on missing, sleep left on, a window outside the panel) or only garble it.
2. **Before the panel init:** what the display set-up `0x0803d338` and its callers do first: any expander bit, GPIO, wait or peripheral start (a supply or enable for the panel), and which descriptor (PD7 or the other panel) it picks and how.
3. **Pins at rest:** from the stock's `gpio` record, every pin the display could depend on (PD2, PD7, PI1-PI3, PI8, PD6, PB13, PG3, PG7, and any output the stock holds that is not in `docs/pin-map.md` as TX-side), with mode, alternate function and level; then what ours sets for each by the first panel command, from the code. A list the run's `gpio --label ours-rx` read can be checked against line by line.
4. **SPI2's kernel clock** in the stock (the RCC source select for SPI1-3 and the PLL it names) against ours, and the SPI clock each gives with the prescalers panel-trace found. Only if calls remain.
5. **Ranked:** the differences that could leave the screen black, each with confidence, evidence (address or file and line, in our own words) and the change ours would need. Say which the run's `diag` and `gpio` reads would settle.

## Leave alone

No device, no `openocd`, no flashing, no builds, no code changes. `docs/hardware-reference.md` (findings go in your report only). Commit nothing from `vendor/` or `swd/`, no stock disassembly or byte dumps, no copied tables, no values from this unit.

## Checks

- Run anything that can loop under `timeout`. Before handing back, list your processes and stop yours by pid.
- Small commits, plain one-line messages, no trailers; push each (`git push -u origin panel-supply` the first time).
- Running record: write `docs/reports/panel-supply.md` at your first commit and keep it current. Commit and push it inside a command you run anyway.

## Done when

Report at `docs/reports/panel-supply.md` (at most 45 lines) is pushed on branch `panel-supply` (worktree `~/Work/pmr171-wt/panel-supply`). Hand back at most 8 lines: the differences that could leave the screen black, with confidence.
