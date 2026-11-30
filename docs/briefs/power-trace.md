# power-trace: how the stock turns the radio off, and what it does before the first panel command

Agent: pmr171-dev, Opus high (reading the stock's code). Call budget 32, hard: about 16 for item 1, 8 for item 2, the last 8 for the report. Written 30 Nov 2026 18:29 UTC by the coordinator. Read only.

## Why

The first device run of our receive image (`docs/reports/rx-power-run.md`, findings A and B): the screen stayed black with the backlight working, and holding Power 3 s stopped our loop but the radio stayed powered (SWD answered 60 s after the release). On the stock, a 3 s hold shows a power-off message and cuts the MCU's power: SWD gets no answer (the owner, 30 Nov 2026). `rx-screen` guessed the power-off fix (`Board_Powerdown`: PC13 low, then exp 2 bit 5 high and bit 6 low) because the stock routine it was pointed at (`0x0806cd24`) did not disassemble as one. The next device run needs the real sequence, not a guess.

## Read only

- `docs/reports/rx-power-run.md`; `git show origin/rx-screen:docs/reports/rx-screen.md`; `git show origin/rx-screen:docs/hardware-reference.md` (search `**Power** (stock)`, the expander table rows for exp 0 and exp 2, and the start-up paragraph near "power-on step"); `docs/reports/expander-bus.md`.
- Ours, for item 3: in `uhsdr/`, `git show origin/rx-screen:mchf-eclipse/<file>` for `hardware/uhsdr_board.c` (`Board_Powerdown`, `Board_InitMinimal`), `drivers/pmr171/pmr171_expander_glue.c` and `drivers/pmr171/pmr171_power_glue.h`.
- Stock image: `~/Work/pmr171-re/swd/dump-*/flash_2M.bin` from offset `0x20000`, linked at `0x08020000`, with `tools/stock-ana.sh` (STOCK_ANA_DIR=~/Work/pmr171-ana-power; the folder is yours alone).

## What to find

1. **Power-off.** The routine that clears PC13 (GPIOC at `0x58020800`: a BSRR write with bit 29, an ODR write, or the HAL write-pin call with pin `0x2000`), found from the writes themselves, not from the address above. Then: who calls it (the Power key's hold and which input it reads, low battery, a menu), and the whole sequence in order: the message, the settings save to the serial EEPROM, every GPIO and expander output it changes (exp 2 bits 5 and 6 included, and anything else: backlight, amp, other expanders), PC13's mode (push-pull, open-drain, input), waits, whether it waits for the key's release, and what it does after (a loop, a reset, a low-power mode). If PC13 is not the hold, say what is.
2. **The panel's start.** Every GPIO and expander write the stock makes from reset to its first command to the display (ST7789-class, SPI2): panel power, reset (exp 0 bit 5), backlight, chip select, and the waits, in order. Say which of them ours does not do, from `Board_InitMinimal`.
3. **What ours must change** for each item: the exact steps for `Board_Powerdown` and for the start-up before `UiLcdHy28_Init`, each with the stock's evidence (address, in our own words) and a confidence.

## Leave alone

No device, no `openocd`, no flashing, no builds, no code changes. `docs/hardware-reference.md` (`rx-screen` changes it; your findings go in your report only). Commit nothing from `vendor/` or `swd/`, no stock disassembly or byte dumps, no copied tables, no values from this unit.

## Checks

- Run anything that can loop under `timeout`. Before handing back, list your processes and stop yours by pid.
- Small commits, plain one-line messages, no trailers; push each (`git push -u origin power-trace` the first time).
- Context: past about 150k tokens with work left, commit, push, list what's left in the report and stop.
- Running record: write `docs/reports/power-trace.md` at your first commit and keep it current (findings with evidence and confidence, a Next line). Commit it and push it inside a command you run anyway.

## Done when

Report at `docs/reports/power-trace.md` (at most 50 lines) is pushed on branch `power-trace` (worktree `~/Work/pmr171-wt/power-trace`, made by the coordinator). Hand back at most 8 lines: the power-off sequence, the panel start steps ours lacks, confidence.
