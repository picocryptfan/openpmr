# rx-power: why the receive-only image kept the screen black and turned the radio off

Agent: pmr171-dev, Opus high (power and start-up code that runs on the radio). Call budget 45, hard: about 10 for reading, 20 for code and tests, 6 for builds, the last 9 for the report. Items are in priority order: if calls run short, the last ones go undone. Written 30 Nov 2026 15:05 UTC by the coordinator. Building lane, both repositories.

## Why

The first run of the receive-only image (`build/flash/rx-eab2844b.elf`, fork `eab2844b`) on 30 Nov 2026: written 14:49 UTC, heartbeat stage `0x15` main loop at 19 s (loop counter moving, no fault). But the owner saw a black screen and unlit keys ("like its powered off"), and by 14:52:48 the radio was off and SWD refused. With the owner holding Power from about 14:55, the MCU answered only in windows of about 1 s, a dozen times, until a write's `reset halt` caught it: with the core halted the radio stayed on while Power was held, and the stock was restored at 14:58. So our image itself cut the power within about a second of each start with Power held. The boot test image (`fw-i40h7-pmr171-boot-abc81d6b.elf`, 03:32 UTC) showed text and stayed on. No other image may be flashed until both are fixed.

## Read only

- `docs/hardware-reference.md`: search `**Power** (stock)`, `switched with the PC13 power hold`, `runs the power-on step` (the stock: PC13 high early in `main`, expander 2 bit 5 low and bit 6 high, the display driver pulses expander 0 bit 5; a 3 s hold turns it off).
- `docs/reports/rx-boot.md`, `docs/reports/first-boot.md`, `docs/reports/boot-fixes-2.md`, `docs/reports/panel-ui.md` (by section), `docs/device-runs.md` § Plan: the receive-only image.
- The fork at `eab2844b` and at `origin/pmr171`: `uhsdr_board.c` (`Board_PowerDown_Init`, `Board_HandlePowerDown`, `Board_Powerdown`), `ui_driver.c` (the power button, `STATE_HANDLE_POWERSUPPLY`, the backlight and dimming), the PMR-171 key map and panel glue, by function.

## What to do

1. **Power:** list with file and line every path in the PMR-171 build that clears the power hold (PC13, or the expander bits switched with it), and say which one fired at 14:52 and at each start with Power held (a guess is labelled one). Fix: the hold set as early as the stock sets it; power off only on a 3 s hold of Power after start-up, and only once the key has been seen released since start-up (a key held at power-on never counts); a short press never powers off; the stores saved before power-off as UHSDR does. A host test of the decision as a pure function (key samples over time in, power off or not out), with the held-at-start case.
2. **Black screen and unlit keys:** find why, against the boot test image `abc81d6b`, which showed text (the backlight and key lights, the power-on step's expander bits, the dimming level, which display driver UHSDR picked). Fix it; if code alone can't settle it, add the state that would (backlight level, the expander words, the display driver id) to the heartbeat block for `tools/swd` to read, and say what that read decides.
3. **Report** `docs/reports/rx-power.md`, at most 40 lines: each item with evidence, tests and commits, the warnings, and what the next device run must show (the screen draws, the keys light, a 3 s hold turns it off, a short press doesn't, Power held at start doesn't).

## Leave alone

No device calls. `firmware/txpolicy/`, TX paths, config ids, the APRS files (`aprs-tx-fix` runs meanwhile on its own branches). Commit nothing from `vendor/` or `swd/`.

## Checks

On the final commits:
- `make -C firmware check test`; `make -C firmware hamlib`; `~/Work/.venv/bin/python -m pytest -q` in `pmr171/`.
- `tools/build-uhsdr.sh firmware-pmr171-rx`, then `firmware-pmr171`, then `firmware-pmr171-negtest`, one at a time. Before each build, run `p=$(pgrep -o -f '^[^ ]*bash [^ ]*build-uhsdr\.sh') && timeout 1500 tail --pid=$p -f /dev/null`. Warnings stay 37, or the report names each new one; the layout, EEPROM, pin and bool-order checks pass.

## Done when

Branch `rx-power` is pushed in both repositories, with the checks passing (worktrees in the start message). Hand back at most 8 lines.

## After

An Opus xhigh review of everything in the fork since `eab2844b` that the receive-only image links, before it is flashed again.
