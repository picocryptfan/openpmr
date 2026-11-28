# panel-ui: the ST7789V as a display type in UHSDR's LCD layer, and a host panel simulator to see it without the radio

Agent: pmr171-dev, Opus high. Call budget 70, hard: keep the last 10 for the checks and the report. Written 28 Nov 2026 00:41 UTC by the coordinator. Owner's decisions: `STATUS.md` § Decisions in force. Roadmap item 7 (`docs/roadmap.md`), groundwork for 0.4.

## Why

Release 0.1 needs UHSDR's own screens on the PMR-171's panel. first-boot added an ST7789V start-up that only the boot test uses, through its own bus hooks. This job makes the ST7789V a display type UHSDR's LCD layer drives, so UHSDR's drawing (text, rectangles, the spectrum) reaches the panel, and adds a host simulator that turns the panel's command stream into a picture. No device is attached, so the simulator is how we see the result until the first device run.

## Read only

- `docs/hardware-reference.md` § Hardware: the Display and Panel start-up lines (the start-up table). `docs/reports/first-boot.md` (the allow-list, the image size).
- Fork, branch `pmr171`: `mchf-eclipse/drivers/ui/lcd/ui_lcd_st7789.h` and `.c` (first-boot's start-up and text drawing, bus hooks in `St7789_Bus`); `drivers/pmr171/pmr171_boot_test.c` (its SPI2 bus); in `drivers/ui/lcd/ui_lcd_hy28.c`: `display_infos[]` and `UiLcdHy28_DisplayInfoGet` (about line 88), `UiLcdHy28_SpiInit` (653), `UiLcdHy28_GpioInit` (678), `UiLcdHy28_SetCursorA_ILI9486` (2110, the 0x2A/0x2B window commands the ST7789V shares); `drivers/ui/lcd/ui_lcd_hy28.h:76-84` (`mchf_display_types_t`); `mchf-eclipse/Makefile:208-236` (the `PMR171_*` blocks); the OVI40 UI pin header `hardware/board_configs/UHSDR_UI_ovi40_config.h` (the `LCD_*` pins).
- `tools/build-uhsdr.sh` (the targets; it now waits while any other build runs on the machine, at most 20 minutes, exit 3 when it gives up).

## What the code does now

- Fork `pmr171` `5c00ac49`: with `-DPMR171_BOARD -DPMR171_BOOT_TEST` the boot test starts the panel through `St7789_Init` and draws text; the full firmware (`firmware-pmr171`) still uses the OVI40 display pins and probing, which don't match this board.
- The panel: ST7789V on SPI2 (SCK PI1, MISO PI2, MOSI PI3), select PD7, data/command PI8, backlight PD2, reset on expander 0 bit 5 (the software reset stands in), 320x240 landscape, RGB565. The other SPI2 selects (PB13, PG3, PD6, PG7) are held high.
- No host build of any fork code exists.

## What to change

Worktree `~/Work/pmr171-wt/panel-ui`, branch `panel-ui` here, with the fork at its `uhsdr/` on branch `panel-ui` from `pmr171`. The coordinator makes both and sets the commit identity.

1. Fork, with `-DPMR171_BOARD`: an ST7789V display type in UHSDR's LCD layer on the pins above, picked directly (no probing for other panels on this board), drawing through UHSDR's primitives (window set, RAM write, fills, text, the spectrum's bulk writes, DMA if UHSDR uses it on SPI). One copy of the start-up table, shared with the boot test. Upstream targets unchanged.
2. `tools/panelsim/`: a host build (plain `cc`, no HAL) of the fork's LCD code with the smallest stub set that links, feeding a decoder of the panel's command stream (software reset, sleep out, colour mode, memory access control, column and row address, memory write, display on, inversion) into a 320x240 RGB565 frame. It writes the frame as a PNG (stdlib Python, `zlib`) under `build/panelsim/` (gitignored). If the LCD layer can't build on the host with a small stub set, simulate at the `St7789_Bus` level and say what blocked.
3. Two scenes: the boot test's screen, and a test screen through UHSDR's primitives (each font, filled and outlined rectangles, a line, a block like the spectrum's). `tools/panelsim/check.py` (run with `~/Work/.venv/bin/python -I`): exit 0 only when the start-up stream matches the table in `docs/hardware-reference.md`, every write stays inside the frame, and each scene's drawn boxes hold the colours and pixel counts the scene expects.
4. The fork's tracked `mchf-eclipse/drivers/ui/menu/ui_menu.Td`, which every build rewrites: untrack it (`git rm --cached`, the fork's `.gitignore`), in a commit of its own.
5. Results: the display lines in `docs/hardware-reference.md` § Hardware if anything new turns up, and the simulator's use in `docs/device-runs.md` or a short `tools/panelsim/README.md`.

## Leave alone

No device, no `openocd`, no flashing. `mchfMain`'s start-up, keys, the encoder, the expander bus and every TX-side pin: later jobs (note what the main screen would need to run in the simulator). The boot test's allow-list stays as it is. `firmware/`, `pmr171/`. Commit nothing from `vendor/` or `swd/`, and no stock disassembly or byte dumps.

## Checks

- `tools/panelsim/check.py` passes; `tools/build-uhsdr.sh both` unchanged (5 and 40 warnings); `firmware-pmr171` passes; `firmware-pmr171-boot` passes its layout and pin checks (11 pins) with its size within 2 KB of 10824 bytes of text; `make -C firmware check test`.
- Builds wait for other builds on their own; if one gives up (exit 3), run it once more, then report it.
- Small commits, plain one-line messages, no trailers; push each, in both repositories (`git push -u origin panel-ui` the first time).
- Context: past about 150k tokens with work left, commit, push, list what's left in the report and stop.

## Done when

All checks pass on the final commits. Report at `docs/reports/panel-ui.md` (at most 80 lines): commits in both repositories, the display type and how it's picked, what the simulator covers and stubs, the scenes and what the check tests, the boot-test size, what the main screen needs next, Next.

## After

The coordinator merges `panel-ui` into `master` here and `pmr171` in the fork, looks at the PNGs, then the calibration format (roadmap 12).
