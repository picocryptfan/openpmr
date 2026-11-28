# main-screen and main-screen-2: report

## Commits

- main-screen, here: `033ae96` (`tools/panelsim/mainbuild.py`, `main/host.c`, `main/sim_main.c`, `main/stubs.c`, `stub/main/uhsdr_mcu.h`, three main scenes in `check.py`), `af55adc` and `def6c14` (docs).
- main-screen-2, fork `main-screen`: `05df1a91` PMR171_BOARD: no touchscreen probe.
- main-screen-2, here: `b809b3a` panelsim: scenes set through the band memory, 2000 ticks of the main loop, real `Math_log10f_fast`, error counts, empty windows allowed.

## Finding 1: the select-high bytes and the window overrun (fork fix)

- Traced with an instrumented `GPIO_SetBits` (return address at the first select rise) and gdb on the qemu run: the 14 bytes were the XPT2046 touch read `91 00 D1 00 90 00 00`, twice, from `UiLcdHy28_TouchscreenPresenceDetection` (`UiLcdHy28_TouchscreenInit`, called from `UiDriver_Init`). `UiLcdHy28_TouchscreenStartSpiTransfer` ends the open panel write (select high), then the read goes out on SPI2. The recorder took them as panel bytes, and the decoder, still in a 0x2C write, as 7 pixels past the 12x12 window.
- On the real board the probe is wrong as well: it drives the OVI40's `TP_CS` (PA9; `docs/hardware-reference.md` guesses PA9 is a VHF/UHF TX line) and talks to a touch controller that is not fitted. Fix in `UiLcdHy28_TouchscreenInit`, behind `PMR171_BOARD`: no probe, `present = false`, state `TP_DATASETS_PROCESSED`, so `ReadCoordinates` and `DetectPress` never read. Holds on the real panel: no SPI2 traffic and no PA9 toggle; upstream targets compile the old code.
- Not fixed (brief: leave hardware start-up alone): `Board_Touchscreen_Init` (`hardware/uhsdr_board.c`) still makes PA9 an output and drives it high in `Board_InitFull`, and PG4 (`TP_IRQ`) an input, on the PMR-171 too. Needs a fork job.

## Finding 2: zero-width windows (recorder)

- Three draws per scene open a window whose end is before its start (`188, 187, 181, 182`) and send no pixels. The panel ignores that; `check.py` now flags a reversed window only when a pixel is sent into it.

## The scenes

- The scene's frequency and mode go into the band memory; `UiDriver_SelectBandMemory` picks it, then `UiDriver_FrequencyUpdateLOandDisplay(true)` and `AudioDriver_SetProcessingChain` (as `AudioDriver_Init`). The stub now picks the filter path as the audio driver does (it left `ts.filters_p` NULL: a segfault in `UiSpectrum_CalculateDBm` once the spectrum ran).
- The main loop runs 2000 ticks; the audio interrupt's part is done in the loop: the tick, the scope and waterfall rate counters counted down, a new sample block every 25 ticks.
- `Math_log10f_fast` was stubbed to 0, so every bin was flat: `misc/uhsdr_math.c` is linked instead.
- `main.png`, looked at: band labels agree (20m, Bnd20m), USB, 13.79 V, the waterfall shows the carriers as vertical lines, -151 dBm/Hz. Commands per scene now differ (main and battery 12913, lsb 13105). `lsb.png` and `battery.png` not looked at (out of calls).

## Checks (code at `b809b3a`, fork `05df1a91`)

- `check.py`: 0 bus errors in every scene, 0 new fork warnings; **2/5 pass**: `main`, `lsb`, `battery` fail one check each, `area scope (60,146 256x21)`: 59, 68, 59 lit pixels, want 300.
- Builds (fork `05df1a91`): `both`: firmware rc=0, 40 warnings (unchanged); bootloader summary line not captured. `firmware-pmr171`: layout and eeprom checks ok. `firmware-pmr171-boot`: layout ok, pins ok (11 of 11 on the allow-list).
- `make -C firmware check test`: passes (cat + channel_manager, txpolicy, calib 0 failed).

## Defaults chosen

- 2000 ticks, a sample block every 25; frequencies 14.200 MHz USB, 7.074 MHz LSB; 13.8 V and 9.0 V; area thresholds as main-screen.

## Stock screen comparison

Not done (out of calls): `docs/stock-firmware.md`'s screen notes against the PNGs.

## Next

1. The large frequency reads 28,400,000 for 14.200 MHz (twice the dial; the small one is right). Check what `UiDriver_UpdateLcdFreq` gets for the large digits and whether `osc_dummy` or `RadioManagement_Dial2TuneFrequency` doubles it.
2. The scope: in the default Dual mode at Magnify 4x the scope band is 21 lines high and shows few bars. Find why the trace is short (`sd.display_offset`, the scope's dB range) or test scope-only mode; then the threshold.
3. Look at `lsb.png` and `battery.png` (LSB, 7.074, 9.0 V).
4. `check.py`: a check that the scenes differ where their settings differ (frequency digits, mode box, voltage).
5. The README's Main scenes section: the touch finding and the stub changes (not updated, out of calls); the stock comparison; extra scenes (menu, TX refused).
6. A fork job for `Board_Touchscreen_Init` on the PMR-171 (above).
