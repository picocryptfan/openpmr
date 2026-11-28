# main-screen: report

## Commits

- `033ae96` (here): `tools/panelsim/mainbuild.py`, `main/host.c`, `main/sim_main.c`, `main/stubs.c`, `stub/main/uhsdr_mcu.h`, three main scenes in `check.py`.
- Next commit: this report and the README section. The fork is unchanged (no fork branch commits).

## How it runs

- The whole of `ui_driver.c` links. Built with the firmware's own compiler and H7 flags, run under `qemu-arm-static` as a Linux program, so the types, sizes and float maths are the firmware's. A native `cc` build was tried first: `ulong` against `uint32_t` prototype clashes (errors) and `%ld` format warnings make the fork not build clean on x86-64 without fork changes.
- Real and stubbed: listed in `tools/panelsim/README.md` § Main scenes. 83 function stubs and 25 data objects, made from the fork's prototypes; three set by hand.
- Defaults chosen: 40 frames; frequencies 14.200 MHz USB, 7.074 MHz LSB; 13.8 V and 9.0 V; area thresholds 200 (frequency, S-meter) and 300 (scope, waterfall) non-black pixels; `-Wno-format-truncation` (the firmware's LTO build doesn't report these; at `-O2` without LTO five appear in `ui_driver.c`).

## Checks (on `af55adc`, code as `033ae96`)

- `check.py`: host build 0 warnings; main build 0 new fork warnings (the one known: `samples` set but not used, `ui_driver.c:5894`, which the firmware build also gives), 0 in panelsim's own files. **2/5 scenes pass**: `boot` and `test` pass; `main`, `lsb` and `battery` FAIL.
- The failures, the same in all three: many "byte sent with the panel select high" and "pixel past the end of window (308, 319, 140, 151)". Not diagnosed (out of calls). Either the fork's UI writes to the ST7789V outside `UiLcdHy28`'s select handling and overruns a 12x12 window at the right edge (a real finding for the panel port), or the recorder misses a select edge. Next job: find the first failing record and the call that made it (gdb on the qemu run, a breakpoint in `spi_byte` when the select is high).
- Each main scene sends 6436 commands, the same count in all three (worth checking that the scene changes reach the screen). `check.py` prints only the first 10 errors per scene, all bus errors, so whether the area checks pass is not shown; the PNGs are written (`build/panelsim/main.png`, `lsb.png`, `battery.png`) and not yet looked at.
- `make -C firmware check test`: passes (cat + channel_manager, txpolicy, calib 0 failed). Fork builds: not needed, fork unchanged.

## Stock screen comparison

Not done: needs the PNGs looked at against `docs/stock-firmware.md`'s screen notes.

## Next

1. Find the select-high writes and the window overrun (above); fix in the fork if real, in its own commit, with the fork builds.
2. Look at the three PNGs, confirm the area checks, compare with the stock screen notes.
3. Cheap extra scenes: the menu open (needs `ui_menu.c` real instead of stubbed), a TX-refused message from `firmware/txpolicy/`.
