# Hidden and removed settings

Every UHSDR or stock setting we hide, hold back or removed, and why. The owner asked for this list (8 Dec 2026: "I want you to keep track of all the settings we have hidden or removed because it would be a bad idea to change them in one way or another"). The rows check (`tools/settings-rows-check.py`) keeps it true: every entry on its HELD, NOT_READ, TOUCH and INTERNAL lists (store fields and flag bits) needs its id in backticks here, and an id in backticks here must not have a settings row. A setting that has a row is named below without backticks. The lists and their comments are in the check; the design is `docs/settings-app.md` §1. Dates are 2026; "not known" means the code, reports and the owner's words don't say, and what would settle it is named.

## 1. Held because changing them is risky

No row in the settings app, panel or link. The store keeps whatever was saved or imported. A row for any of these fails the rows check. Job: menu-out-fix-2 and -3 (8 Dec; the coordinator's call, the owner hasn't decided otherwise), menu-out-fix-8 for the two scale bits.

- `PA_BIAS`, `PA_CW_BIAS`: the PA bias, sent to DAC1. UHSDR's menu: Power adjust, "PA Bias" and "CW PA Bias (If >0 )". The stock's own menu: not known (settle it with a read of the stock's menu strings). The TX drive uses the same DAC, so a wrong value reaches the drive too. Now set by: the stock calibration import at start (`uhsdr_main.c:401`) or the defaults (`ui_driver.c:930-935`); our code doesn't write it. Since legacy-startup (purge job 3) the PMR-171 image reads neither: `ts.pa_bias` and UHSDR's `RadioManagement_SetPaBias` are out of the build, and the bias and drive at a key-up come from `firmware/txswitch`. The stored values stay.
- `SENSOR_NULL`: UHSDR's "Pwr. Det. Null", the zero offset of the forward and reverse power sensors. Wrong, the power and SWR read wrong, and the SWR trip reads those. Now set by: the calibration import or the default.
- `DETECTOR_COUPLING_COEFF_2200M`, `DETECTOR_COUPLING_COEFF_630M`, `DETECTOR_COUPLING_COEFF_160M`, `DETECTOR_COUPLING_COEFF_80M`, `DETECTOR_COUPLING_COEFF_40M`, `DETECTOR_COUPLING_COEFF_20M`, `DETECTOR_COUPLING_COEFF_15M`, `DETECTOR_COUPLING_COEFF_6M`: UHSDR's "Coupling Adj." per band. Scale the measured power, and the SWR trip reads that power, so a wrong one can weaken the trip. Now set by: the calibration import or the defaults.
- `FLAGS2_LOW_BAND_BIAS_REDUCE` (below 8 MHz), `FLAGS2_HIGH_BAND_BIAS_REDUCE` (8 MHz up): UHSDR's "Reduce Power on Low Bands" and "...High Bands". They say how a band's power calibration value is read: off, it is divided by 100, not 400, so one toggle quadruples the drive amplitude against the calibration (`radio_management.c:489-490`, `:1513-1516`). The only bound is `TX_POWER_FACTOR_MAX_INTERNAL` (`:506-508`); its value is 0.55 (`uhsdr_board.h:119`), a cap on the scaled factor, not on the calibration. Fix-7 made two rows for them; fix-8 took them out (review-3). Now set by: the saved bits, kept as they are.
- `FLAGS1_TX_OUTSIDE_BANDS`: UHSDR's "TX on Out-Of-Band Freq.". Our TX range setting (regional, filters, wide open) and TX lock govern where we transmit, so a second switch would fight them. On NOT_READ in the check: fix-6 skips UHSDR's cut (`radio_management.c:548` has no line in the image). Now set by: our TX policy (`Pmr171TxPolicy`), the TX range setting. Menu-out-fix-6 and -7.
- The 2 m, 70 cm and 23 cm coupling factors (`COUPLING_2M`, `COUPLING_70CM`, `COUPLING_23CM` in `radio_management.h:171-173`): UHSDR has no store field for them, so no setting ever changed them; they run at UHSDR's built-in value. Whether that value is right for this radio's VHF and UHF power readings is not known; a power reading against a meter on those bands would settle it.
- PA temp limit, store id PMR171_PA_TEMP_LIMIT (has a row, 878): range stops at 70 C, the stock's figure, and each model's row in `firmware/txprotect` caps it. Why: no value above 70 is backed until the measurements in `docs/reports/thermal-review.md` section 5 (pa-temp-limit, 16 Dec 2026).
- SWR trip, store id VSWR_PROTECTION_THRESHOLD (has a row): range cut to 2-10 and never off (the owner, 8 Dec 2026: "Lowest setting 2"). Before, 1 meant off (`PMR171_SWR_STEP` was the one-time step from it); off, the trip never fires. The stock's trip fires after 25 results in a row over the setting (`docs/stock-firmware.md`). Now: the panel and the link share one handler, a stored 1 loads as the default 3, and `txprotect` never treats any value as off. Job settings-fixes, 30 Nov; fork 515402cf, here fbceefe. The owner hadn't answered when it was built (the report says "as written"); no later answer is recorded.
- Calibration (frequency, S-meter, voltmeter, per-band power and SWR trims, IQ), store id PMR171_CALIB_IMPORTED (has a row): shown read only in Settings › System; editing waits for its own design (`docs/settings-app.md` §7, question 2: recommended read only, "if you say nothing: read only"; the owner's answer is not recorded here). Wrong values spoil frequency, power readings or the drive.
- The stock's TX IF (settings `+0x4c`, stored as ids 74 and 73; the stock's menu steps it and clamps it to 45-200 MHz): no setting in ours. It is the unit's own value, imported read only at start-up with the TX inputs, as the BK4819 calibration (id 546) is (txif-import). Why: the 9 Dec sweep gave forward power only at the unit's value, none 12 or 24 kHz either side, and none at 45 MHz, the stock's reset value; a wrong IF means no output. Missing or outside 45-200 MHz, every key-up that uses the IF is refused ("TX IF not known"), never keyed on 45 MHz. Now set by: the import.

## 2. Removed because nothing uses them or they were dropped

Each is a store field or flag bit with no row. NOT_READ means the built image never reads the stored value: no use of it has a line in the image's line table (checked in menu-out-fix-2 for fields, fix-7 for bits, 8 Dec). A row would do nothing. The saved value stays in the store.

Never read, UHSDR's menu code is commented out or left out:
- `WIDE_FILT_CW_DISABLE`, `NARROW_FILT_SSB_DISABLE`, `MAX_RX_GAIN`, `NB_AGC_TIME_CONST`, `WATERFALL_OFFSET`, `SPECTRUM_SCOPE_NOSIG_ADJUST`, `WATERFALL_NOSIG_ADJUST`, `FFT_WINDOW`, `S_METER`: commented out in the store's descriptor.
- `AGC_CUSTOM_DECAY`, `DSP_NR_DECOR_BUFLEN`, `DSP_NR_FFT_NUMTAPS`: read only by UHSDR's menu or code this build leaves out. (Expert DSP and AGC values stay at their defaults; `docs/settings-app.md` §1, Dropped.)
- `METER_COLOUR_UP`, `METER_COLOUR_DOWN`, `SPECTRUM_TRACE_COLOUR`, `SPECTRUM_GRID_COLOUR`, `SPECTRUM_SCALE_COLOUR`, `FILTER_DISP_COLOUR`, `Scope_TRACE_HL_BW`, `Scope_TRACE_HL_BW_BGR`: the same reason; `docs/settings-app.md` says the main view's layout table sets the scope, meter and grid colours.
- `STEP_SIZE_CONFIG`, `I2C1_SPEED`, `I2C2_SPEED`: only overwritten at start (`uhsdr_main.c`); the bus speeds and the step button swap aren't for this board.
- `DSP_MODE_MASK`: `UiDriver_DspModeMaskInit` (`ui_driver.c:968`) overwrites it at start when no touch panel is found, and nothing here sets a touch panel present. Menu-out-fix-5.
- `TCXO_STATE`: UHSDR's "TCXO Off/On/Stop" and "TCXO Temp. (C/F)". The two rows menu-out-fix-5 made are gone: legacy-temp put the TCXO, temperature display and MCP9801 check under `PMR171_BOARD`, and in the integ-11 image nothing reads `df.temp_enabled` (only the store's load and save, and a clear at `ui_driver.c:2555`). Whether this board has the sensor: not known (a read of the board's parts list or the I2C bus would settle it). Job integ-11 and legacy-temp, 8 Dec.

Flag bits never read:
- `FLAGS1_SWAP_BAND_BTN`: UHSDR's "Band+/- Button Swap"; read only by UHSDR's band buttons (`ui_driver.c:890`), not in the image.
- `FLAGS1_SWAP_FWDREV_SENSE`: UHSDR's "SWR/PWR Meter FWD/REV Swap"; `radio_management.c:2043` has no line in the image, and our meters code reads forward and reverse itself.
- `FLAGS1_FREQ_LIMIT_RELAX`: UHSDR's "Freq. Limit Disable", already marked unused in UHSDR's menu; read only there. Our "Keep out-of-band" is a different bit, on a row.
- `FLAGS1_SCOPE_LIGHT_ENABLE`: `ui_spectrum.c:805` has no line in the image.
- `FLAGS2_TOUCHSCREEN_FLIP_XY`: no use outside its `#define`.
- `FLAGS2_UI_INVERSE_SCROLLING`: UHSDR's "Menu Inverse Scrolling"; read only by UHSDR's menu code.
- `FLAGS1_TX_OUTSIDE_BANDS`: see section 1.

Read, but only for a touch panel, and none is fitted (kept apart from NOT_READ so a future touch board shows up; menu-out-fix-8):
- `FLAGS1_REVERSE_X_TOUCHSCREEN` (`ui_driver.c:1013`), `FLAGS1_REVERSE_Y_TOUCHSCREEN` (`ui_driver.c:1021`).

Dropped menu entries (UHSDR's labels, no store id or one with no row; `docs/settings-app.md` §1, "Dropped, with why", menu-out and menu-out-fix, 8 Dec):
- Touchscreen via Menu (6), SI570, HMC1023 (6), Si5351a PLL reset, TCXO (2), I2C bus speeds (2), step and band button swaps: not on this board.
- FT817 clone TX and RX, TX audio via USB, show gains, debug info display, Rst Conf EEPROM, backup and restore config: test aids or EEPROM writers. Our link, CAT and the web app's backup file do these, and our firmware never writes the serial EEPROM.
- Filter Selection (14): the BW key steps every path, as the stock does.
- Scope, meter and waterfall-grid colours (7), menu inverse scrolling, step marker, filter width display, spectrum size, filter, AGC adjust and divisions: the main view's layout table sets them.
- DSP NR and notch internals (8), NR beta, asnr, smoothing and leak (8), SAM PLL (7), AGC WDSP slope, decay and hang (5), TX ALC (2), max RX gain, stereo, restart codec, spectrum type and magnify, dynamic tune (2), LSB/USB auto select, digital mode: expert values kept at their defaults, or done by the Modes list and the BW panel.
- Transmit Disable, TX on Out-Of-Band Freq., Band Definition, Menu SW on TX disable: replaced by TX lock, TX range and Region.
- Not dropped after all, now rows: transverter factor, Koch trainer, CW beacon, FM radio (question 4 in §7 had "drop" as the default and has no answer from the owner; the table shows rows for them). The transverter offsets themselves are dropped: the owner, 8 Dec 2026, "Remove it" (question 5). Per-band power adjust (30) and coupling (11) are the held fields in section 1.
- The stock's own settings we don't offer: not known. Nobody has made that list; a pass of `docs/stock-firmware.md` against the settings table would settle it.

- The PA key's Power panel rows Power (1-20 W), Range (H up to 20 W, L up to 5 W) and Drive (0-100 %), and the PA key's hold (UK_A_PA_RANGE): stored in the panel only, nothing on the radio read them. The panel's one row is now the real power step 1-25 (the link's setter). Ours has no power range to set: the only range is CAT 0x2C's, which only scales the next CAT 0x28 (RAM only) and moves no power; the drive is the stock's rule at the step (`Pmr171EepromCal_HfFactor`), with no setting of its own. Job pa-panel, 10 Dec 2026.
- Frequency font (`Freq_Display_Font`, 406, dead-settings-3): removed. It chose between UHSDR's old and modern digits, which only UHSDR's own frequency draw (`UiDriver_UpdateLcdFreq`) reads; our main view draws the frequency in the 28 px semibold font (`MV_F_FREQ`), the only font in the image of that size, and the stock has no such setting. The store keeps its value; nothing on the screen follows it.
- Watt limit on/off (`EEPROM_PMR171_WATT_ON`, 672) and VHF/UHF watt limit (`EEPROM_PMR171_WATT_VU`, 674), watt-protect, 16 Dec 2026: removed. The watt protection is always on, as the SWR trip is, with one limit for every band (the owner, 16 Dec 2026: "Its always on. But the user should be able to set the limit. With safe defaults on our firmware."). The one setting keeps 673, the old HF limit's id, so a saved HF value carries over. VHF/UHF keeps a 6 W cap in the model table, under the setting (Q6). A saved 672 or 674 is no longer read; both ids stay unused.
- CW's sideband (sideband-free round 5, 16 Dec 2026): removed. The owner: "Cw. Doesn't need a sideband. Cw is its own mode. Its just a carrier." No key, list, menu row, CAT mode or link field picks CW's side any more; CW receives on the upper side, and the screen shows "CW". UHSDR's CW sideband part of the CW mode setting (USB, LSB, auto) is set to USB by the dial-mode row and ignored at power-on.

## 3. Internal

Not settings: the firmware keeps them itself. Each has no row on purpose (menu-out-fix-2, -4, -7, 8 Dec).
- `ZERO_LOC`, `NUMBER_OF_ENTRIES`, `VERSION_MAJOR`, `VERSION_MINOR`, `VERSION_RELEASE`: the store's own bookkeeping (zero location, entry count, version).
- `AUDIO_GAIN`, `TX_POWER_LEVEL`, `DSP_MODE`, `VFO_MEM_MODE`, `MANUAL_NOTCH`, `MANUAL_PEAK`, `PMR171_RFG`, `PMR171_AB`: state the panel's own keys and knobs set (volume, power, DSP mode, memory mode, manual notch and peak, RF gain, A/B). Volume and RF gain now also have rows of their own with no store id (ctl-rx), which read and set the same values, so the app can set them.
- `TScal0_High`, `TScal1_High`, `TScal2_High`, `TScal3_High`, `TScal4_High`, `TScal5_High`: the six touch panel calibration words; no touch panel.
- `SPECTRUM_MAGNIFY`, `SPECTRUM_DB_DIV`, `SPECTRUM_SIZE`, `Scope_Graticule_Ypos`: set by the panel's span and range keys and the main view's layout at start (`pmr171_uikeys_glue.c`, `pmr171_mainview_glue.c`).
- `TX_AUDIO_COMPRESS`: the panel's compressor item (`pmr171_menu_glue.c`). `DIGI_MODE_CONF`: set by the mode keys and apps (`ts.digital_mode`).
- `PMR171_REGION_LOCK`: the TX range's Regional mirror. `PMR171_SWR_STEP`: the one-time flag for the SWR trip's step from 1 to 3 (`ui_configuration.c`). Both ours.
- `DSP_NOTCH_DECOR_BUFLEN`, `DSP_NOTCH_FFT_NUMTAPS`: the notch buffer and taps; the store's range is one value each (128, 64), so there is nothing to choose.
- `BAND_REGION`: UHSDR's band-edge set; it follows our region setting (`Pmr171TxPolicy_BandFollow`, menu-out-fix-4), so a second control would let the two disagree.
- `PMR171_FM_PRESET_9`, `PMR171_FM_PRESET_10`: broadcast FM presets 9 and 10 (keys 9 and 0), stored by a long press on the RADIO screen, as presets 1-8 are; presets are set from that screen, not from Settings.
- `PMR171_HVOL_MARK` (818): 1 once the handset volume drives the handset; a store without it loads the handset volume once as 64 (dead-settings-2).
- `PMR171_APP_USE_0`, `PMR171_APP_USE_1`, `PMR171_APP_USE_2`, `PMR171_APP_USE_3`, `PMR171_APP_USE_4`, `PMR171_APP_USE_5`, `PMR171_APP_USE_6`, `PMR171_APP_USE_7` (819-825, 991; 991 is KEYER's, keyer-ui-2): the apps' use counts behind Apps shown's "used ones first", two 8-bit counts a word, counted each time an app opens from the apps screen (dead-settings-3).

Counts on the check's lists (8 Dec, main 6b6f10b4): held 11 store fields and 2 flag bits, not read 25 store fields and 7 flag bits, touch only 2 flag bits, internal 30 store fields.

## UHSDR's power levels on the PMR-171 (power-steps, 9 Dec 2026)

- Hidden: UHSDR's five power levels, FULL, 5W, 2W, 1W and 0.5W, on the screen, in Settings (Tune power), in CAT 0x28 and on the link. The PMR-171 family shows and takes a step instead, 1-25 (25 the stock's top drive), in the channel programmer too, whether or not the model was read (power-steps-3).
- Why: none of those watt figures was ever measured on this radio, and 0.5W gave the same drive as 1W (`docs/reports/hf-review.md` finding 2). The owner, 9 Dec 2026: "Yeah do 1-20", then "No full or half power, just 1-20 or 1 to 30" and "Do one to 25". The drive is the stock's rule at the step (row / 100 x 0.55 x step / 25, capped at 0.55; range 1 holds the step at 12, under the stock's top there). Watts come back only once a measurement ties steps to watts.
- Other UHSDR boards keep UHSDR's levels (`eepromcal_power_steps`, by model id).
- Not a setting: the store's marker `PMR171_PWR_STEPS` (816), how the store holds the power (0 UHSDR's levels, 1 steps 1-20 from power-steps-2's builds, 2 steps 1-25), read once at start to carry an older store over to steps. STATE's 0.1 W field stays for old clients: `docs/protocol.md` (1.6).

## Key panel rows removed (dead-keys, 10 Dec 2026)
Rows in the key panels (`firmware/uikeys/uikeys.c`) that had nothing behind them; brief `docs/briefs/dead-keys.md`.
- Audio panel, Speaker (on, off): no speaker switch in ours and none found in the stock's AF panel (`docs/stock-firmware.md`, AF › SVOL is the volume).
- RF panel, Attenuator (0, 10, 20 dB): no attenuator found on the board or in either stock (`docs/reports/keep-audit.md`, preamp and attenuator row).
- R/X long, "Repeater offset" (Shift, Offset): the stock's R/X long is the RIT and XIT offsets, and the stock works repeaters with split and the tones (`docs/stock-firmware.md`, Repeaters); its channel record holds no shift or offset. The panel is now RIT and XIT.
- RF long, USB audio "To the laptop": no level behind it in ours (the codec's USB receive audio has no gain setting). "From the laptop" became "USB/line in gain": Settings' Line in gain (id 79), the line in jack's gain only: with USB audio or USB I/Q picked the computer's audio level sets TX, and the row shows "set by computer" (usb-gain-fix).
- SPLIT long, CTCSS: the stock's L-Time (lead-in length) is not added: UHSDR's tone burst is a fixed 1 s, so there is nothing to set. Its L-Voice is the panel's Tone burst (Settings' FM tone burst, id 303). "Squelch by tone" became RX tone, the FM panel's RX tone item (UHSDR's tone detector); whether that detector gates the squelch was not traced in this job.

## CW decoder rows hidden (decoders-own, 14 Dec 2026)
UHSDR's CW decoder is replaced by ours (`firmware/decrx/cwrx.c`, report `docs/reports/decoders-own.md`). Two of its rows have no meaning in ours and are hidden (`ST_M_NONE`); their store ids stay.
- CW threshold (id 410): UHSDR's fixed level on its Goertzel's output (and, with 3 Goertzel on, the time constants of its averagers). Ours sets its threshold from the noise floor learned in the gaps and the signal's level, so a fixed level has nothing to act on. The link's CW threshold still stores the value; it acts on nothing.
- CW 3 Goertzel (0x1000 + 37): UHSDR's choice between the fixed threshold and three Goertzels for an adaptive one. Ours is always adaptive.
The block, noise cut, spike cut, LED and snap rows act on ours as they did on UHSDR's (the report's Part 2).

## CW offset row hidden (fix-130-2, 18 Dec 2026)
- CW offset (id 173, choices TX, RX and shift; UHSDR's CW Freq. Offset): hidden (`ST_M_NONE`); its store id stays. Since #130's fix round 1 the carrier goes out on the dial, the receiver shifts by the pitch and the screen shows the dial in every offset mode, and since fix round 2 the keep-signal switch acts in every mode too. The row writes only the offset part on CW's one side (modes 0, 3 and 6), and nothing a user sees or hears differs between them. CW has no sideband choice (sideband-free round 5), so no choice is left for the row to make.

## Frequency calibration row hidden (freqcal-hide, 20 Dec 2026)
Settings › System's "Freq. calibration" (id 75, UHSDR's frequency calibration, -1499 to 1499 tenths of a ppm) is hidden (`ST_M_NONE`) until something applies it; the owner said yes to hiding it on 20 Dec 2026. Why: its help tells the user to zero-beat a known signal and adjust it, but nothing on this radio acts on the value. The setter passes it to `Pmr171Osc_SetPPM` (`pmr171_osc_glue.c`), which ignores it: the Si5351 is not the LO here and is never retuned. The receive LO is the SPI4 PLL and the TX carrier comes from the BK4819 and the Si5351's CLK2, and the value corrects none of them.
- Kept: the store id, the stored value and the setter. The row stays in the table under its id, so a path that sets a row by its id (the link's settings commands) still reads and sets it, as with the CW threshold above; it acts on nothing. Whether the link's menu read lists hidden rows was not traced in this job. Our CAT's calibration commands (0x55-0x64) are the stock's per-band values, not this one.
- How it could work, and what a radio check needs: `docs/reports/freqcal.md`.

## UHSDR's three keyer texts (usb-kbd, 23 Dec 2026)

`ts.keyer_mode.macro`, three texts recorded with a USB keyboard's Shift+F5 to Shift+F7 and sent with F5 to F7. Nothing else in the PMR-171 build reached them: UHSDR's own buttons get no key (legacy-keys). They were in RAM only, empty at each start. Those keys are the stock's IF gain, MODE and spectrum now, and no key but TAB and A-CALL's transmits. The functions (`UiAction_PlayKeyerBtnN`, `UiAction_RecordKeyerBtnN`) stay in `ui_driver.c`, out of the PMR-171 build. In their place: A-CALL's stored texts (ALT+F1 to ALT+F5, the keypad's 1 to 4 held, its screen and Settings rows) and the app's text presets.
