# The last purge jobs: what they need

From the read-only trace `legacy-trace` (main b14c0d13, fork `legacy-trace` at 252f2c12). Paths in the fork are under `drivers/`. "Guess" marks what was not traced to the end.

## 1. H3, temperature (job 6)

The PA temperature is already ours, end to end, but for where its read is called:
- Read: `Pmr171Meters_HandleVoltage` (`pmr171/pmr171_meters_glue.c:52`) reads PB0's NTC (ADC1 9) beside the battery, called from UHSDR's `UiDriver_HandleVoltage` in the main tasks' `STATE_VOLTAGE`, every 80 ms (`SCTimer_VOLTAGE`, 8).
- Convert, filter, range: `firmware/meters` (`meters_feed_adc1`): a first value from 4 reads (about 320 ms, the fan rule's only), then the average of 32 reads, about every 2.6 s; outside `temp_min_c`..`temp_max_c` is unknown, a converted failure is `meters_temp_failed`.
- Check: `firmware/txprotect` through `pmr171_txprotect_glue.c:94-104` (hot on/off hysteresis, `TXPR_HIGH_TEMP`; unknown is `TXPR_NO_TEMP`), ticked from `ui_driver.c:8097` (`Pmr171TxProtect_Tick`).
- Other readers: the fan (`pmr171_lights_glue.c:77`, `FanTempC`, `PaTempFailed`), the app (`pmr171_oproto_glue.c:1273`, `pa_temp_x10`). Not on the screen, not in CAT. `meters_temp_high` has no caller in the image (tests only).

What is UHSDR's is the LO temperature (the MCP9801 and SoftTcxo), which the PMR-171 does not have:
- `Osc_Init` calls `SoftTcxo_Init` (`ui/oscillator/soft_tcxo.c:241`): it probes 0x90 on `hi2c1` (`MCP_I2C`, ovi40 board config) and writes the config register if anything answers. `MX_I2C1_Init` puts PB6/PB7 on I2C1; on the PMR-171 those are USART1, the Bluetooth module (`pmr171_bt_glue.c:50`). Guess, order not traced: the probe runs on the Bluetooth lines before the BT glue takes them back.
- `STATE_LO_TEMPERATURE`, every 640 ms (`ui_driver.c:8236`): `UiDriver_HandleLoTemperature` (does nothing with no sensor), and in the same state the load figure and the RTC clock (`Pmr171MainView_Clock`), which must stay.
- `df.temp_factor` goes into `osc->prepareNextFrequency` and `RadioManagement` (stays 0 with no sensor); the start-up row "temperature sensor" shows "not fitted"; the menu's "TCXO Off/On/Stop" and "TCXO Temp. (C/F)" (`MENU_BASE`) are still reachable.

The move, one test each (xhigh review: TX refused while the PA is hot or unknown, the fan rule unchanged):
1. `meters_tick(ms)` in `firmware/meters` owns the 80 ms read cadence. Test: host, first fan value at 320 ms, the first average and with it `temp_known` at 32 reads, nothing known before, and a failed NTC stays unknown.
2. The glue calls it next to `Pmr171TxProtect_Tick`; `STATE_VOLTAGE`'s PMR-171 branch goes. Test: host `test_txprotect` with the meters' output fed through (no TX before the first average, hot refuses, clears at `temp_off_c`); panelsim battery figure unchanged.
3. The RTC clock and load figure move out of `STATE_LO_TEMPERATURE`; the state, `SoftTcxo_*`, MCP9801, the TCXO display and both TCXO menu items go under `PMR171_BOARD`; `df.temp_factor` fixed 0. `MX_I2C1_Init` skipped on the PMR-171 if nothing else uses `hi2c1` (check `SI5351A_I2C`, `SI570_I2C` are dead first). Guard: `SoftTcxo_Init`, `SoftTcxo_HandleLoTemperatureDrift`. Test: legacy check and negative test, panelsim clock scene.
4. The start-up row reads the NTC instead: "PA temperature ok / failed" from `meters_temp_failed`. Test: host test of the row text.

Job line: `legacy-temp`, Opus high, xhigh review. Files: `firmware/meters`, `pmr171_meters_glue.c`, `ui_driver.c`, `soft_tcxo.c`, `osc_interface.c`, `ui_menu*.c`, `basesw/ovi40/Src/main.c`, `tools/legacy-symbols.txt`. Tests: steps 1-4, `make -C firmware check test`, panelsim. On the radio, no TX: start-up rows, the PA temperature in the app as it warms, the fan at boot and at FAN-EN-TEMP, Bluetooth CAT still pairs.

## 2. N1, UHSDR's menu (job 5)

On the PMR-171 the menu still reaches 243 items (hidden ones included): 35 in `MENU_PMR171_SET`, 208 in UHSDR's own groups (base 28, config 61, display 21, CW 15, filter 14, power 50, touch 5, debug 14). Those 208 are table duplicates (they go with `settings-link`'s list) or settings §1 dropped. Not yet in `firmware/settings/settings.c` (91 store ids, 7 keyless), by §1's group:
- 7 Position and time: GPS 541, GPS clock 542, grid 543, APRS beacon 544, SSID 545, path 546, symbol 547, KISS TNC 548; GPS FIX and SAT TRACK, SAT LIST (info and actions, no store id).
- 8 Links: USB/SDR 436, RS-232 CAT 438, "PTT via virtual RTS" (`CONFIG_CAT_PTT_RTS`, store id not traced).
- 9 Radio: FAN-EN-TEMP 498, FAN-AUTO 499; tuner on 566, auto 567, SWR accepted 568, time 569, steps 570, state (571, info); low voltage threshold and its on/off, `LOW_POWER_CONFIG` 387 (bit fields).
- 10 Crypt and hopping: crypt 619, key slot 620, receive 621, own id 622, target id 623; hop 624, set 625, start 626, end 628, step 630, first 631, last 632, rate 633, pattern 634, time 635, hold 636.
- 11 System: System Info's lines (info rows).
- 5 Modes: complete by the commits (CW, FM, FreeDV, FT8, Olivia rows); matched by label for the keyless rows, so medium confidence for the FM tones and the Olivia pair.

Jobs:
- `settings-move-9` (groups 8, 9): fan, tuner, low voltage, USB/SDR, RS-232, PTT by RTS; each menu entry and case out in its commit. Tests: host `test_settings`, a panelsim scene per group, the runner steps each row. On the radio: each row once, restart, values kept; the tuner rows with no TX.
- `settings-move-10` (groups 7, 10): GPS, APRS, KISS, crypt, hop (21 rows; text and number kinds exist). Same tests. On the radio: each row once, restart; no TX.
- `settings-move-11` (11 and the actions): System Info, GPS FIX, SAT TRACK and SAT LIST as info and action rows; the check that every §1 row is in the table passes.
- `menu-out` (xhigh review): hold MENU then 0 goes; `ui_menu.c`, `ui_menu_internal.c`, `ui_menu_structure.c` and the tree in `pmr171_menu_glue.c` compiled out; callers in `ui_driver.c` (16), `ui_spectrum.c` (7), `pmr171_menu_glue.c` (7), `pmr171_uikeys_glue.c` (2), `pmr171_cat_glue.c` (1) moved or removed; menuwalk walks the table only; the menu's `ts.Layout` geometry goes; the descriptor tables on the guard. Tests: full host suite, every panelsim scene, layout check, the link's MENU_READ test. On the radio: every key and hold, Settings and the app's page, no TX.

## 3. D7, the scope and waterfall drawing

Brief and code differ: the plan's "replace: `rxpanel`" names the receive controls table (`firmware/rxpanel`), not a renderer; there is no portable scope or waterfall module yet.

What it replaces (`ui/lcd/ui_spectrum.c`, 2,516 lines): `UiSpectrum_Redraw` (2065), called on every main loop pass (`ui_driver.c:8176`), runs on receive when `ts.scope_scheduler` (scope speed x 50) or `ts.waterfall.scheduler` reach 0 (both counted down at `ui_driver.c:7873-7878`; guess: per 1 ms tick), skipped under the band list, SSTV and data screens. Under it: `RedrawSpectrum` (1614), `DrawWaterfall` (1261), `ScopeStandard_UpdateVerticalDataLine` and `DrawLine` (517-589), `DrawFrequencyBar` (1928), `DisplayFilterBW` and `CalculateDisplayFilterBW` (1852-1928), `CreateDrawArea` (589), `CheckNewGraticulePos` (117), `InitSpectrumDisplayData` (1081), `CalculateLayout` (57), and ours inside it: `Pmr171Repaint` (745), `Pmr171Zoom` (2115), `Pmr171Bins` and `Pmr171Scale` (the app's data). It reads `sd` (the FFT, `RedrawType`), `ts.scope_*`, `ts.waterfall`, the spectrum window from `mv_layout`, the filter bandwidth, snap and dBm. Panel calls: `DrawStraightLine` 15, `DrawFullRect` 4, `DrawStraightLineDouble` 4, `DrawHorizLineWithGrad` 2, bulk pixel writes 3 (the waterfall line), text 6, all on the ST7789 bus that every draw shares (D3, `Pmr171Dma_*`).

Jobs:
- `scope-model`: a portable `firmware/scope`: bins to column heights, the waterfall's colour line, frequency bar labels, the filter box, the graticule, keyed by panel size. Tests: host golden arrays from set FFT data. No radio.
- `scope-draw`: the glue draws from the model through D3, replacing the functions above under `PMR171_BOARD`; FFT and `Pmr171Bins` kept. Tests: panelsim scope, waterfall, both, zoom, CW snap scenes; a frame-time count no worse. On the radio: waterfall and scope on receive, zoom, band change, CW snap, the display frozen in TX.
- `scope-out`: the old drawing compiled out, `UiSpectrum_DisplayFilterBW`, `UiSprectrum_CheckNewGraticulePos`, `UiSpectrum_Clear` on the guard. Tests: legacy check and negative test, all scenes.

## 4. D4, fonts

Old tables in `ui/lcd/ui_lcd_hy28_fonts.c`: `GL_Font16x24`, `GL_Font12x12`, `GL_Font8x12`, `GL_Font8x12_bold`, `GL_Font8x12_bold_short`, `GL_Font8x8`, `GL_Font16x24_8b_Square`; ours: `pmr171/pmr171_font.c`, `pmr171_font_tables.c`. Calls to `UiLcdHy28_PrintText*` in source (live and dead): `ui_driver.c` 113, `ui_lcd_hy28.c` 11, `pmr171_oproto_glue.c` 8, `freedv_uhsdr.c` 8, `ui_spectrum.c` 6, `ui_vkeybrd.c` 4, `ui_menu_internal.c` 3, `pmr171_chanui_glue.c` 3, `cw_decoder.c` 3. After N1 and D7, guess: the start-up screen and UHSDR's text message line in `ui_driver.c`, FreeDV's text, the CW decoder's text, the channel line and the oproto glue's 8 (purpose not traced).

Job line: `legacy-fonts`, after `menu-out` and `scope-out`. List what still links `GL_Font*` with `nm`, move each caller to `pmr171_font`, then the seven tables on the guard. Tests: legacy check and negative test, every panelsim scene. On the radio: start-up, FreeDV and CW decoder text, a channel's label.
