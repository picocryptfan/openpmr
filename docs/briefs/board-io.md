# board-io: the PMR-171's display, keys, encoder and power button, from the stock image

Agent: pmr171-dev, Opus high. Call budget 60, hard: keep the last 10 for the checks and the report. Written 27 Nov 2026 19:54 UTC by the coordinator. Owner's decisions: `STATUS.md` § Decisions in force. Roadmap items 7 and 8 (`docs/roadmap.md`), groundwork for both.

## Why

The first boot of our firmware (release 0.1) needs a working screen and front panel. No device run is allowed yet, so this job reads the display bus, the panel's start-up, the keys, the encoder and the power button out of the stock image. Before: `docs/reports/board-chips.md`, `docs/reports/pin-map.md`.

## Read only

- `docs/reports/board-chips.md` (all, 71 lines); `docs/pin-map.md` § Limits and the Pin table rows you need; `docs/hardware-reference.md` § Hardware.
- `docs/stock-firmware.md`: the key table near the top (short and long press per key) and the encoder and USB keyboard lines.
- `tools/pinmap/pinmap.py` and `tools/boardchips/boardchips.py`: headers and the functions you reuse (subclass or import; don't rewrite).
- UHSDR source, read-only in the main checkout `~/Work/pmr171-open-source/uhsdr/mchf-eclipse/`: the display drivers under `drivers/ui/lcd/` (`ui_lcd_hy28.c` has the ST7789 and ILI9486 start-up; RA8875 by symbol), the encoder code `drivers/ui/encoder/ui_rotary.c`, the key code `hardware/uhsdr_keypad.c`, `hardware/board_configs/UHSDR_UI_ovi40_config.h`.

## What the code does now

- `master`: `tools/pinmap/` lists the stock image's GPIO setups; `tools/boardchips/` decodes clocks, buses and call sites. Both have a check on the reference ELF that passes.
- Known: no FMC pins are set up; PD2 is the backlight, PD3 the display reset; PG3 selects the SPI NOR, not the display; SPI4 runs at 3 MHz with 24-bit words, so it is not the display. The image names `ST7789V SPI`, `ILI9486` and `RA8875` drivers. The touch controller is not fitted.
- Keys: a (port, pin) table at `0x080eb1cc` (PD13, PH6, PB4, PB3, PE5, PE4), linked by its shape only; PC2, PB8, PA10, PG10 are EXTI key inputs (PTT or paddle candidates). No timer is traced for the encoder. PD4, PD5, PD7, PA15, PB2 have no traced use. The eight I2C expanders (PH7/PH8) may carry keypad inputs.
- Stock image: `~/Work/pmr171-re/swd/dump-*/flash_2M.bin` from offset `0x20000`, linked at `0x08020000`. Reference: `build/uhsdr/fw-i40h7.elf` in your worktree (copied in).

## What to change

Branch `board-io` from `origin/master`, worktree `~/Work/pmr171-wt/board-io`. This repo only.

1. Display: which driver the stock image actually starts (and how it picks one), the bus (hardware SPI, bit-banged GPIO, a parallel GPIO port, LTDC or other) with every pin (select, data/command, clock, data, reset, backlight), the clock rate, resolution, orientation and colour format. The panel's start-up commands as our own table: command, value, what it does, delays. Evidence and confidence (two anchors, one, guess) for each.
2. Keys: every front-panel key, mapped to the manual's names where the evidence allows: direct pins, a matrix, or expander input bits (address and bit). How presses are read (polling, interrupt, debounce) and how long-press timing is set.
3. Encoder: its pins, how it is counted (timer encoder mode, EXTI, polling), and its push switch.
4. Power button: the path from the press to the power-hold line PC13, and the long-press time, if found.
5. The tool: extend `tools/boardchips/` or add `tools/boardio/`, with a check on the reference ELF that must find the OVI40 display bus and its panel start-up writes and at least the OVI40 encoder and button pins from `UHSDR_UI_ovi40_config.h`. One command, exit 0 only on a match.
6. Results in `docs/hardware-reference.md` § Hardware (display, keys, encoder, power-button lines) and in the `docs/pin-map.md` rows whose use you trace.

## Leave alone

No device, no `openocd`. The fork, `firmware/`, `pmr171/`. Commit nothing from `vendor/` or `swd/`, and no stock disassembly, decompiled code or byte dumps: facts, addresses, register tables and our own words only. Nothing written in `~/Work/pmr171-re`. The expander output bits for band, filter and PA are the next job: note any you meet, don't chase them. Docs describe features plainly, with no legal commentary (`CLAUDE.md`).

## Checks

- The item 5 check, `~/Work/.venv/bin/python -I tools/boardchips/check.py` and `~/Work/.venv/bin/python -I tools/pinmap/check.py` pass; `make -C firmware check test` passes.
- Small commits, plain one-line messages, no trailers; push each (`git push -u origin board-io` the first time).
- Context: past about 150k tokens with work left, commit, push, list what's left in the report and stop.

## Done when

- The item 5 check passes on the final commit; the display has a named bus and pins or a stated "unknown" with what was tried; every key the manual lists has a source or is listed as not found.
- Report at `docs/reports/board-io.md` (at most 80 lines): commits, the display (bus, pins, panel, start-up table location in the docs), the key and encoder map with confidence, the power button, what a board photo or SWD read would settle, Next.

## After

The coordinator merges `board-io` into `master`, then the expander bit map (band, filter, PA, TX/RX) and the SPI4 device.
