# panelsim: the PMR-171 panel on the host

Builds the fork's LCD code with plain `cc`, records every byte it sends the ST7789V, decodes that stream into a 320x240 RGB565 frame and writes it as a PNG. It shows what the panel would show, without the radio.

```
~/Work/.venv/bin/python -I tools/panelsim/check.py
```

Prints one line per scene and a summary, writes `build/panelsim/boot.png` and `build/panelsim/test.png` (gitignored), and exits 0 only when every check passes.

## What runs

- Real code from the fork (`uhsdr/mchf-eclipse`, built with `-DPMR171_BOARD`): `drivers/ui/lcd/ui_lcd_hy28.c` (UHSDR's LCD layer, whole file), `ui_lcd_st7789.c` (the start-up table, windows, the boot test's text), `ui_lcd_hy28_fonts.c`, the boot test's screen (`drivers/pmr171/pmr171_boot_screen.h`), and the real headers, `pmr171_boot_pins.h` included.
- Stubs (`stub/`): `uhsdr_board.h` (GPIO ports as plain registers, SPI2, `HAL_Delay`, the OVI40 LCD pin names, the layout table), `uhsdr_board_config.h` (the display switches of an OVI40 H7 build), `spi.h`, `fmc.h`, `arm_math.h`. `sim.c` implements them: a GPIO write updates the port, and each SPI2 byte is recorded with the data/command level (PI8), the panel select (PD7), the other SPI2 selects (PB13, PG3, PD6, PG7) and the SPI mode; select rises, delays and the backlight (PD2) are recorded too. Starting the parallel bus or SPI DMA stops the run.

## Scenes

- `boot`: the boot test's screen (`Pmr171_BootScreen_Draw`, then "loop 1"), through a bus written as the boot test's own `lcd_write`.
- `test`: `UiLcdHy28_Init` (it must pick `DISPLAY_ST7789V_SPI` at 320x240), then through UHSDR's primitives: each of the six fonts, a filled rectangle, an outlined one, a line, a double line, a point and a 200x64 spectrum-style bulk block (`BulkPixel_Put` and `BulkPixel_PutBuffer`). SPI2 starts in the OVI40 mode 3, so the display type must switch it to mode 0.

## What the check tests

- The start-up: parsed from the Panel start-up line of `docs/hardware-reference.md` (commands, parameters, the 120 ms after sleep out), with the software reset 0x01 and at least 120 ms standing in for "reset"; then the fill: 0x2A 0-319, 0x2B 0-239, 0x2C and 76800 black pixels.
- The bus: every byte with the panel selected, the other selects high, mode 0; no select rise inside a pixel.
- The decoder: commands 0x00 (NOP), 0x01, 0x10/0x11, 0x20/0x21, 0x28/0x29, 0x2A, 0x2B, 0x2C, 0x36, 0x3A and the table's power and gamma commands; any other command, a parameter without a command, a memory write while asleep or outside MADCTL 0x60 / COLMOD 0x05, a window outside the frame or a pixel past its window fails the scene.
- The end state: awake, display on, inversion on, backlight on.
- The boxes: each box the scene lists in `build/panelsim/<scene>.man` holds what it says (filled and line boxes one colour, exact count; the outline its ring; text only its two colours; the 8-bit font blends with a tenth of the box near white; the spectrum block exact counts per colour), and every pixel outside the boxes is black.

The PNG shows colours as the panel does with inversion on (the stock setting); unwritten pixels are magenta.

## Record format (`build/panelsim/<scene>.rec`)

Two bytes per record: `0x10 | flags, byte` for an SPI2 byte (flags: 1 data, 2 panel select high, 4 another select low, 8 not mode 0); `0x30, 0` select rise; `0x50, level` backlight; `0x40` then 4 bytes little-endian for a delay in ms.

The main build (`sim_main.c`) adds `0x60, byte` for a print's box and text (x, y, w, h, background, the text, a 0), `0x61, 0` its end and `0x62, 0` the scene's start, and `0x63, byte` for a print made while a band is open (`UiLcdHy28_BandBegin/End`, read through `main/sim_lcd.c`, which builds the fork's `ui_lcd_hy28.c` whole): its first row and row count in the band, then its box's pixels in those rows as drawn into the band, high byte first. When the band's full-width window is complete, each such box must hold exactly those pixels, else the scene fails "band sent other pixels for text ..."; a print made outside a band keeps the covered-text rule. `check.py` first runs the rule on six hand-made cases (`band_selftest`: a band that sends the print as drawn passes; one that erases it, sends other pixels, or sends old pixels after a new print fails, as does a narrow window over half a text; a band that cuts a print and then a fill over the whole print passes).

## Main scenes (`main`, `lsb`, `battery`)

UHSDR's own main screen, built by `mainbuild.py` with the firmware's compiler and flags (`arm-none-eabi-gcc`, Cortex-M7, `-O2`, `-DPMR171_BOARD`, the H7 HAL and CMSIS headers) and run as a Linux program under `qemu-arm-static`. Needs both on the PATH.

- Runs for real: `ui_driver.c`, `ui_spectrum.c`, the LCD layer and fonts, `ui_lcd_layouts.c`, `ui_configuration.c` (the defaults), `radio_management.c`, `audio_filter.c` and `drivers/audio/filters/*.c`, `osc_interface.c` (its dummy oscillator), `uhsdr_main.c` (`TransceiverStateInit` only; the linker drops the rest), the TX policy and its glue, and the CMSIS DSP sources the scope needs (FFT, magnitude, tables).
- `main/host.c`: start-up, newlib's file and heap hooks as Linux calls, and the AHB/D3 and core register ranges mapped as plain memory. The APB range clashes with qemu's own mappings, so the SPI2 handle points at a plain struct.
- `stub/main/uhsdr_mcu.h`: the fork's header with the GPIO helpers turned into recorded calls; put first in each file with `-include`.
- `main/stubs.c`: made from the fork's own prototypes, so the compiler checks each signature. Every function returns 0, false or nothing; pointer returns give 4 KB of zeros (an empty string). Data objects are zeroed. Set by hand, at the end: `HAL_ADC_GetValue` (ADC1 reads the scene's supply voltage, 13.8 V or 9.0 V; ADC2 and ADC3 read 0), `AudioDriver_SetProcessingChain` (sets only `ts.filters_p`), `hUsbHostHS`.
- `main/sim_main.c`: the recorder (same format as `sim.c`) and the scene: `TransceiverStateInit`, `UiLcdHy28_Init`, the dummy oscillator, `UiDriver_StartUpScreenInit`, `UiDriver_Init`, `AudioFilter_SetDefaultMemories`, `UiDriver_StartUpScreenFinish`, then a fixed frequency and mode (`main` 14.200 MHz USB, `lsb` 7.074 MHz LSB, `battery` as `main` at 9.0 V), then 40 frames of `UiDriver_TaskHandler_MainTasks`, each with a new block of synthetic I/Q (five carriers over noise, one switching level every 4 frames) in the scope's ring buffer and the scope and waterfall timers run out.
- The check: the same bus, start-up and end-state checks as the other scenes, then each `area` line of the manifest (frequency digits, S-meter, scope, waterfall, from the real layout and `sd.Slayout`) must hold its count of non-black pixels. Fork files must build with no warning beyond the firmware build's own (`KNOWN_FORK_WARNINGS`).

Relay scenes (`rlykeys`, `rlyauto`, `rlyfail`, `rlywait`, `rlystrobe`): a second elf, `build/panelsim/main-relays/sim_main.elf` (`mainbuild.build(relays=True)`, `mainbuild.py --relays`), rebuilds only the tuner glue, `sim_main.c` and `stubs.c` with `-DPMR171_TUNER_RELAYS` and reuses the main build's other objects. The scenes free the codec's bus (`sim_bus_free`), start both relay expanders, and can fail every bus write (`sim_i2c_fail`); `stubs.c` keeps the expanders' outputs and logs each group 0 code (`sim_rly_log`). Each check writes an impossible `area` line when its behaviour is missing, so the scene fails. The normal elf keeps the hold, and `tunoff` still checks it.

To add a main scene: give `sim_main.c` a scene name and what it changes, add it to `MAIN_SCENES` in `check.py`, and add `area` lines for what it must show. A crash under qemu is found with `qemu-arm-static -g PORT build/panelsim/main/sim_main.elf ...` and `gdb` (`target remote :PORT`): the build carries `-g`.

Since main-screen-2 (`docs/reports/main-screen.md`):

- The scene's frequency and mode go into the band memory and `UiDriver_SelectBandMemory` picks it; the main loop then runs 2000 ticks, and the loop itself does the audio interrupt's part (the tick, the scope and waterfall counters, a sample block every 25 ticks, in codec counts).
- Now real or set by hand: `Math_log10f_fast` (`misc/uhsdr_math.c` linked), `UiMenu_MapColors` (ui_menu.c's colour table), the filter path in `AudioDriver_SetProcessingChain`, and `ConfigStorage_ReadVariable`, which fails every read so each setting takes its default, as a blank store.
- Still stubbed: the menu, audio and DSP, codec, CAT, keys and encoders, RTC, USB, and the touch controller (off on the PMR-171 since fork `05df1a91`).
- `check.py` prints each area's lit and wanted pixels, an error count per scene with the first five, and compares the scenes' settings regions: `lsb` must differ from `main` in the frequency and mode only, `battery` in the voltage only. A window whose end is before its start is an error only when a pixel is sent into it.
