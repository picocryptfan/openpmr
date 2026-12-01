# panel-diag: a boot test to compare pins against, and a full image that says what the panel got

Agent: pmr171-dev, Opus high (code that runs on the radio). Call budget 38, hard: about 6 for reading, 18 for code and tests, 6 for builds, the last 8 for the plan, docs and the report. Items are in priority order: if calls run short, the last ones go undone. Written 30 Nov 2026 about 21:10 UTC by the coordinator. Building lane, both repositories.

## Why

Our receive-only image runs with the backlight on and the screen black, while it sends the panel about 200,000 bytes a second with no SPI2 error. The boot test lit the same panel with the same start-up table (`ui_lcd_st7789.c`, `first-boot-2.md`). Three one-change images (`docs/reports/panel-fix-run.md`) all stayed black: SPI2 pin drive between bytes, the panel reset line, and the D/C-select order are ruled out, and so is everything else ranked in `docs/reports/panel-boot-diff.md`. Two unknowns are left: the pin state the boot test had while lit (it inherits what the stock's bootloader leaves), and what our full image actually sends the panel after its start-up.

## Read only

`docs/reports/panel-fix-run.md`, `panel-boot-diff.md`. In the fork (`uhsdr/mchf-eclipse/`): `drivers/ui/lcd/ui_lcd_hy28.c` around 2334-2420 (the ST7789 glue) and 950-990 (`UiLcdHy28_WriteIndexSpi`), `drivers/ui/lcd/ui_lcd_st7789.[ch]`, `drivers/pmr171/pmr171_boot_screen.h`, `pmr171_power_glue.h` (`pmr171_diag_t`). Here: `tools/swd/run.py` (`diag_symbol`, `decode_diag`) and `tools/swd/test_run.py`.

## What to do

1. **Boot test image:** build `tools/build-uhsdr.sh firmware-pmr171-boot` on your branch before any change, copy the image to `build/flash/boot-<fork short sha>.elf` in the main checkout, and check that the runner's `flash-boot-test` row takes it (no device call: the row's refusals and checks only, as `test_run.py` does).
2. **Command log, in every image:** in the fork's two command paths (`UiLcdHy28_St7789_BusWrite` with `is_data` false, and `UiLcdHy28_WriteIndexSpi`), keep the first 48 commands (byte, the length of the data block that follows it, `HAL_GetTick()`), and a saturating 16-bit count of every command byte value for all time, in a new diag struct found by its symbol. `decode_diag` prints the log and every nonzero count by name where the ST7789 names it (0x01, 0x10, 0x11, 0x28, 0x29, 0x2A-0x2C, 0x36, 0x3A, 0x21). Host test of the decoder with a made-up read.
3. **Panel read-back, in every image:** right after `St7789_Init` in `UiLcdHy28_ReadDisplayId_ST7789`, read RDDID (0x04), RDDST (0x09) and RDDPM (0x0A) with the select held low across the command and the read, D/C low for the command, high while clocking 0x00 for the reply, from SPI2's MISO (PI2, set up as AF5 already). Keep the raw bytes and the dummy-clock handling the datasheet asks for. If PI2 isn't wired to the panel the bytes read as the line's idle level: that is still an answer, and the report says so. No change to the panel's state: reads only.
4. **Re-start at 5 s, its own commit, last on the branch:** once, about 5 s after start, from the main loop (never from an interrupt, never inside a bulk write: wait for the select to be high), run `St7789_Init` and `Pmr171_BootScreen_Draw` through `st7789_bus`, mark the tick in diag, then let the UI carry on. The coordinator merges the branch without this commit.
5. **Build** `firmware-pmr171-rx` with all four, copy it to `build/flash/rx-<fork short sha>-diag.elf` in the main checkout.
6. **Plan** in `docs/device-runs.md`, after panel-fix: panel-diag, its steps as panel-fix's (the stock checks first; the owner notes the AF and RF settings; each flash needs their OK in the thread): (a) flash the boot test, the owner says what's on screen, `gpio --label boot-lit` and `diag` if the row reads the boot test's heartbeat; (b) flash the diag image, the owner says what's on screen before and after about 5 s, `diag` at about 20 s, `gpio --label rx-diag`; (c) `restore-all --write`, `verify-app`, `verify-store`, and the settings check (step 8 of panel-fix). Say what each answer would mean: text from the boot test plus a pin difference names the next fix; the UI appearing after the re-start means the first start-up fails at boot time; the boot text appearing but no UI means the UI's own bytes are at fault (the log and counts show which); still black after the re-start, with pins matching the boot test's, means look at the SPI2 kernel clock and the stock's /4.
7. **Report** `docs/reports/panel-diag.md`, at most 35 lines: each item with its commits and tests, the new diag fields, the warnings, the images and their names, Next.

## Leave alone

No device calls. No config ids, no TX path, `firmware/txpolicy/`. Never write the serial EEPROM or flash sectors 0, 14 or 15. Commit nothing from `vendor/` or `swd/`.

## Checks

On the final commits: `~/Work/.venv/bin/python -m pytest -q tools/swd`; `make -C firmware check test`. `tools/build-uhsdr.sh firmware-pmr171-boot`, `firmware-pmr171`, then `firmware-pmr171-rx`, one at a time; before each, `p=$(pgrep -o -f '^[^ ]*bash [^ ]*build-uhsdr\.sh') && timeout 1500 tail --pid=$p -f /dev/null`. Warnings stay 4, 37 and 37, or the report names each new one; the layout, EEPROM, pin and bool-order checks pass.

## Done when

Branch `panel-diag` is pushed in both repositories with the checks passing, and both images are in `build/flash/` (the worktrees and base commits are in the start message). Hand back at most 8 lines.
