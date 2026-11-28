# main-screen and main-screen-2: report

## Commits

- main-screen, here: `033ae96` (`tools/panelsim/mainbuild.py`, `main/host.c`, `main/sim_main.c`, `main/stubs.c`, `stub/main/uhsdr_mcu.h`, three main scenes), `af55adc`, `def6c14` (docs).
- main-screen-2, fork branch `main-screen`: `05df1a91` PMR171_BOARD: no touchscreen probe.
- main-screen-2, here: `b809b3a` (scenes through the band memory, 2000 ticks, real log10, error counts, empty windows), `0b2511a` (docs), `90352ee` (blank config store, codec-scale samples, colour map, area counts, scenes-differ check), then this report and the README.

## Finding 1: select-high bytes and the window overrun (fork fix, `05df1a91`)

- Traced with an instrumented `GPIO_SetBits` (return address at the first select rise) and gdb on the qemu run: the 14 bytes were the XPT2046 touch read `91 00 D1 00 90 00 00`, twice, from `UiLcdHy28_TouchscreenPresenceDetection` (`UiLcdHy28_TouchscreenInit`, from `UiDriver_Init`). `UiLcdHy28_TouchscreenStartSpiTransfer` ends the open panel write (select high), then the read goes out on SPI2; the decoder, still in a 0x2C write, took them as 7 pixels past the 12x12 window.
- Wrong on the real board too: the probe drives the OVI40's `TP_CS` (PA9; `docs/hardware-reference.md` guesses a VHF/UHF TX line) and talks to a touch controller that is not fitted. Behind `PMR171_BOARD`: no probe, `present = false`, state `TP_DATASETS_PROCESSED`, so `ReadCoordinates` and `DetectPress` never read. Holds on the real panel: no SPI2 traffic, no PA9 toggle. Upstream targets compile the old code.
- Left for the coordinator's start-up pins job: `Board_Touchscreen_Init` still makes PA9 an output and drives it high.

## Finding 2: zero-width windows (recorder)

- Three draws per scene open a window whose end is before its start (`188, 187, 181, 182`) and send no pixels; the panel ignores that. `check.py` now flags one only when a pixel is sent into it.

## Finding 3: the doubled large frequency (stub)

- The large digits read 28,400,000 for 14.200 MHz in blue: gdb on `UiDriver_UpdateFreqDisplay` showed `dial_freq` 28400000 in transverter colour. The `ConfigStorage_ReadVariable` stub returned 0 (found) without writing the value, so the config loader took uninitialised stack values, in range, for every setting: transverter x2, Dual scope at Magnify 4x, AGC and more. The stub now fails every read, so each setting takes its default.

## Finding 4: the empty scope (stubs and samples)

- `Math_log10f_fast` was stubbed to 0 (every bin flat): `misc/uhsdr_math.c` is linked. `UiMenu_MapColors` was stubbed to nothing, so the trace colour was black: it now uses a copy of ui_menu.c's colour table. The synthetic samples were at full scale 1.0; the audio driver hands the scope codec counts, so they are scaled by 16384. The stubbed `AudioDriver_SetProcessingChain` left `ts.filters_p` NULL (a segfault in `UiSpectrum_CalculateDBm`): it picks the filter path as the real one does, and the scene calls it once as `AudioDriver_Init` does.

## The PNGs (each looked at)

- `main.png`: 14.200.000 large and small, USB, 500 Hz filter, Bnd20m and 20m, 2W, 13.80 V, the scope trace and its scale, the carriers in the waterfall, S-meter and SWR meter.
- `lsb.png`: 7.074.000 large and small, LSB, Bnd40m and 40m, 13.80 V, scope and waterfall.
- `battery.png`: as `main.png` with 9.00 V in red (below the low-voltage mark).

## Checks

- `check.py` on `90352ee`, fork `05df1a91`: **5/5 scenes pass**, host build 0 warnings, main build 0 new fork warnings (the known `samples` one at `ui_driver.c:5894`), 0 in panelsim's own files. Areas lit/wanted, main: freq 585/200, smeter 2051/200, scope 3460/300, wfall 5137/300 (lsb and battery alike). `lsb` differs from `main` in freq and mode only, `battery` in volt only.
- Fork builds on `05df1a91` (fork unchanged since): `both`: firmware rc=0, 40 warnings; the bootloader's count was not in the captured summary (`tail -4` cut it), not rerun since the fork did not change this round. `firmware-pmr171`: layout and EEPROM checks ok. `firmware-pmr171-boot`: layout ok, pins ok (11 of 11 on the allow-list).
- `make -C firmware check test` on `90352ee`: passes (cat + channel_manager, txpolicy, calib 0 failed).

## Defaults chosen

- 2000 ticks, a sample block every 25, samples x16384; 14.200 MHz USB, 7.074 MHz LSB; 13.8 V and 9.0 V; area thresholds 200 and 300; settings regions: frequency 160x24, mode box, voltage 8 characters.

## Against the stock screen (`docs/stock-firmware.md` § 1)

- Shown by both: digital filter, waterfall, spectrum, mode, SWR/ALC meter, S-meter, main and secondary frequency, voltage, power level (ours in watts, stock H/L).
- Stock's VFO A/B marker: ours is the `VFO A` button label only. Stock's AUD meter: ours shows ALC and SWR scales. Ours adds the AFG/AGC/RIT and CMP/SLO/MIC boxes, the TCXO line (it says SENSOR!, the temperature sensor is stubbed) and the DSP box.

## Next

1. Extra scenes, not done (out of calls): the menu open (needs `ui_menu.c` real), a TX-refused message from `firmware/txpolicy/`.
2. The bootloader warning count from `tools/build-uhsdr.sh both`, if the coordinator needs it on record (fork unchanged since `05df1a91`).
