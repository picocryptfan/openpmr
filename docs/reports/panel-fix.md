# panel-fix: three receive-only images for the black screen, the fan, SPI2 in the pin record

Branch `panel-fix` in both repositories: here from master d82b701, the fork from `spi-speed` 44a41d89 (paths under `uhsdr/mchf-eclipse/`). No device calls.

## Items
1. Image A, fork aafc5dc6: `MasterKeepIOState` ENABLE in `MX_SPI2_Init` (`basesw/ovi40-h7/Src/spi.c`). `UiLcdHy28_SpiInit` re-inits the same handle (`hspiDisplay` is `hspi2`) and never sets the field, so AFCNTR stays on. Diag words 14-15: exp 0's input port read after `Pmr171Expander_PanelReset` (pins | read status << 16 | done << 24) and SPI2 `CFG2` after the panel start-up. Runner (here, 3d020a8): `DIAG_WORDS` 16, decoded in `screen_lines`; `test_diag_decodes_two_reads` and `test_diag_panel_reset_failed` extended.
2. Image B, here 99fa50f: exp 0 start config 0x00C0 to 0x00E0 (`firmware/expander/expander.c`). The pulse's writes reach only the output register, so the line floats to its pull-up; the software reset stays. `test_startup` checks the config and that bit 5 writes leave it an input. B uses A's fork commit, so its file name carries this repository's sha too (the brief's `rx-<fork sha>` would clash).
3. Image C, fork 9d9d14f9: `UiLcdHy28_St7789_BusWrite` sets D/C, then the select.
4. Fan, fork 3a45e396, only in the fan image (C plus this): `Pmr171Power_HoldEarly` enables the GPIOG clock, writes PG12 low, then makes it a push-pull output, right after PC13. SPI6's MSP init already skips its pins under `PMR171_BOARD` (`spi.c`), so it never takes PG12 back; SPI6 itself stays on for `hmc1023_ll_spi_tx`, which reaches no pin here. Pin check passes (PG12 was on the allow-list; the lights driver sets the same mode later).
5. SPI2 in the pin record, here 3d020a8: the `gpio` row adds `mdw 0x40003800 4` (CR1, CR2, CFG1, CFG2; read only, no halt) and prints `SPI2 CR1 .. CFG1 .. CFG2 ..: SPE, AFCNTR, SSM, MASTER, mode, MBR /n`. Tests: `test_gpio_label_and_decode`, `test_dry_run_read_rows` (stand-in). `test_diag_refused_without_the_symbol`'s not-RAM case now gives a 64-byte size, so it still reaches the address check.
6. Builds, each `tools/build-uhsdr.sh firmware-pmr171-rx`: 37 warnings, layout, EEPROM and pin checks ok, flash guard 59/59. In `~/Work/pmr171-open-source/build/flash/`:
   - A `rx-aafc5dc6.elf` (fork aafc5dc6, here 3d020a8) 67c95a5069e777eb602dcf8133e969bdf0434918d27441e48e65f2ec85cca6e0
   - B `rx-aafc5dc6-m99fa50f.elf` (fork aafc5dc6, here 99fa50f) 8642ed0b0d9bc64453f61da70e75a85656c123de9301cb30b076e64c5c3c861d
   - C `rx-9d9d14f9.elf` (fork 9d9d14f9, here 99fa50f) cfabc0ebe22b626efb7affb440cb57f1c98a1221fad3a8bbcb409d43386a11ca
   - C with the fan `rx-3a45e396.elf` (fork 3a45e396, here 99fa50f) c4a71ea9925cec569e6deb3850ae7844e6bca06e8d1419d515197b54a7621928
7. Plan: `docs/device-runs.md` § Plan: the black screen, one change at a time (panel-fix), 36d2e25.

## What each result would mean
- Stock `gpio --label stock-spi2` with AFCNTR 1: the stock keeps its panel pins driven, which backs A.
- A lights: SPI2 letting go of SCK and MOSI between bytes was the cause; keep A's line for the merge.
- A black: `exp 0 inputs` bit 5 low means the panel was still in reset (a failed write or a wrong bit number); high means it was released. The `SPI2 CFG2` line must show AFCNTR 1, or A did not take.
- B lights: our hardware reset (the hold from `expander_start` or the pulse) kept the panel from starting. Bit 5 low under B means something else holds the line low.
- C lights: this panel needs D/C settled before its select.
- All black: rows 1-3 of `panel-boot-diff` are ruled out; next are rows 4-6 (other SPI2 users, NSS pulse), or the boot test's SPI code run inside the full image.

## Warnings and checks
Warnings 37 in each rx build, none new. Final checks on here 99fa50f (code; 8c21268 and later add docs only) and fork 3a45e396: `make -C firmware check test` exit 0, no failures; `pytest` in `pmr171/` 35 passed; runner `test_run.py` 164 passed, 1 skipped (`test_diag_symbol_in_the_rx_power_elf`: the rx-power ELF is gone; with it back it would fail, as that image's block is 14 words); `firmware-pmr171` rc 0, 37 warnings, layout, EEPROM, pins, saicheck 15/15, bool order 95 files 0 failing.

## Out of date
- `docs/reports/panel-trace.md` § 4 lacks the keep-IO-state row (from `panel-boot-diff`).
- After the merge the runner refuses `diag` on images whose `pmr171_diag` is under 64 bytes: every image before A, the rx-power plan's `rx-ebc3f03b.elf` among them.

## Next
Review and merge both `panel-fix` branches (fork into `pmr171` only with the image that lit the screen, or all of A and the fan if the review takes them as they are); then the panel-fix run with the owner (plan above). The fan image can be skipped when the screen is the only question.
