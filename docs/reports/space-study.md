# Space study: flash and RAM, and what uses them

Answer: on master dfd90147 the full image leaves 108,788 B free in sectors 1-7 (code), only 2,565 B in sectors 8-9 (tables), and 162,716 B of AXI SRAM above `.bss`, which the stack and heap share; the mode arena (256 KB) is full by design. The three largest users that can be named: the PMR-171 glue (`drivers/pmr171`, 214,882 B of flash), the C library (58,407 B) and UHSDR's audio driver (50,810 B). 328,643 B of flash and nearly all RAM symbols could not be tied to a source file by this method (see "Not known").

Built 20 Dec 2026 03:22-03:30 UTC with `tools/build-uhsdr.sh firmware-pmr171` and `firmware-pmr171-rx` on dfd90147: both rc=0, 36 warnings, layout check ok. The build makes no link map (the Makefile passes no `-Map`); the figures come from the ELFs: section headers (`readelf -SW`) and sized symbols with their DWARF file (`nm -S -l`). Per-module table for both images: `docs/reports/space-study.csv`.

## Flash, 2 MB in 16 sectors of 128 KB

| Sectors | Address | Holds | Used |
|---|---|---|---|
| 0 | 0x08000000 | stock bootloader, never written | not ours |
| 1-7 | 0x08020000, `rom` 896 KB | `.text` (code, constants, `.data` copy) | 808,716 B, 108,788 free (11.9 %); ends in sector 7 |
| 8-9 | 0x08100000, `rom2` 256 KB | `.bank2_ro` 257,231 B, `.bank2_text` 2,348 B | 259,579 B, 2,565 free (1.0 %) |
| 10-11 | 0x08140000 | settings and the 4 key slots (UHSDR page store) | store, not measured here |
| 12-13 | 0x08180000 | channels (`firmware/chanstore`, CHS1) | store, not measured here |
| 14-15 | 0x081C0000 | stock user store and older copy (calibration); never written | not ours |

Sources: `linker/arm-gcc-link_h7_pmr171.ld`, `tools/check-pmr171-layout.sh`, `docs/flash-design.md` §1. Sectors 8-9 are the tight spot, not 1-7.

## Flash by module, full image (bytes in sectors 1-9; CSV has all 84 rows)

| Module | Flash | Full minus rx |
|---|---|---|
| no DWARF file found (see below) | 328,643 | +22,348 |
| UHSDR PMR-171 glue `drivers/pmr171` | 214,882 | +33,328 |
| C library (newlib, libgcc) | 58,407 | +1,328 |
| UHSDR `drivers/audio` | 50,810 | +5,064 |
| UHSDR `drivers/ui` | 42,890 | +7,140 |
| UHSDR basesw CubeMX glue | 33,842 | -104 |
| UHSDR `drivers/freedv` | 31,138 | -26 |
| `firmware/settings` | 16,748 | 0 |
| STM32H7 HAL | 16,654 | 0 |
| `firmware/oproto` | 13,426 | 0 |
| UHSDR `drivers/ui/lcd` | 12,910 | 0 |
| `firmware/uikeys`, `wspr`, `decrx`, `js8` | 11,885, 11,416, 11,060, 10,120 | +44, 0, 0, +6,836 |
| `third_party/ft8_lib`, `firmware/ft8` | 8,405, 6,292 | +1,882, +4,568 |
| `firmware/packet`, `third_party/monocypher` | 5,606, 4,390 | +2,322, +390 |
| all other `firmware/*` modules (60) | under 7 KB each | in the CSV |

Not in a sized symbol: 13,203 B in sectors 1-7 and 54,622 B in 8-9 (strings and literals the no-LTO table files put in `.bank2_ro` carry no symbol; alignment).

## RAM

| Region | Size | Used | Free | Note |
|---|---|---|---|---|
| AXI SRAM `ram` 0x24000000 | 512 KB | 361,572 (`.data` 4,356, `.bss` 357,216) | 162,716 | stack grows down from `_estack`, heap up from `.bss`; `.heap` and `.co_stack` are 0 B, so peak stack use is not known |
| SRAM1 0-32k `sram1` (DMA) | 32 KB | 3,584 (`.dmamem`) | 29,184 | |
| SRAM1 32k to SRAM3 `fxarena` | 256 KB | 262,144 (`pmr171_fx_arena`) | 0 | one arena the modes share |
| DTCM 0x20000000 | 128 KB | not linked | | 3 fault and heartbeat words by address (`pmr171_fault.c`) |
| SRAM4 0x38000000 | 64 KB | not linked | | the stock bootloader's "rebooted" word, written by the update writer (`fwprog_main.c`) |
| Backup SRAM, ITCM | 4 KB, 64 KB | not linked | | ITCM holds the update writer only while it runs |

Largest RAM symbols (full image): `pmr171_fx_arena` 262,144; `sd` 52,436; `R.lto_priv.0` 32,788; `R` 32,780; `pmr171_band_buf` 25,600; `mmb` 10,368; `bp.lto_priv.0` 6,668; `NR` 5,648; `ports.lto_priv.0` 5,200; `fdv_audio_rb_mem` 5,184; `st.lto_priv.1` 5,136; `DF` and `F` 4,864 each; `pmr171_nor` 4,280. Which module each short name belongs to is not known from `nm -l` (see below). No keyer clip area on master.

## The two images side by side

| | Full | Receive-only | Difference |
|---|---|---|---|
| Sectors 1-7 | 808,716 | 733,168 | 75,548 |
| Sectors 8-9 | 259,579 | 238,019 | 21,560 |
| AXI SRAM | 361,572 | 353,104 | 8,468 |

Where the flash goes: PMR-171 glue 33.3 KB, unattributed 22.3 KB, `drivers/ui` 7.1 KB, JS8 6.8 KB, FT8 6.5 KB, `drivers/audio` 5.1 KB, packet 2.3 KB, olivia 1.9 KB, tuner 1.5 KB.

## For the storage choice: USB stick against the SPI NOR chip

- The full image already links part of UHSDR's USB host stack (core and the HID class for keyboard and mouse, `USBH_*`), but no MSC class and no FatFs (`f_open`, `f_mount`, `USBH_MSC*` absent).
- Compiled alone (BASECFLAGS_H7, -O2, `-fno-lto` so the objects hold code; not linked): host core 3,448 B text, MSC class 2,896, FatFs with its glue 12,647 (`ff.c` 11,887), `usb_host.c` and `usbh_conf.c` 800. Total 19,791 B text, 32 data, 3,272 bss (FatFs window 1,125 B, host handle 1,433 B). ffconf: read-write, mkfs on, no long names, code page 850.
- Against the room: 19.8 KB at most against 108.8 KB free in sectors 1-7; it would not fit in sectors 8-9 (2.6 KB free). Less after `--gc-sections` and with the host core already in; how much less is not known without a link.
- SPI NOR chip: size and maker not known until a device read (`nor-read`, `docs/reports/nor-flash.md`); the stock writes only bytes 0x359-0x35A of NOR sector 0.

## Not known
- 328,643 B of flash and most RAM symbols: `nm -l` found no DWARF file for data objects and for many LTO-private symbols. Attributing them needs the DWARF variable and subprogram addresses read per compile unit (for example with pyelftools); not done within this job's call budget.
- Peak stack depth (would need a stack paint and a device read), the stores' fill in sectors 10-13 (needs a device read).

Next: attribute the "no DWARF file" bytes by DWARF address per compile unit, and refresh the module table.
