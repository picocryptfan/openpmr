# build-tidy report

Branch `build-tidy` here and in the fork (`pmr171-uhsdr`). Written 30 Nov 2026.

## Items

1. Mismatch, fork `26557de3`: `Pmr171Vox_Holding` and `Pmr171Vox_Locked` return `int` in `drivers/pmr171/pmr171_vox_glue.h` and `.c`. Before: the glue defined `Holding` with UHSDR's `bool` (an int, 0 or 1); `radio_management.c` (the PTT handler) read that int; `pmr171_ft8_glue.c` includes `fx.h` (`stdbool.h`) first, so it declared `_Bool` and read it as one. After: all three see one `int`, 0 or 1; the handler's `== false` and the FT8 glue's `||` give the same results. `Locked` (read by `ui_menu.c` as UHSDR's bool, no warning) changed too, so the header has no `bool` across the boundary. No other `-Wlto-type-mismatch` or `-Wbuiltin-declaration-mismatch` in any of the five builds' logs.
2. Objects, fork `5fc54c19`: after the object list is made, each `$(PMR171_FW)/*.o` maps to `build-fw/*.o` (link order kept), built by its own rule with the same flags, its `.d` beside it; `clean-firmware` removes `build-fw/`, so a change of flags leaves nothing stale. `build-*/` is already in the fork's `.gitignore`. Sources aprs-rx adds to `SRC` from `PMR171_FW` are mapped too. The brief's `find` printed nothing after each of the five builds.
3. Baseline: `tools/warnings-baseline` unchanged, its counts are what the builds now give: both 38 (plain firmware, untouched), firmware-pmr171 37, boot 4, rx 37, negtest 37. The one warning that went: `type of 'Pmr171Vox_Holding' does not match original declaration [-Wlto-type-mismatch]` (negtest 38 to 37, against master's log; the baseline already listed 37).

## Checks (fork 5fc54c19, this repo 9db0385 plus this report)

- `make -C firmware check test`: pass (the first run hit my 400 s timeout in `test_flash_store`; rerun with 2400 s, rc 0, no failed counts). `make -C firmware hamlib`: pass. panelsim: 5/5 scenes, 0 warnings.
- `tools/build-uhsdr.sh` both, firmware-pmr171, -boot, -rx, -negtest, one at a time after the lock: all rc 0, 0 errors; layout, EEPROM, pin and SAI checks and their negative tests pass.

## Next

Coordinator merges both branches; with aprs-rx's Makefile change, check its new `firmware/` sources build into `build-fw/`.
