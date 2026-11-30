# panel-fix: three receive-only images for the black screen, the fan fix, and SPI2 in the pin record

Agent: pmr171-dev, Opus high (start-up code that runs on the radio). Call budget 42, hard: about 6 for reading, 16 for code and tests, 12 for builds, the last 8 for the plan and the report. Items are in priority order: if calls run short, the last ones go undone. Written 30 Nov 2026 20:06 UTC by the coordinator. Building lane, both repositories.

## Why

`docs/reports/panel-boot-diff.md`: the boot test, which lit the panel, keeps SPI2 driving its pins (AFCNTR) and never touches the panel's reset on expander 0; the full image releases SCK and MOSI after every byte and holds the reset low from `expander_start` until its pulse. The next receive-only run flashes these images in order and stops at the first that lights the screen, so each must differ from the one before by one change.

## Read only

`docs/reports/panel-boot-diff.md` (all of it), `docs/reports/rx-screen.md` (how diag words were added and decoded), `docs/device-runs.md` § the rx-power plan, `tools/swd/run.py` by function (`diag`, the `gpio` row), the code the report names by file and line.

## What to do

1. **Image A** (fork commit 1 on `panel-fix`): `MasterKeepIOState = SPI_MASTER_KEEP_IO_STATE_ENABLE` in `MX_SPI2_Init`, and check the re-init in `UiLcdHy28_SpiInit` keeps it. Add to `pmr171_diag`, at its end: exp 0's input port read once after `Pmr171Expander_PanelReset` (bit 5's real level), and SPI2's `CFG2` read after the panel start-up; decode both in `run.py`'s diag (host test). No other change in behaviour.
2. **Image B** (commit 2): A plus exp 0 bit 5 left an input (`expander.c` start config 0x00C0 to 0x00E0) so the line floats to its pull-up as in the boot test; the pulse then does nothing, the software reset stays. Update `firmware/expander`'s tests.
3. **Image C** (commit 3): B plus D/C set before the select in `UiLcdHy28_St7789_BusWrite`.
4. **The fan** (its own commit after C, so a run can take C with or without it; say which images have it): PG12 driven low in `Pmr171Power_HoldEarly` right after PC13 (GPIOG clock, level low, then output). Read `spi.c`'s SPI6 MSP init: if it sets PG12 up and SPI6 has no user on the PMR-171, keep PG12 out of it under `PMR171_BOARD` (or leave SPI6 off; your call, say why). `tools/check-pmr171-pins.py` passes.
5. **SPI2 in the pin record:** the `gpio` row also reads SPI2's `CR1`, `CFG1` and `CFG2` (`0x40003800`, `+0x08`, `+0x0C`) and prints AFCNTR, SSM, MASTER, the mode and MBR, so a read on the stock shows whether it keeps its SPI2 pins driven. Read only, no halt; host test with the stand-in.
6. **Builds:** `tools/build-uhsdr.sh firmware-pmr171-rx` at A, B and C (and C with the fan if item 4 is done), one at a time; copy each to `build/flash/rx-<fork short sha>.elf` in the main checkout and give the sha256 in the report.
7. **The plan:** in `docs/device-runs.md`, a `panel-fix` run after the rx-power plan: on the stock, on and awake, the owner's off and on first, `verify-app`, `verify-store` (and `save-store` when only sector 14 differs), `gpio --label stock-spi2`; flash A, `diag`, ask the owner what the screen shows; if black, B, then C; stop at the first that lights it; `restore-all --write`, both verifies. About 25 minutes.
8. **Report** `docs/reports/panel-fix.md`, at most 40 lines: each item with commits and tests, the images and their hashes, the warnings, what each run result would mean, Next.

## Leave alone

No device calls. TX paths, `firmware/txpolicy/`, the config ids. The `panel-exp` fork branch (an experiment, never merged).

## Checks

On the final commits: `make -C firmware check test`; `~/Work/.venv/bin/python -m pytest -q` in `pmr171/` and the runner's tests; `tools/build-uhsdr.sh firmware-pmr171`, then `firmware-pmr171-rx` (the image builds above count), one at a time. Before each build, run `p=$(pgrep -o -f '^[^ ]*bash [^ ]*build-uhsdr\.sh') && timeout 1500 tail --pid=$p -f /dev/null`. Warnings stay 37 (rx 37), or the report names each new one; the layout, EEPROM, pin and bool-order checks pass.

## Done when

Branch `panel-fix` is pushed in both repositories (worktrees and bases in the start message). Hand back at most 8 lines.
