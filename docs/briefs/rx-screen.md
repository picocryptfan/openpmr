# rx-screen: the black screen and the power-off, from the first run of the receive image

Agent: pmr171-dev, Opus high (start-up and power code that runs on the radio). Call budget 45, hard: about 10 for reading, 20 for code and tests, 6 for builds, the last 9 for docs and the report. Items are in priority order: if calls run short, the last ones go undone. Written 30 Nov 2026 17:45 UTC by the coordinator. Building lane, both repositories.

## Why

The first run of the receive-only image (`docs/reports/rx-power-run.md`) booted and ran, but the screen stayed black with the backlight on, and the power-off left the MCU running. The owner can't check the knob, keys or audio until the screen draws.

## Read only

`docs/reports/rx-power-run.md` (all of it), `docs/reports/rx-power.md`, `docs/reports/panel-ui.md`, `docs/reports/board-io.md` and `docs/reports/first-boot.md` (the stock's display start), `docs/hardware-reference.md` (search display, expander, PC13, power), `docs/stock-firmware.md` (search power). Then the fork code they name: `drivers/ui/lcd/ui_lcd_st7789.c`, `ui_lcd_hy28.c` under `PMR171_BOARD`, `drivers/pmr171/pmr171_power_glue.c`, `Board_Powerdown` in `hardware/uhsdr_board.c`, and `tools/swd/run.py` (`landed`, `diag`).

## What to do

1. **The black screen (A):** list every difference between the stock's display start and ours: the reset through expander 0 bit 5 and its timing, the init sequence (sleep out, colour mode, MADCTL, inversion, display on), the SPI mode and select handling for writes, the window and RAM-write commands. Fix what the evidence points to, with host tests in panel-ui's style. Add what one device run would need to tell the rest apart to `pmr171_diag` (for example the pixel writes made and the last command sent), with the `tools/swd` decoder and its tests updated. Grow the block only at its end.
2. **Power-off (B):** find what the stock does at power-off from the docs, and match it after PC13 goes low: the rails it switches off, then its low-power mode with its wake on the Power key, so that a press turns the radio on again. If the docs don't settle the wake path, do only what's safe and write the rest under Next. A host test for the order of steps, if the code allows one.
3. **Runner and plan (C, D, E):** `landed` accepts openocd's byte count rounded up to 32 bytes and nothing else, with pytest cases. In the rx-power plan in `docs/device-runs.md`: step 1 starts with the radio on and awake, and runs `save-store` then `verify-store` again when only sector 14 differs; step 3 reads `diag` at about 5 s.
4. **Report** `docs/reports/rx-screen.md`, at most 45 lines: each item with its tests and commits, the differences found and which were fixed, what the next device run would show, the warnings, Next.

## Leave alone

No device calls. Leave `build/flash/` alone; the coordinator copies an image there after a review. `firmware/txpolicy/`, the TX path, the config ids. Our firmware never erases or writes flash sectors 0, 14 or 15, or the serial EEPROM.

## Checks

On the final commits:
- `make -C firmware check test`; `make -C firmware hamlib`; `~/Work/.venv/bin/python -m pytest -q` in `pmr171/` and in `tools/swd/`.
- `tools/build-uhsdr.sh firmware-pmr171`, then `firmware-pmr171-rx`, one at a time. Before each build, run `p=$(pgrep -o -f '^[^ ]*bash [^ ]*build-uhsdr\.sh') && timeout 1500 tail --pid=$p -f /dev/null`. Warnings stay 37, or the report names each new one; the layout, EEPROM, pin and bool-order checks pass (a new pin touched must be named in the report).

## Done when

Branch `rx-screen` is pushed in both repositories, with the checks passing (the worktrees and base commits are in the start message). Hand back at most 10 lines.
