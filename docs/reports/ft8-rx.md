# ft8-rx: FT8 and FT4 receive on the radio

Brief `docs/briefs/ft8-rx.md`. Main repo commits 9a9a18a (host code), 6486b6d (layout check), docs in this file's commits; fork `ft8-rx`: 0cbf4e59 26dd04b0 73f16e9e .
Config id: 523 (`EEPROM_PMR171_FT8`), one of the four; `EEPROM_FIRST_UNUSED` is now 524.

## Items
1. Arena: fork linker region `fxarena` 0x30008000-0x30047FFF (256 KiB: SRAM1 from 32 KiB, SRAM2, SRAM3), only `pmr171_fx_arena` in it (ELF checked). The brief said SRAM1+SRAM2 at 0x30000000; the code has `.dmamem` (I2S DMA buffers, LCD pixel buffer, UART rx DMA, 0xE00 B) at 0x30000000, so I followed the code and enable AHB2ENR bits 29, 30 and 31 before `arena_init`, on the first main-loop tick after boot. DMA1, DMA2 and MDMA reach SRAM1-3; no DMA buffer sits in the arena. `tools/check-pmr171-layout.sh` now fails on any other symbol or section in the range (6486b6d). The engine opens on the arena when the menu turns FT8 or FT4 on and closes it when off.
2. Audio feed: `firmware/ft8/fx_ring.c`, 8192 samples, a whole block dropped and counted when it doesn't fit, never blocking. Tap in `audio_driver.c` before the demod postprocessing, USB only, copy only. The main loop drains up to 2048 samples per pass into a level stage (to 0.05 RMS) and `fx_feed`, with times; while TX is on the samples are dropped. Test: `test_fxring` (wrap, time, overrun, exact fit, level).
3. Slices: `fx_decode_step(e, max)`; the radio runs 4 candidates a pass. Test: `test_ft8` `test_sliced` (same audio over three slots: the whole and the sliced lists match, 6 decodes, 11 slices). What bounds a slice: the first slice is the candidate search, not split (14.8 ms on the host; my guess for the M7 at 480 MHz is 150-300 ms); each later one is 4 candidates' LDPC (under 3 ms host, guess 30-50 ms M7). While a decode waits, the next slot's first blocks are lost; a slot is skipped if its start is over 1.5 s late.
4. Clock: UTC seconds from the RTC when `ts.rtc_present` (UHSDR's `Rtc_isEnabled`, LSE running), offset found from the seconds edge; a link's FT8_CLOCK wins over it. The hour doesn't matter (15 s and 7.5 s slots divide it). Without either, slots count from the boot tick with offset 0, so decodes come only by chance; FT8_STATE says which clock is in use.
5. Menu: "FT8" in the PMR-171 settings menu: OFF, FT8, FT4; OFF by default; id 523.
6. Protocol: 0x90 FT8_LIST (push), 0x91 FT8_CTL, 0x92 FT8_STATE, 0x93 FT8_CLOCK, cap bit 13 (`OP_CAPS` 0x2E4F); `docs/protocol.md` rows. Test: `test_oproto` `t_ft8` (round trips, bad mode, bad lines, clock range, control needed). `pmr171/` test vectors not updated: the Python codec doesn't know the types yet.
7. Web app: not done (calls ran out). See Next.

## Size, warnings, builds
- firmware-pmr171: text 666316, data 3348, bss 427496 (262144 of it the arena) against the older master image's 648076, 3340, 131008: about +18 KiB flash, +34 KiB AXI RAM (32 KiB is the ring).
- Warnings 51 (was 37): all 14 new ones are in ft8_lib (`message.c` -Wformat and two unused variables, `decode.c` an unused const). None in our code.
- firmware-pmr171, -rx and -negtest: rc=0, layout, EEPROM and pin checks ok; the rx image has 0 `fx_tx_` symbols.
- The fork links FreeDV's KISS FFT, not ft8_lib's copy (two copies clash). ft8_lib's `encode.c` is linked: the SNR estimate maps tones; it sends nothing.
- The fork build writes .o and .d files into the ft8_lib submodule tree; I deleted them. Fix later (object dir or `ignore = untracked`).

## A device run would confirm
1. Decodes on 14.074 MHz USB on the owner's antenna, with FT8_LIST on the link.
2. The longest main-loop pass while decoding (the search slice), with a DWT cycle count.
3. The clock: the RTC's seconds against UTC, and FT8_CLOCK from a link; ring overruns stay 0.

## Checks
On main 6b3c33f, fork 0cbf4e59: `make -C firmware check test` exit 0 (exit code; 42 suites ok, fxring, ft8 sliced and oproto t_ft8 included), `make hamlib` ok, pytest 32 passed, panelsim 5/5 scenes, web 31/31 (no FT8 tests: item 7 undone). Builds above on fork 0cbf4e59.

## Next
- Web app (item 7): `web/oproto.js` types 0x90-0x93 and `Cap.FT8` 8192 (FT8_LIST codec like CHAN; CTL and CLOCK in CONTROL_TYPES, LIST and STATE in RADIO_TYPES); `demo.js` replies FT8_STATE and pushes made-up decodes each 15 s while on; a view in `index.html`/`app.js`; `web/test/ft8.test.js`.
- `pmr171/` codec and test vectors for 0x90-0x93; split the candidate search if the device run shows it too long.
