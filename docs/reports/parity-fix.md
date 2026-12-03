# parity-fix: clocks, the 1 s freeze, a DMA-free loop clock, start and stop waits

Job parity-fix, 3 Dec 2026. Main `parity-fix` from f65c0bc9, fork `parity-fix` from 4f130707. No device. Line refs: fork `mchf-eclipse/`.

## Items

1. **Clocks, fixed** (fork 51eccf60, main 819fdeed). `basesw/ovi40-h7/Src/main.c`: PLL2 and PLL3 on the medium VCO (inputs 1.6 and 1.0 MHz, range 0; VCOs 307.2 and 192 MHz, both inside 150-420); flash latency 3; PLL3 P 2 -> 3, so SPI1-3 run at 64 MHz; Q4 (USB 48 MHz) and R2 (ADC 96 MHz) unchanged. Before any PLL is set, SYSCLK goes to HSI and PLL1-3 are turned off, each wait capped (HAL also turns PLL2/3 off before its own set-up). `spibus.h` already assumed 64 MHz: its note now says so. Boot test unchanged (already medium, latency 3, SPI on HSI).
2. **1 s freeze, fixed** (fork 941986d1, main 74a64afd). `UiDriver_ShowTxProtect` no longer waits: the note's 1 s is a `uitime_note_t` timer cleared from the SysTick 10 ms block; the spectrum skips its redraw while the note is up. Trips and PTT release now act on the next 10 ms pass.
3. **DMA-free clock, fixed** (same commits). `UiDriver_TaskHandler_MainTasks` takes `now` from `HAL_GetTick()/10` on the PMR-171: keys, the four encoders, `Codec_RestartI2S_Retry` and the state machine. `ts.sysclock` stays the audio clock (the TX protection's watchdog reads it). Stall check: `ts.sysclock` still for 100 ms (15 half-transfers a step) calls `Codec_RestartI2S`, again every 500 ms while still; armed only once audio has run, not while powering down. Word: **`pmr171_audio_stall_restarts`** (uint32_t, ui_driver.c).
4. **Start and stop waits, fixed** (fork 66471b5e). The stock's times are not measured (parity-ui row 5); the review's proposals were used.

| Wait | Before | After |
|---|---|---|
| Normal start-up | 3 s | 0.4 s |
| Firmware changed (amber) | 3 s (the 10 s was overwritten by the 3 s branch: a bug) | until a panel key, or 3 s |
| Problem lines (red) | 15 s | until a panel key, or 6 s |
| Power-off after the save and channel erase | 3 s | 0.3 s |

A key counts only after all keys were seen up; its release is then awaited (at most 1 s) so it doesn't act on the main screen.

## SPI rates (SPI2 kernel clock 96 -> 64 MHz)

| User | Divider | Before | After |
|---|---|---|---|
| Panel writes (`panel-speed`'s prescaler, unchanged) | /2 (/8 with MENU at power-on) | 48 (12) MHz | 32 (8) MHz |
| Panel reads | /8 | 12 MHz | 8 MHz |
| BK4819 (hspi2) | /8 | 12 MHz | 8 MHz, the stock's |
| SPI NOR flash (PG3), PD6 device | /8 if used; no driver of ours sends to them | 12 MHz | 8 MHz |
| SPI3 (set up, no transfers) | /32 | 3 MHz | 2 MHz |

## Tests

Host: `test_uitime` ok (note hold, wrap, stall timing and re-arm), `test_spidma` ok, `make -s -C firmware check` rc 0 "cores compile clean" (on 74a64afd's code). Fork builds on fork 66471b5e with main e6e4fc81: `firmware-pmr171` rc 0, warnings 37, errors 0. `firmware-pmr171-rx`, `-boot` and the layout check: results in the job's build log at hand-back, not confirmed in this file (see Next). The first build failed on `<stdbool.h>` in `uitime.h` (UHSDR's own bool): fixed in dad246d1 and e6e4fc81.

## SWD reads to confirm on the radio (read only)

RCC_CR 0x58024400: PLL1RDY, PLL2RDY, PLL3RDY (bits 25, 27, 29) set. RCC_PLLCFGR 0x5802442C: PLL2VCOSEL (bit 5) and PLL3VCOSEL (bit 9) 1 (medium), PLL2RGE (7:6) and PLL3RGE (11:10) 0. RCC_PLL3DIVR 0x58024440: P field (15:9) 2 (P3), Q (22:16) 3, R (30:24) 1. RCC_D2CCIP1R 0x58024450: SPI123SEL (14:12) 2 (pll3_p). FLASH_ACR 0x52002000: LATENCY (3:0) 3, WRHIGHFREQ (5:4) read too. Word `pmr171_audio_stall_restarts`: 0 in normal use.

## Next

- Confirm `firmware-pmr171-rx` and `firmware-pmr171-boot` builds and `tools/check-pmr171-layout.sh` on both app ELFs (warnings 37, bank 1 free): out of calls.

- Check FLASH_ACR's WRHIGHFREQ: RM0433 wants 2 at 200 MHz AXI and VOS1; whether this HAL's `__HAL_FLASH_SET_LATENCY` sets it was not checked.
- parity-ui 5-9 and parity-radio 4-6 not done (none was a one-line change without risk).
- Device: start-up with a red line, skip it by key; power-off timing; SPI reads above; BK4819 writes at 8 MHz.
