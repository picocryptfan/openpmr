# panel-trace: the stock's path for each display command, against ours

Agent: pmr171-dev, Opus high (reading the stock's code). Call budget 24, hard: about 16 for reading, the last 8 for the report. Written 30 Nov 2026 19:28 UTC by the coordinator. Read only.

## Why

Our receive image leaves the screen black with the backlight working (`docs/reports/rx-power-run.md` A). `power-trace` (`docs/reports/power-trace.md` § 2) found the stock's reset pulse and start-up writes match ours, and that the stock frames each command as 0x00 then the command, as ours does (`UiLcdHy28_WriteIndexSpi`). Still untraced: four calls the stock makes before chip select goes low (`0x0805f810`, `0x0805f23c`, `0x0806c67c`, `0x0805f2a4`, from the command routine `0x0803c080`) and the per-display hook at display struct offset 0x24 (likely the D/C line). The owner's second device run may show every diag word clean with the screen still black; then this trace is the next lead.

## Read only

- `docs/reports/power-trace.md`, `docs/reports/rx-screen.md`, `docs/reports/rx3-review.md` (its note on what the diag can't tell apart).
- Ours: `uhsdr/mchf-eclipse/drivers/ui/lcd/ui_lcd_hy28.c` by function: `UiLcdHy28_WriteIndexSpi`, `UiLcdHy28_WriteDataSpi`, `UiLcdHy28_SpiSendByte`, `UiLcdHy28_SpiLcdCsEnable`, `UiLcdHy28_LcdSpiFinishTransfer`, the `_ST7789` prepare functions (near 2377), the SPI2 set-up and the PMR-171 pins (`drivers/pmr171/pmr171_full_pins.h`: D/C PI8, backlight PD2).
- Stock image: `~/Work/pmr171-re/swd/dump-*/flash_2M.bin` from offset `0x20000`, linked at `0x08020000`, with `tools/stock-ana.sh` (STOCK_ANA_DIR=~/Work/pmr171-ana-power: power-trace's listing is there; the folder is yours alone now).

## What to find

1. **The four calls** before chip select low: what each does (a bus lock, a mode switch, an SPI re-init with a different mode or speed, a wait, a pin), with confidence.
2. **The hook at offset 0x24** for this display, and its pair for data: which pin, which level for a command and for data.
3. **SPI2 as the stock uses it** for the display: mode (CPOL, CPHA), data size, bit order, baud prescaler and kernel clock, NSS handling, and whether it switches any of these between commands, data and other devices on SPI2 (the boot pins name other chip selects on that bus: BK4819, flash, touch, a fourth device).
4. **Ours against it:** each difference in a table (stock, ours, could it leave the screen black: yes, maybe, no), and the change ours would need, with the evidence (address, in our own words). Say which differences the next run's diag words would show and which they can't.

## Leave alone

No device, no `openocd`, no flashing, no builds, no code changes. `docs/hardware-reference.md` (findings go in your report only). Commit nothing from `vendor/` or `swd/`, no stock disassembly or byte dumps, no copied tables, no values from this unit.

## Checks

- Run anything that can loop under `timeout`. Before handing back, list your processes and stop yours by pid.
- Small commits, plain one-line messages, no trailers; push each (`git push -u origin panel-trace` the first time).
- Running record: write `docs/reports/panel-trace.md` at your first commit and keep it current. Commit and push it inside a command you run anyway.

## Done when

Report at `docs/reports/panel-trace.md` (at most 45 lines) is pushed on branch `panel-trace` (worktree `~/Work/pmr171-wt/panel-trace`). Hand back at most 8 lines: the differences that could leave the screen black, with confidence.
