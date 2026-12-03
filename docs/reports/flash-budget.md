# flash-budget: what fills the flash, what's left, where room can come from

2 Dec 2026, from the ELFs built 02:21 (full) and 02:27 UTC (rx) at be09670; no build, no device. Script: `build/flash-budget/attr.py` (not committed): `nm -l -S` for functions, DWARF `DW_OP_addr` through LTO abstract origins plus a definition index of the sources for data. Merge check size line: ad8ad80.

**Answer to the owner.** We won't run out, but it's getting tight: today the full image leaves 51 KiB in bank 1, under our 64 KiB safety floor, so the layout check fails. Moving the fonts (`fonts-bank2`) fixes that. With T9 added, about 127 KiB is still free, and the unused sectors 12-13 plus some cheap trims could add another 300 KiB or more. A faster spectrum costs almost no flash, only main-loop time.

**3 Dec update (merge check 28, master 21bb38d).** The fonts, settings, menu tables and key panels now sit in sectors 8-9: the full image leaves 72.5 KiB in bank 1 (8.5 over the floor, check 5 passes) and 43.7 KiB in sectors 8-9, 116.2 KiB in all; the receive-only image 119.5 and 65.0 (check 29: check 28's receive-only figures were from an older ELF, its build having failed). The data modes will need room from §3 or sectors 12-13 (STATUS Waiting on me 29).
## 1. Where the bytes go (KiB; full 973.1, rx 924.1)
| Part | Full | rx | How sure |
|---|---|---|---|
| codec2/FreeDV (`codebook.c` 80.8, `golay23.c` 24.0, `codec2.c` 11.0) | 145.1 | 145.1 | high |
| JS8 (JSC dictionary in sectors 8-9: full 128.5, rx 107.4) | 140.4 | 115.3 | high |
| UHSDR UI `drivers/ui` (`ui_driver.c` 39.1, `ui_menu.c` 22.9, `ui_spectrum.c` 13.2) + hardware, misc, cat 10.2 | 128.9 | 127.9 | medium (LTO inlining) |
| Ours in the fork, `drivers/pmr171` (cat 14.8, oproto 14.0, ft8 12.7, uikeys 11.0 glue) | 114.8 | 99.8 | medium (LTO inlining) |
| CMSIS DSP (`arm_common_tables.c` 79.1) | 87.8 | 87.8 | high |
| UHSDR DSP `drivers/audio` | 67.5 | 65.6 | medium |
| Our `firmware/` modules (oproto 13.8, uikeys 5.6, decrx 5.2, packet 4.3, chanui 4.1, cat 3.8, rest under 3.6 each) | 64.3 | about 60 | medium (remainder) |
| HAL, CMSIS core, USB (`stm32h7xx_it.c` 19.6, mostly audio work inlined into the handler: guess) | 61.4 | 61.2 | medium |
| Our fonts `p171_font_*` | 52.7 | 52.7 | high |
| newlib, libm, libgcc | 50.8 | 49.7 | high |
| UHSDR fonts (`GL_ASCII*`, `ui_lcd_hy28_fonts.c`) | 12.5 | 12.5 | high |
| FT8 (ours + ft8_lib) | 12.1 | 10.1 | high |
| Not placed: padding, exidx, symbols with no size 26.5; unknown names 8.3 | 34.8 | 34.3 | - |
## 2. What's left (KiB)
| | bank 1 free | over the 64 KiB floor | sectors 8-9 free | total |
|---|---|---|---|---|
| full now | 51.4 | -12.6 (fails check 5) | 127.5 | 178.9 |
| full + `fonts-bank2` (52.7) | 104.1 | 40.1 | 74.8 | 178.9 |
| full + fonts + T9 (48 words, 4 code: estimate) | 100.1 | 36.1 | 26.9 | 127.0 |
| rx now / + fonts + T9 | 79.3 / 128.0 | 15.3 / 64.0 | 148.6 / 48.0 | 227.9 / 176.1 |
| full, 3 Dec (check 28) | 72.5 | 8.5 | 43.7 | 116.2 |
| rx, 3 Dec (check 29) | 119.5 | 55.5 | 65.0 | 184.5 |

Growth since 29 Nov: 566.8 to 973.1 KiB (+406), mostly JS8 (140), our fork glue (115) and our fonts (53).
## 3. Where room can come from, ranked by size over cost
1. **Sectors 12-13: 256 KiB, unused** (measured). The store uses two 128 KiB pages in sectors 10-11 (`PAGE_SIZE` 0x20000 at 0x08140000), with at most 561 of 4 094 slots a page in use (`EEPROM_FIRST_UNUSED` 562). The guard window and the probe cover 10-13. Cost: a change to the linker script, check 1 and the guard (all left alone here), plus the same bank 2 rule as 8-9 (bank 2 reads never run alongside a store erase). Owner's call.
2. **CMSIS tables for FFT sizes we don't call: up to 62.6 KiB** (measured: the twiddle and bit-reversal tables for 1024 to 4096 points). By name we only call the 128, 256 and 512 point FFTs, but something still keeps the larger tables (guess: a generic `arm_rfft_fast_init_f32`). Cost: low once a link map shows what refers to them.
3. **JSC dictionary repack: about 25-35 KiB** (guess). `js8_jsc_off` is 43.2 KiB of 4-byte offsets that could be 2 or 3 bytes, or word lengths; `js8_jsc_sorted` takes 21.6. Cost: `tools/js8/gen_tables.py` and its tests.
4. **golay23 tables: 23.4 KiB** (measured `encoding_table` 16, `decoding_table` 8). codec2 can compute them at run time instead (guess: upstream's no-table option). Cost: CPU in FreeDV 1600 only. Done (flash-trim-2): `NO_TABLES` on the PMR-171, 26.6 KB freed, worst decode about 0.4% of a frame.
5. **newamp1 codebooks (`codes0`/`codes1`, 80 KiB float): 40 KiB as int16** (guess). Cost: a fork change and a listen test on 700D.
6. **`-Os` on UI-only files: 15-35 KiB** (guess, 10-20% of about 180 KiB of UI code). Under `-flto` it needs per-function `optimize("Os")` or a link-time check. Cost: low risk, but slower drawing.
7. **UHSDR code the PMR-171 never runs: 10-25 KiB** (guess; candidates: `ui_vkeybrd.c` 6.2 (mcHF touchscreen), `osc_si570.c` 2.9, parts of `ui_lcd_hy28.c` 7.6, `uhsdr_hmc1023.c` 0.3, other boards' branches). Cost: `#if` work in the fork, file by file. Partly done (flash-trim-2): `ui_vkeybrd.c` out, 7.2 KB; Si570, HMC1023 and hy28 parts stay (run-time probes, menu rows).
8. **Compressed fonts and word lists: 20-40 KiB** (guess: our fonts 52.7 with RLE, T9 48 with front coding). Cost: CPU per glyph and per lookup; the fonts end up in bank 2 anyway.
9. JS8's own share (140.4) only goes if JS8 is dropped: not on the table.
## 4. The spectrum speed
The audio interrupt fills `sd.FFT_RingBuffer` on every block whatever the speed, so a faster scope adds nothing there. The main loop runs a state machine (copy, window, 512-point `arm_cfft_f32`, magnitude, IIR average, draw) every `ts.scope_scheduler = scope_speed * 50` timer ticks (`ui_spectrum.c:2072`; speed 0 is off). Flash: a few bytes for the new constant. RAM: none at 512 points (a 1024-point FFT would add about 12 KiB to `sd` and keep larger CMSIS tables). CPU (guess): the FFT is tens of microseconds on the M7; the LCD drawing is most of each frame. Ring data: 512 IQ samples is about 10.7 ms at 48 ksps (guess on the rate), so frames faster than that only repeat data. To measure on the radio: DWT cycles for each `sd.state` step and for a whole main-loop pass, at speeds 1 to 3 and at a reduced multiplier; audio interrupt headroom (overruns, interrupt time); key and encoder latency while the scope runs.
## Next
- A link map with `--cref` (`-Wl,-Map`) in a later build: settles item 2 and the LTO-inlined shares.
- `fonts-bank2` first (it clears check 5), then items 2 and 4 as small jobs; item 1 needs the owner.
