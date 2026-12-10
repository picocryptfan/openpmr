# Purging the old UHSDR code from the PMR-171 build

Written 7 Dec 2026 by the legacy-audit job. Read only: no code changed.

## How the map was made

- Linked code: `arm-none-eabi-nm -S -l` on the last `firmware-pmr171` ELF of the dsp-fix worktree (fork aa94a1d9 per its report, a parent of fork 04e75e15), summed by source file. Bank 1 is 0x08000000-0x080FFFFF. The build uses LTO, so a static function is often inlined into its caller and counted there: sizes are close, not exact, and a function missing from `nm` may still run inside another.
- Callers: grep and read ranges in fork 04e75e15. The build is `-DUI_BRD_OVI40 -DRF_BRD_MCHF -DRF_BRD_OVI40 -DPMR171_CAT -DPMR171_BOARD`, so it switches on both UHSDR boards' features and turns them off one `#ifdef` at a time.
- Bank 1 text by origin: UHSDR about 235 KB, our glue (`drivers/pmr171/`) 195 KB, `firmware/` 132 KB, HAL 31 KB, libc 57 KB.

Why the fixes keep coming one at a time: `UiDriver_TaskHandler_MainTasks` (`ui_driver.c:7913`) still runs UHSDR's whole cycle on the PMR-171 (encoders 1-3, the old key state machine, `HandleKeyboard`, `HandleTXMeters`, `HandleSMeter`, voltage, text line, LO temperature, `UiSpectrum_Redraw`), and each old draw is stopped by its own `#ifdef PMR171_BOARD`. Counts: `ui_driver.c` 103, `ui_spectrum.c` 41, `ui_menu.c` 26, `ui_lcd_hy28.c` 26, `radio_management.c` 21, `ui_configuration.c` 21, `uhsdr_board.c` 17, `audio_driver.c` 17, `ui_menu_structure.c` 17. Reads of the old layout (`ts.Layout->`): `ui_driver.c` 139, `ui_spectrum.c` 19, `freedv_uhsdr.c` 9, `cw_decoder.c` 3. Any unguarded path among them draws over our screens.

## 1. The map

Classes: keep (works, tested, ours to build on), replace (ours instead), remove (unreachable or unused). Bytes are bank 1, from `nm`.

| # | Part | Files, main functions | Reached on the PMR-171 from | Class |
|---|---|---|---|---|
| D1 | Old layout table | `ui_lcd_layouts.c` `LcdLayouts` (576 B), every `ts.Layout->` read | every old draw | replace: `mv_layout` (`mainview.c`) and our screens; on the guard list once nothing reads it |
| D2 | Old main-screen draws | `ui_driver.c`: `CreateDesktop`, `CreateFunctionButtons`, `DrawFButtonLabel`, `DisplayFButton_F1MenuExit`, `LeftBoxDisplay`, `EncoderDisplay`, `DisplayEncoderOne/Two/ThreeMode`, `Display{DemodMode,FreqStepSize,MemoryLabel,Band,Filter,Rit,Tone,RfGain,CmpLevel,NoiseBlanker,DSPMode,SplitFreqLabels}`, `TextMsgDisplay`, `DisplayVoltage`, `DisplayTemperature` (about 9 KB with the meters) | main tasks, `UpdateDisplayAfterParamChange`, band and mode changes | replace: main view, `uimodes`, `uiapps` |
| D3 | Display bus | `ui_lcd_hy28.c`: ST7789 window, bus writes, `Pmr171Dma_*` | every draw | keep: ours, drawn through every day |
| D4 | UHSDR text printing | `UiLcdHy28_PrintText*`, `ui_lcd_hy28_fonts.c` | old draws, start-up lines | replace: `pmr171_font.c` |
| D5 | Other UHSDR displays | ILI932x, ILI9486, RA8875, 480x320 (`uhsdr_board_config.h:141-147`) | nothing: 0 symbols linked | remove the defines under `PMR171_BOARD` |
| D6 | Spectrum FFT and bins | `ui_spectrum.c`: `UiSpectrum_Init`, `RedrawSpectrum`, `Pmr171Bins/Repaint/Zoom` | `UiSpectrum_Redraw` each pass | keep: feeds `rxpanel`, in daily use |
| D7 | Spectrum's own drawing | `DrawFrequencyBar`, `DrawLine`, `ScopeStandard_UpdateVerticalDataLine`, `DisplayFilterBW`, `CheckNewGraticulePos`, `InitCwSnapDisplay` (old spectrum code 12 KB in all) | the same | replace: `rxpanel` |
| M1 | Old meters | `DrawSMeter`, `DrawSMeterLabels`, `DeleteSMeterLabels`, `DeleteMeters`, `DrawPowerMeterLabels`, `CreateMeters`, `UpdateMeter`, `UpdateTopMeterA`, `UpdateBtmMeter`, `DisplayDbm`, `DebugInfo_DisplayEnable` | main tasks every 40 ms, `TxRxUiSwitch` | remove: stubs since smeter-fix (fork ada596e5) |
| M2 | Meter readings | `RadioManagement_HandleIqGainAndSMeter`, `UpdatePowerAndVSWR` | main tasks | keep: feed `Pmr171MainView_MeterMode` and the SWR trip |
| N1 | UHSDR menu | `ui_menu.c`, `ui_menu_internal.c`, `ui_menu_structure.c`, the tree in `pmr171_menu_glue.c` (28.9 KB) | hold MENU then 0, menuwalk; calls from `ui_driver.c` 16, `ui_spectrum.c` 7, `pmr171_menu_glue.c` 7, `pmr171_uikeys_glue.c` 2, `pmr171_cat_glue.c` 1 | replace: the settings table (`docs/settings-app.md` §4, job 4) |
| K1 | UHSDR key path | `KeyboardProcessOldClicks`' button state machine, `HandleKeyboard` with `key_sets[0..2]`, `ProcessKeyActions` (keys about 6 KB) | main tasks every 10 ms, after `Pmr171UiKeys_Poll` and `Pmr171Oproto_Key` | replace: the `uikeys` map is the only one. Two maps on one key is how MENU ended up on the knob alone |
| K2 | Dial | `ui_rotary.c` over `Pmr171Keys_EncoderCount`, `CheckFrequencyEncoder` | main tasks | keep: tuning works |
| K3 | Encoders 1-3 | `CheckEncoderOne/Two/Three`, `ChangeEncoder*Mode`, `IsApplicableEncoder*Mode` | main tasks | replace: the knob's rows in `uikeys` (which encoder the knob feeds is not traced) |
| K4 | Touch | `HandleTouchScreen*`, `CheckTouchRegion`, `TouchscreenCalibrationRun`, `UiAction_ChangeFrequencyByTouch`, `CheckSpectrumTouchActions`, `ui_vkeybrd.c` (2.3 KB) | no touchscreen on this radio | remove |
| K5 | mcHF start-up keys | `KeyTestScreen`, `WaitForBandMAndBandPorPWR` | start-up, after a failed settings load | remove |
| K6 | USB keyboard | `HandleUSB_Keyboard`, `usbh_hid*`, `usb_host.c` | the USB-A host (OTG_HS) | keep: the keyboard jobs use it |
| S1 | UHSDR start-up checks | `StartUpScreenFinish`: oscillator present, MCP9801, SWR bridge resistor mod, PA bias (`ts.pa_bias == 0`), `FirmwareVersionCheck`, `FirmwareVersionUpdateConfig` | boot | replace: our start-up rows (`Pmr171_StartupSet`) from a table of checks keyed by model id |
| E1 | Settings store shell | `ui_configuration.c` (`UiReadSettingEEPROM_*`, `ReadConfigEntries`, `SaveEepromValues`), `config_storage.c`, `uhsdr_flash.c` around our `pmr171_*` store | start-up load, `UiDriver_AutoSave` | keep for now: settings survive restarts through it and the store tests cover it |
| E2 | Serial EEPROM type | `serial_eeprom.c:371-463` type probe table (types 7-19) | start-up, the calibration read | replace: the type fixed per model id; keep `ReadBulk`; nothing writes |
| C1 | CAT entry | `CatDriver_HandleProtocol`; the FT-817 is `pmr171_ft817.c` and `firmware/cat` under `PMR171_CAT` | main tasks | keep: host CAT tests and `catsim` |
| B1 | Band table | `radio_management.c` `bandInfo`, `GetBand`, `ChangeBand`, `SelectBandMemory`, `ValidateFrequencyForTX` | band keys, tuning, CAT | keep: band memories work. Not traced: whether `ValidateFrequencyForTX` defers to `Pmr171TxPolicy`; job 3 checks |
| T1 | TX switching | `SwitchTxRx`, `HandlePttOnOff`, `SetPowerLevel`, `Tune`, `tx_processor.c`, `cw_gen.c` | PTT, tune, CW, data sends | keep: tx-enable runs on it, every protection hooks it |
| T2 | PA bias | `RadioManagement_SetPaBias`, `ts.pa_bias` | start-up check, TX | replace: our power glue's bias |
| T3 | Receive-only leftovers | `PMR171_RX_ONLY` branches and "receive only" texts (ours, from the RX-only builds) | RX-only images | remove, once only TX images ship |
| A1 | DSP core | `audio_driver.c`, `audio_agc.c`, `audio_nr.c`, `audio_filter.c`, `freq_shift.c`, `uhsdr_hw_i2s.c`, the audio interrupt (inlined into `stm32h7xx_it.c`) | every audio block | keep: receive works daily, dsp-fix tested NB and NR |
| A2 | Decoders | `rtty.c`, `psk.c`, `cw_decoder.c`, `uhsdr_digi_buffer.c` (6 KB) | digital modes | keep the decoding |
| A3 | Decoder draws | `cw_decoder.c` 3 layout reads | the same | replace: screen lines |
| A4 | FreeDV codec | `drivers/freedv/*` (about 40 KB, plus two 40 KB tables `codes0`, `codes1` I could not place: a guess, FreeDV's LDPC) | FreeDV mode | keep |
| A5 | FreeDV draws | `FreeDv_DisplayUpdate`, `freedv_uhsdr.c` 9 layout reads | main tasks, behind `Pmr171UiModes_LegacyFree` | replace: the FreeDV screen |
| H1 | Si570 | `osc_si570.c` (2.9 KB) | `Osc_Init` when no Si5351 answers | remove: the hardware reference lists only a Si5351-class part |
| H2 | HMC1023 | `uhsdr_hmc1023.c`, `USE_HMC1023` | UHSDR's debug menu | remove |
| H3 | LO temperature | `HandleLoTemperature`, MCP9801, SoftTcxo | main tasks every 640 ms | replace: `PMR171_BOARD` branches in the temperature display and start-up check show ours runs here; trace it, move it next to txprotect's PA temperature |
| H4 | Board and boot | `uhsdr_board.c`, `main.c`, `rtc.c`, `fmc.c`, `adc.c`, `usbd_*`, `stm32h7xx_it.c` | boot, power-off, USB device | keep: boots, powers off and links over USB daily |
| H5 | Si5351 | `osc_si5351a.c` (13 `PMR171` gates) | `Osc_Init` | keep |

Counts: keep 14, replace 13, remove 7.

## 2. The guard

A link check: `tools/check-legacy-symbols.sh` reads `tools/legacy-symbols.txt` and fails the `firmware-pmr171` build when `arm-none-eabi-nm` finds any listed symbol in the ELF. `build-uhsdr.sh` runs it beside the layout, EEPROM and pins checks, with a negative test like `layout-negtest`: an image built with `-DPMR171_LEGACY_NEGTEST` that references one listed symbol must fail it.

Why this one: it checks the image that ships, so it catches old code coming back by any route (a merge that drops an `#ifdef`, a new call from glue, a file put back in `SRC`). Each job adds the symbols it removes, one line each. Compiling files out under `PMR171_BOARD` is what each job does at its end, but it can't stop a new call into a UHSDR function that stays, and the generic image must still build for the merge check's `both`. A panelsim check sees only the scenes it runs, and only drawing.

LTO inlines static functions, so the list names data and non-static functions that can't be inlined away: `LcdLayouts`, `key_sets`, the menu descriptor tables, `Si570_Init`. Once D1 is done, `LcdLayouts` on the list means no old layout draw can link.

## 3. The jobs

One build each, host tests first, the order set by what breaks things for users. Bytes are guesses from the `nm` sums above.

1. `legacy-guard`: the link check and its negative test; delete the meter stubs (M1), touch and the on-screen keyboard (K4), Si570 (H1), HMC1023 (H2), the display defines (D5), and list them. Files: `tools/check-legacy-symbols.sh`, `tools/legacy-symbols.txt`, `build-uhsdr.sh`, `ui_driver.c`, `ui_menu.c` (HMC1023 cases), `osc_interface.c`, the board config. Tests: the build with both checks, panelsim all scenes, `make -C firmware check test`. Risk low: stubs and dead code. About 7 KB. On the radio: the main view, Settings and Apps with a strong signal on receive, no old scale anywhere; the TX meter only, at the next key-up already planned.
2. `legacy-keys`: one key map (K1, K3, K5). Every key code goes through `uikeys`; `key_sets`, the old click state machine and unused `UiAction_*` go (`UiDriver_Pmr171Action` keeps the ones our rows call). Tests: `test_uikeys` gains a check that every key and hold of `map_main` lands in our map and none falls through; panelsim key scenes. Risk medium: key feel. About 3-5 KB. On the radio: the button-test sheet (`docs/reports/button-test.md`), every key and hold, with no TX.
3. `legacy-startup`: S1, T2, E2, and the B1 trace. Start-up checks and the EEPROM type from a table keyed by model id and board variant (PMR-171 now, TBR-119 and Q900 rows ready); PA bias from our power glue. Tests: a host test of the table per model, `check-pmr171-eeprom.sh`, the EEPROM negative test. Risk medium: the calibration read (read only, never a write). About 1-2 KB. On the radio: start-up rows with no red PA line, calibration read ok.
4. `legacy-draws`: D2, D7, A3, A5, then D1 with `LcdLayouts` on the list. Split into main screen and spectrum plus decoders if it runs long. Tests: panelsim every scene, the decoder host tests. Risk medium. About 10-14 KB. On the radio: each mode's screen and the waterfall on receive.
5. `menu-out` (N1), as `docs/settings-app.md` §6 job 4 already plans it, once every row has moved. About 25-29 KB.
6. `legacy-temp` (H3): trace the temperature path first, then move it. Risk high: the PA temperature protection must hold, so an xhigh review. Under 1 KB.
7. `legacy-fonts` (D4), once jobs 4 and 5 leave few callers. Under 2 KB.
8. The settings store shell (E1) stays until the settings table owns every store id; it is not planned here.

## 4. The map again, and jobs 9 onward

Written 10 Dec 2026 by purge-map-2 (report `docs/reports/purge-map-2.md`), from `store-16-9de6ba87.elf` (fork 0829f4cd): `nm -S -l`, its compile units, and the sources with the build's `#if` lines resolved. Jobs 1-7 are done. In bank 1, UHSDR's tree holds 186,170 B of code (with ST's USB library and our store in `uhsdr_flash.c`) and 106,352 B of named tables; all of it is reached on the PMR-171 except the items below. Measured bank 1 savings left: 320 B. Bank 1 has 80,924 B free.

| # | Part | Evidence | Class |
|---|---|---|---|
| R1 | 20 store rows that load and nothing reads: `ts.agc_custom_decay`, `meter_colour_up`, `meter_colour_down`, `spectrum_freqscale_colour`, `pa_cw_bias`, `filter_cw_wide_disable`, `filter_ssb_narrow_disable`, `freq_step_config`, `max_rf_gain`, `nb_agc_time_const`, `spectrum_scope_nosig_adjust`, `fft_window_type`, `filter_disp_colour`, `s_meter`, six touchscreen calibration rows | `ui_configuration.c:178-356`; no reader in a compiled file, comments and `#if` branches out (`freq_step_config`, `s_meter`: set at start-up only). `ConfigEntryInfo` is in bank 2, 24 B a row: 480 B there | remove; check with keep-audit first (the stock carries UHSDR's AGC and NB, `docs/stock-firmware.md:185`) |
| R2 | T2's rest: `ts.pa_cw_bias` (store id 153, a calibration row) | in R1; `ts.pa_bias` no longer loads (`ui_configuration.c:189-191`) | remove in R1's job, xhigh review; keep-audit first |
| R3 | `ts.menu_mode`: set only to 0 at start-up (`uhsdr_main.c:204`) since menu-out took its setter, read 22 times (`pmr171_uikeys_glue.c` 11, `ui_driver.c` 5, 6 elsewhere); menu-out's leftovers (`UK_S_OPENING`, `UK_S_UHSDR`, `uk_menu_key`, `uhsdr_has`, `P171_UA_MENU`); the empty `UiDriver_DisplayMemoryLabel` (`ui_driver.c:1803`) | resolved sources; bytes inlined, not measured | remove |
| R4 | Our rows that drive nothing: dBm, frequency font, PTT on RTS; only the settings glue reads them (`pmr171_uiapps_glue.c:385,464,454`) | UHSDR's readers are compiled out or not linked (`cat_driver.c`) | not purge: keep-audit (the stock shows dBm, `stock-firmware.md:115`) |
| D4r | 61 calls through UHSDR's `UiLcdHy28_PrintText*` (`ui_driver.c` 58, `ui_spectrum.c` 3), drawn in our font; `UiLcdHy28_PrintTextCentered` linked | `nm`, resolved sources | replace: `Pmr171Font_*` |
| E2r | `SerialEEPROM_eepromTypeDescs` (320 B, bank 1) for the info screen's EEPROM line (`ui_sysinfo.c:249-271`), `serial_eeprom.c:295` | `nm` | replace: the model table's type |
| T3 | `PMR171_RX_ONLY`: 101 lines (fork and `firmware/`, tests apart), 0 B in the TX image; `firmware-pmr171-rx` still built (`tools/build-uhsdr.sh:10`) | grep | remove on the owner's word |
| E1 | As on 7 Dec: `ConfigEntryInfo` 11,904 B (bank 2, 496 rows), `ui_configuration.c` 1,964 B, `config_storage.c` 512 B, UHSDR's `Flash_*` 1,532 B; three version rows nothing reads (`:253-255`) | `nm` | keep until the settings table owns every store id |
| A4 | `codes0`, `codes1` (81,920 B) are FreeDV 700D's codebooks (`codebooknewamp1.c:11,526`) | `nm`, compile units | keep while 700D is offered (`freedv_uhsdr.c:389-391`); bank 2 has 16,125 B free, too little to move them |
| T1 | UHSDR's power level (`RadioManagement_SetPowerLevel` 1,252 B) | the PA key's Power panel only stores (`firmware/uikeys/uikeys.c:83`) | keep: possibly needed |

Jobs 9 onward wait for keep-audit's findings. Each is one build with host tests first; no symbol on the guard list unless named.

9. `menu-mode-out` (R3): files above plus `firmware/uikeys/`, `test_uikeys.c`. Tests: `test_every_key`, panelsim key scenes. Risk low-medium (keys). Bytes: the build measures.
10. `font-names` (D4r): the 61 calls to `Pmr171Font_*`; guard `UiLcdHy28_PrintTextCentered`. Tests: panelsim every scene. Risk low.
11. `legacy-rows` (R1, R2): the rows out under `PMR171_BOARD`, stored ids left as legacy-startup left id 7, the fields out of `ts`; a check that the 20 ids stay out. Tests: `test_flash_store`, `make -C firmware check test`, settings kept over a restart. Risk medium (store; xhigh review for `pa_cw_bias`). 480 B of bank 2.
12. `eeprom-type` (E2r): guard `SerialEEPROM_eepromTypeDescs`. Tests: `check-pmr171-eeprom.sh`, `eeprom-negtest`, `test_eepromcal`. Risk medium, near the calibration read: xhigh review. 320 B.
13. `rx-only-out` (T3): the branches, the RX target and its test cases. 0 B in the TX image.
14. `store-own` (E1): a design job first (xhigh), then the shell goes. Bytes not known until designed.
