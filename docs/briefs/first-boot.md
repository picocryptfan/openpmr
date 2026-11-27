# first-boot: a minimal PMR-171 boot-test image with TX compiled out, for the first device run

Agent: pmr171-dev, Opus high. Call budget 70, hard: keep the last 10 for the checks and the report. Written 27 Nov 2026 23:40 UTC by the coordinator. Owner's decisions: `STATUS.md` § Decisions in force. Roadmap items 5 and 7 (`docs/roadmap.md`).

## Why

The first device run (roadmap 5, waiting on the owner's OK) needs an image that powers up, holds power, lights the panel and reports over SWD that it runs, while driving nothing that could key a PA or switch RF. Upstream's OVI40 start-up would drive pins that are TX-path controls here (PA9 is one), so this image uses its own minimal start-up and skips `mchfMain`. Before: `docs/reports/bsp-flash.md`, `board-io.md`, `rf-switch.md`.

## Read only

- `docs/hardware-reference.md` § Hardware: the clocks and power lines, the display and panel start-up lines (about lines 25-49), the TX/RX lines. `docs/pin-map.md` § TX-side pins and the rows for PC13, PI1-PI3, PI8, PD2, PD3, PD7.
- Fork, branch `pmr171` `7f463a88`: `mchf-eclipse/Makefile:208-235` (the `PMR171_CAT` and `PMR171_BOARD` blocks); `basesw/ovi40-h7/Src/main.c:125-176` (start-up order: `SystemClock_Config`, `MX_GPIO_Init` at `gpio.c:70`, the I2C/SPI inits, `mchfMain`); the LCD layer `drivers/ui/lcd/ui_lcd_hy28.c` (find its SPI display path and text drawing by symbol). 2.12.2 has no ST7789 start-up: write it from our table.
- `tools/build-uhsdr.sh`, `tools/check-pmr171-layout.sh`, and `tools/pinmap/pinmap.py`'s header (it lists every GPIO setup in an image).

## What the code does now

- `-DPMR171_BOARD` (H7 only) links the app at `0x08020000`, keeps the config store in sectors 10-11 and refuses flash writes outside 10-13; `tools/build-uhsdr.sh firmware-pmr171` builds with it and `-DPMR171_CAT` and runs the layout check.
- Nothing in the fork knows the PMR-171's pins, panel or power hold yet.

## What to change

Worktree `~/Work/pmr171-wt/first-boot`, branch `first-boot` here, with the fork at its `uhsdr/` on branch `first-boot` from `origin/pmr171`. The coordinator makes both and sets the commit identity.

1. A boot-test build flag (your name, e.g. `-DPMR171_BOOT_TEST`, needing `-DPMR171_BOARD`): `main` sets PC13 high first (power hold), runs the stock clock settings from the docs, sets up only the pins on an allow-list (a header: PC13, SPI2 on PI1-PI3, panel select PD7, data/command PI8, backlight PD2, each with its `docs/pin-map.md` row), starts the panel, then loops. It never calls `mchfMain`, never sets up I2C, SAI, SPI3/4/6, timers, USB or Ethernet, and never touches PH7/PH8 (the expander bus) or any TX-side pin.
2. ST7789V start-up on SPI2 from our table, in the LCD layer so later jobs reuse it, with the panel's software reset in place of the expander reset bit. The loop draws a short text (firmware name, build time, a counter) using UHSDR's fonts.
3. Heartbeat for SWD: a boot-stage word, a loop counter and a fault record (HardFault stores its PC and a marker) at fixed RAM addresses in a named section, listed in the report.
4. TX compiled out: with the flag, no code path can key: assert it at build time (no reference to the TX-side pins' setup or to `RadioManagement_SwitchTxRx` in the image).
5. `tools/check-pmr171-pins.py <elf>` (run with `~/Work/.venv/bin/python -I`): runs `tools/pinmap` on the built image and fails if any pin outside the allow-list is set up at all, or any write to PH7/PH8 appears. Negative test: it must fail on the OVI40 reference ELF.
6. `tools/build-uhsdr.sh firmware-pmr171-boot`: builds with the flags and runs the layout check and the pin check.

## Leave alone

No device, no `openocd`, no flashing. Upstream targets and `firmware-pmr171` behave as before. `firmware/`, `pmr171/`. Commit nothing from `vendor/` or `swd/`, and no stock disassembly or byte dumps. Docs describe features plainly, with no legal commentary (`CLAUDE.md`).

## Checks

- `tools/build-uhsdr.sh both` unchanged (5 and 40 warnings); `firmware-pmr171` passes; `firmware-pmr171-boot` passes both checks; the pin check fails on `build/uhsdr/fw-i40h7.elf` (copied in); `make -C firmware check test`.
- One heavy build at a time: `pgrep -c make` before each build; if another runs, wait in a loop capped at 20 minutes that says why it gave up.
- Small commits, plain one-line messages, no trailers; push each, in both repositories (`git push -u origin first-boot` the first time).
- Context: past about 150k tokens with work left, commit, push, list what's left in the report and stop.

## Done when

All checks pass on the final commits. Report at `docs/reports/first-boot.md` (at most 80 lines): commits in both repositories, the allow-list, the heartbeat addresses, the image size, the device steps for the first run (flash only with the owner's OK, after the restore drill), Next.

## After

The coordinator merges `first-boot` into `master` here and `pmr171` in the fork, then the SWD runner (roadmap 9).
