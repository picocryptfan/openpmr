# Settings app: the design

Written 6 Dec 2026 (settings-design-1). Design only; nothing here is built. The Settings app replaces the SET page and, in the end, UHSDR's menu (`docs/screen-plan.md` §4a): every setting this radio uses, in groups, on screens that take the whole body of the panel, and the same list in the phone and laptop app, both read from one table. TX lock stays off by default and the TX range stays Filters by default, with their meaning unchanged (`CLAUDE.md`).

## 1. Groups and settings

"Lives in" is a store id without its `EEPROM_` prefix (`ui_configuration.c`), a `ts.` field, or a UHSDR menu label in quotes where no store id was traced. Defaults stay in one place, the store's descriptor; the table never repeats them. "store" means the descriptor's, with the stock's in brackets where `docs/stock-firmware.md` §3 has it. TX-related rows (amber, refused while transmitting) are marked TX. None needs a restart except rows marked R?, which job 3 checks and flags (MENU_ITEM flag bit 2). Groups in this order; 1-9 open groups 1-9 from the group list.

| Group | Setting | Lives in | Values | Default |
|---|---|---|---|---|
| 1 Display | Brightness | PMR171_BACKLIGHT (497) | 0-5, 5 brightest | store (5) |
| | Screen sleep | LCD_BLANKING_CONFIG (177) | off, 10-150 s in 10 s | off |
| | Meter (the VFO line's right; its key changes it too) | PMR171_METER (670) | S units, dBm, supply volts | S units |
| | Key labels; linked view | 549; 550 | hide after 5 s, always on; never, when linked | hide; never |
| | Screen layout | PMR171_SCREEN_LAYOUT (561) | 1/3, 2/5, 1/2, waterfall only, spectrum only | 2/5 |
| | Apps shown (stored only) | 551 | all, used ones first | all |
| | Key light; LED brightness | PMR171_KEY_LED; PMR171_LED_LEVEL | off, on; 0-5 | store (on; 5; `lights.h`: the stock's is off) |
| | Signal in dBm | DISPLAY_DBM | off and UHSDR's two dBm readouts | off |
| | Spectrum speed; waterfall speed; waterfall colours | SPEC_SCOPE_SPEED; WATERFALL_SPEED; WATERFALL_COLOR_SCHEME | UHSDR's | store |
| | Scope smoothing | SPECTRUM_FILTER (82) | 1-20 | store |
| | Scope AGC rate | SPECTRUM_AGC_RATE (155) | 1-50 | store |
| | Waterfall contrast | WATERFALL_CONTRAST (182) | 10-225 | store |
| | Waterfall step | WATERFALL_VERTICAL_STEP_SIZE (180) | 1-5 | store |
| | TX carrier colour (menu-out-fix: the line marking the TX carrier in the spectrum and waterfall) | SPECTRUM_CENTRE_LINE_COLOUR (90) | 0-18: white, grey, blue, red 1-3, magenta, green, cyan, yellow, orange, cream, black, grey 1-6 | grey 4 |
| | S-meter attack; S-meter decay (menu-out-fix: how fast the meter rises and falls; higher is quicker) | SMETER_ALPHAS (412), the two halves of one field; `no store id of its own` for decay | 1-100; 1-100 | 50; 5 |
| | TX meter (menu-out-fix: the lower meter while transmitting) | METER_MODE (156) | SWR, audio, ALC | SWR |
| | Knobs follow TX (menu-out-fix: on TX and back, the on-screen knob items switch between their RX and TX ones) | FLAGS1 (170), `bit TX_AUTOSWITCH_UI_DISABLE`, on = bit clear | off, on | on |
| 2 Sound | Key beep; beep pitch | BEEP_LOUDNESS with FLAGS2_KEY_BEEP_ENABLE; KEYBOARD_BEEP_FREQ | off, 1-20; Hz | store (10) |
| | Volume: the Audio panel's, 0 mutes (ctl-rx) | `ts.rx_gain[RX_AUDIO_SPKR].value`, no store id of its own | 0-30 | 16 |
| | Volume limit; handset volume | MAX_VOLUME; PMR171_HVOL | UHSDR's; 50-80 in 2 | store (16); 73 |
| | Line out level | LINEOUT_GAIN | UHSDR's | store |
| | RX bass, treble | BASS_GAIN, TREBLE_GAIN | -20 to 20 dB | 2, 0 |
| | RX EQ 500 Hz, 1 kHz, 2 kHz | PMR171_EQ_RX_* (649-651) | -20 to 20 dB | 0 |
| | Bluetooth volume, mic, music | PMR171_BT_VOL, _BT_MIC, _BT_MUSIC_VOL | 0 to PMR171_BT_LEVEL_MAX | store |
| | Broadcast FM: on, station, volume (menu-out-fix; the presets stay out: nothing reads them without the menu) | `pmr171_fm_open`, not kept; PMR171_FM_FREQ (513), PMR171_FM_VOL (514) | off, on; 87.5-108.0 MHz in 100 kHz; 0-15 | off; store (93.8 MHz; 6) |
| 3 Transmit | TX lock (TX) | TX_DISABLE (`ts.tx_disable` TX_DISABLE_ALWAYS) | off, on | off |
| | TX range (TX) | PMR171_TX_RANGE | filters, regional, wide open | filters |
| | Region (TX) | PMR171_REGION | not set, IARU 1, 2, 3, Canada, United States | not set |
| | TX timer (TX) | "TOT-TIMER" | 40-60 s, off, 2, 3, 5, 10 min | store (60 s) |
| | Power in watts (TX) | none: ours (pwr-watts) | steps, 1-50 W in 0.5 W | store 989 (steps) |
| | 100 % means 20 W (TX) | none: ours (watts-power) | off, on: CAT 0x28's percent as 0.2 W each | store 1014 (off) |
| | Watt protection (TX) | none: ours (watt-protect) | 1-50 W, every band, always on; VHF/UHF at most 6 W | store 673 (20 W) |
| | SWR trip (TX) | VSWR_PROTECTION_THRESHOLD | 2-10, never off | 3 |
| | PA temp limit (TX) | none: ours (pa-temp-limit) | 40-70 C (the stock's was fixed at 70 C, clear at 64 C), never past the model's row; at it transmit stops, key-up again from 6 C under it | store 878 (70 C) |
| | PA throttle from (TX) | none: ours (full-power; the stock never lowers the power for heat) | 40-65 C or off: 15 W at most from there, 10 W from 5 C on, 5 W from 10 C on, the lowest step from 5 C under the limit with any throttle; back 3 C lower; off: only the limit acts | store 637 (50 C; 66 is off) |
| | 10 m and 6 m TX (TX) | none: ours (spur-guard) | off: no TX from 28.0 to 29.7 MHz, or from 50.0 to 54.0 MHz | store 1012 (off) |
| | Tune power (TX) | TUNE_POWER_LEVEL | UHSDR's levels, keep current | keep current |
| | Mic gain; line in gain; mic or line (TX) | MIC_GAIN; LINE_GAIN; "Mic/Line Select" | UHSDR's; line in gain also sets the TX gain of the source picked (line in right, USB audio, USB I/Q) | store |
| | TX compressor | PMR171_TX_COMP (655) | off, 1-10 | off |
| | TX bass, treble; TX EQ 500 Hz, 1 kHz, 2 kHz | TX_BASS_GAIN, TX_TREBLE_GAIN; PMR171_EQ_TX_* (652-654) | -20 to 5 dB; -20 to 20 dB | 4, 4; 0 |
| | VOX (TX); VOX level | PMR171_VOX_EN; PMR171_VOX_THRESHOLD | off, on; 0-100; in TX only arming it is refused, off or down never | store (off; 1) |
| | Mic type (TX, menu-out-fix) | MIC_BOOST (16) | electret, dynamic (14 dB) | store |
| | TX audio filter (TX): the filter on SSB and AM TX audio | TX_FILTER (363) | standard (0, the same filter as soprano), soprano, tenor (wider, more treble), bass (wider, more bass) | standard (0) |
| | SSB TX filter (TX): off sends SSB TX audio unfiltered | FLAGS1 (170), `bit SSB_TX_FILTER_DISABLE`, on = bit clear | off, on | on |
| | AM TX filter (TX): off sends AM TX audio unfiltered | FLAGS1 (170), `bit AM_TX_FILTER_DISABLE`, on = bit clear | off, on | on |
| | TX mutes line out (TX): off, with translation off or in CW, the line out carries a TX channel; on mutes it | FLAGS1 (170), `bit MUTE_LINEOUT_TX` | off, on | off |
| 4 Receive | Tuning step | CONFIG_PMR171_TUNE_STEP (`uikeys`' table) | 1 Hz to 1 MHz, 7 steps | 100 Hz |
| | RF gain: the RF and IF panel's (ctl-rx) | `pmr171_rfg`, no store id of its own | 0-100 in 2; 0-48 with preamp B | 54 |
| | Preamp: the RF and IF panel's Preamp A/B (preamp-row); B only limits RF gain | `pmr171_ab`, no store id of its own | A, B | A |
| | AGC; AGC threshold | AGC_WDSP_MODE; AGC_WDSP_THRESH | UHSDR's 6; -20 to 120 dB | 2; store |
| | NB; DSP mode: what the DSP panel turns on and off (app-noise) | bits of `ts.dsp.active`, no store id of their own | off, on; off, NR, auto notch, NR and auto notch, manual notch, TONE | off |
| | NB level; NB time | NB_SETTING; PMR171_NB_TC | UHSDR's | 0; store |
| | NR strength; NR type; LMS gain | DSP_NR_STRENGTH; PMR171_NR_TYPE; PMR171_LMS_GAIN | UHSDR's; spectral, leaky LMS; 1 to max | store; spectral; store |
| | Notch frequency; Notch width | MANUAL_NOTCH; PMR171_NOTCH_BW | 200-5000 Hz; 10-600 Hz | 800 Hz; store |
| | SSB edges; CW edges | PMR171_RX_EDGE_LO, _HI (656-657); PMR171_CW_EDGE_LO, _HI (658-659) | 0-1000, 1000-5000 Hz in 50; 0-1500, 200-2000 Hz | 300, 2700; 500, 1000 |
| | Channel levels: a recalled channel sets the volume, squelch, gains and tone saved with it (the stock's "Factory Reset" switch) | PMR171_CHAN_LEVELS (510) | off, on | off |
| | Band pull; keep out-of-band frequency | PMR171_BAND_PULL; "Save Out-Of-Band Freq." | off, on | store |
| | Receive filter model | PMR171_RFPATH_MODEL (434), a TX row | 0-7 and not set; each id's name from the fork's model table (`Pmr171_ModelName`), none written in the table | the board's (6 on the PMR-171) |
| | AGC hang | AGC_WDSP_HANG (378) | off, on | store |
| | AGC slope | AGC_WDSP_SLOPE (377) | 0-200 | store |
| | AGC decay v. long | AGC_WDSP_TAU_DECAY_0 (380) | 100-5000 ms | store |
| | AGC decay long | AGC_WDSP_TAU_DECAY_1 (383) | 100-5000 ms | store |
| | AGC decay slow | AGC_WDSP_TAU_DECAY_2 (384) | 100-5000 ms | store |
| | AGC decay medium | AGC_WDSP_TAU_DECAY_3 (385) | 100-5000 ms | store |
| | AGC decay fast | AGC_WDSP_TAU_DECAY_4 (386) | 100-5000 ms | store |
| | AGC hang decay | AGC_WDSP_TAU_HANG_DECAY (381) | 100-5000 ms | store |
| | Notch speed | DSP_NOTCH_CONV_RATE (165) | 0-40 | store |
| | SAM lock range | SAM_PLL_LOCKING_RANGE (366) | 50-8000 Hz | store |
| | SAM step response | SAM_PLL_STEP_RESPONSE (367) | 1-100 | store |
| | SAM PLL bandwidth | SAM_PLL_BANDWIDTH (368) | 15-1000 Hz | store |
| | SAM fade leveler | SAM_FADE_LEVELER (371) | off, on | store |
| | Dynamic tuning: on, the tuning step grows when the knob turns fast | FLAGS1 (170), `bit DYN_TUNE_ENABLE` | off, on | off |
| | Smooth tuning: with dynamic tuning on, the step follows the knob speed smoothly | EXPFLAGS1 (427), `bit SMOOTH_DYNAMIC_TUNE` | off, on | off |
| 5 Modes | CW: speed, keyer, weight, pitch, sidetone level, paddles reversed, TX-to-RX delay (in the table, settings-move-5) | CW_KEYER_SPEED (13), CW_KEYER_MODE (14), CW_KEYER_WEIGHT (388), SIDETONE_FREQ (80, TX), CW_SIDETONE_GAIN (15), PADDLE_REVERSE (88), CW_RX_DELAY (89, TX) | 5-48 wpm; iambic B, iambic A, straight key, ultimatic; 50-150 %; 400-2000 Hz in 10; 0 off to 15; off, on; 0-2000 ms in 40 | store (iambic B) |
| | CW: decoder, threshold, practice, break-in | "CW decoder enable", "Signal threshold", PMR171_CW_PRACTICE (stored only), none yet | off, on; UHSDR's | store; off |
| | FM: squelch, deviation, TX tone, RX tone, tone burst | `ts.fm_sql_threshold`, "FM Deviation", FM_SUBAUDIBLE_TONE_GEN, _DET, FM_TONE_BURST_MODE | 0-20; 2.5, 5 kHz; off, 67.0-254.1 Hz; off, 1750, 2135 Hz | store (12); store; off |
| | FT8: decoding, TX watchdog, station (call and grid, text) | PMR171_FT8, PMR171_FT8_WD, PMR171_FT8_STATION (8 words) | UHSDR's; text | store; empty |
| | Olivia: pair, centre | "OLIVIA PAIR", "OLIVIA CENTRE" | 16 pairs; 500-2500 Hz | store |
| | WeFax: lines a minute, IOC; text decoder | PMR171_WEFAX_LPM, _IOC (660-661); PMR171_DECODER | 60, 90, 120, 240; 576, 288; UHSDR's | 120; 576; store |
| | CW offset (TX), menu-out-fix: hidden since #130 (its choices no longer change anything; `development/hidden-settings.md`) | CW_OFFSET_MODE (173) | TX, RX, shift | store |
| | CW beacon: on (TX; stopping it never refused), mode (TX), dot length (TX) | `Pmr171CwBeacon_Start`, not kept; PMR171_CW_BEACON_MODE (662), _DOT (663) | off, on; off, QRSS, DFCW; 1-120 s | off; store (off; 3 s) |
| | Koch trainer: on, lesson, speed, overall speed (sidetone only) | `Pmr171Koch_Start`, not kept; PMR171_KOCH_LESSON (664), _WPM (665), _EFF (666) | off, on; 1-39; 5-60 wpm; none, 1-60 wpm | off; store (1; 20; none) |
| | LSB/USB auto | LSB_USB_AUTO_SELECT (175) | off, on, on with USB on 60m | store |
| | CW decoder block | CW_DECODER_BLOCKSIZE (411) | 8-128 | store |
| | CW keyer: opens the keyer screen (speed, keyer, pitch, break-in; MODE twice, turn to CW, right arrow does the same) | `no store id`, an action | press the knob | - |
| | CW on Mode; Digital on Mode: off, the Mode key's list leaves out that mode (Digital: DIGI, RTTY and PSK31), except the mode in use; channels stored in it still come back in it | AM_MODE_DISABLE (152), `ts.demod_mode_disable` bits `CW, DIGI`, on = bit clear; `CW and Digital have no store id of their own` | off, on, each | on; on |
| | AM on Mode, FM on Mode and SAM on Mode: hidden since am-fm-always, fm-recall and mode-rows (`development/hidden-settings.md`); the MODE key's list, the channel screen's MODE step, channel recall and CAT always set AM and FM; AM on Mode is the `AM` bit of 152 (on by default since mode-rows); SAM on Mode is hidden because SAM is reached by holding MODE in AM on the channel screen, which doesn't read that row | `FLAGS2 bit FM_MODE_ENABLE`; `FLAGS1 bit SAM_ENABLE`, no store id of their own | off, on, each | on; off; off |
| | CW decoder: noise cut; spike cut; 3 Goertzel; tune helper; LED | CW_DECODER_FLAGS (430): `bit 0, bits 1-2, bit 3, bit 4, bit 5`; only noise cut has the store id as its row | off, on; off, spike, short pulse; off, on; off, on (the yellow line into the green box); off, on | on; off; off; on; on |
| 6 Scan | Range, from, to | 554-556 | the band, two channels, channels list; 1-1000 | the band; 1; 1000 |
| | On a signal, wait after, time on, stop level, priority channel | 557-560, PMR171_SCAN_SLEVEL (491) | 3 choices; 1-10 s; 1-30 s; S1-S15; off, 1-1000 | wait until it drops; 2 s; 5 s; store; off |
| 7 Position and time | Clock | 552 (GPS clock follows it) | from GPS, from the laptop, set by hand | from GPS |
| | Clock seconds (the clock shown as hh:mm:ss or hh:mm) | PMR171_CLOCK_SECS (875) | off, on | on |
| | Daylight time (one hour added to the clock shown; GPS, FT8, FT4, WSPR, JS8 and logs keep UTC) | PMR171_DST (874) | off, on | off |
| | Time zone (the clock shown only; GPS, FT8, FT4, WSPR, JS8 and logs keep UTC) | PMR171_TZ (669) | -12:00 to +14:00 in 15 min | UTC |
| | Time (shown only when set by hand) | "RTC Hour", "RTC Min", "RTC Seconds" | 0-23, 0-59 | - |
| | GPS; grid shown | PMR171_GPS (R?); PMR171_GPS_GRID | off, on | store |
| | APRS beacon, SSID, path, symbol; KISS TNC | PMR171_APRS_INT, _SSID, _PATH, _SYM; PMR171_KISS_TNC | UHSDR's; off, on | store |
| | Tone burst length, in group 5 (the stock's L-Time) | PMR171_BURST_TIME (508) | 50-300 in 10 ms units, shown as 500-3000 ms | 100 (1 s) |
| | Squelch outside FM, in group 5 | PMR171_RXSQL (534) | off, 1-20 | off |
| | GPS to computer: the module's sentences to the port that last sent CAT (the stock's GPS_TRANS) | PMR171_GPS_OUT (504) | off, on | off |
| | GPS sets the clock: while there is a fix; the Clock source "from GPS" turns it on | PMR171_GPS_CLOCK (542) | off, on | on |
| 8 Links | USB audio (R?); RS-232 CAT (R?) | PMR171_USB_SDR; PMR171_RS232 | audio, SDR; off, on at the stock baud | audio; on |
| | PTT by the virtual RTS line | "PTT via virtual RTS" | off, on | store |
| | CAT in sandbox: on, frequency changes by CAT do not switch bands or change the frequencies set by hand | FLAGS1 (170), `bit CAT_IN_SANDBOX`, no store id of its own | off, on | off |
| 9 Radio | Fan on at; fan follows temperature | PMR171_FAN_TEMP; PMR171_FAN_AUTO | 30-70 °C; off, on | store (45 °C; on) |
| | Tuner: on, auto, SWR matched, time, steps | "TUNER", "TUNER AUTO", "VSWR-TUNER", "TUNER TIME", "TUNER STEPS" | UHSDR's; 1.5-8.0 | store (3.0) |
| | Hold TUNE: with the radio's own tuner off, a held TUNE works that tuner all the same, or sends a carrier for an outside tuner, about 1 W and then up to 7 W until it starts (Outside tuner W, 502: the most it may use), 10 s at most and never over the power set (tune-outside, tune-watts, tune-out-two) | PMR171_TUNE_HOLD (1013) | Radio's tuner, Outside tuner | store (Radio's tuner) |
| | Tuner search: the stock's (bypass read first, then stops at the first SWR within 5 % of SWR matched) or ours (long, on towards 1.2) | PMR171_TUNER_SEARCH (877) | stock, long | store (stock) |
| | Low voltage threshold | "Low Voltage Threshold" | UHSDR's | store |
| | Tuner state (TX): what the tuner is doing now, read only | PMR171_TUNER_MATCH (571) | info: bypassed, a band's match, or none | none |
| | Clear tuner memory (TX group): clears every saved tuner match after a second press; refused during TX and during a tune. The memory: 24 matches, one for each part of a band (±0.5 % of the frequency it was stored at), in ids 571-618, 2 each; 879 marks the form. Today's one match per band is carried over as that band's fallback | none (an action) | action | none |
| 10 Crypt and hopping | Crypt on, key slot, receive, own id, target id (keys stay in the Keys app) | PMR171_CRYPT, _CRYPT_KEY, _CRYPT_RX, _OWN_ID, _TARGET_ID | off, on; 1-4; off, on; 1-255; 0-255 | store |
| | Hop on, set, start, end, step, first and last channel, rate, pattern, time, hold | PMR171_HOP_* | off, on; a range, stored channels; start 0-999999 kHz (0 is the dial); end 0-999999 kHz (0 is 19 steps above the start); step 1-1000 kHz; first and last channel 1-1000; rate 1-50 a second (1, 2, 4, 5, 8, 10, 20, 25, 40, 50); keyed, in order; auto, GPS only, bursts only; hold 5-300 s in 5 | off; a range; dial; auto; 25 kHz; 1; 10; 10; keyed; auto; 30 s |
| 11 System | Firmware update (USB); import channels; clear old channel sets | today's SET row; CONFIG_PMR171_CHAN_IMPORT, _CHAN_SETS | actions, each with a confirm | - |
| | About: firmware, based on, build, bootloader, CPU, flash, RF board | System Info's lines | info | - |
| | Calibration: frequency, S-meter, voltmeter, per-band power and SWR trims | imported from the stock (PMR171_CALIB_IMPORTED) | info, read only (question 2) | - |
| | RX frequency, TX frequency, Supply reading, S-meter correction: the user's own, on top of the factory's values, 0 is the factory's | PMR171_USER_RX_FREQ (535), _TX_FREQ (536), _VOLT (537), _DBM (538) | -200 to 200 tenths of a ppm; the same; -30 to 30 steps of about 0.1 %; -30 to 30 dB | 0 |
| | Off the page: Frequency calibration (nothing here reads it), dBm calibration, voltmeter calibration: our copy of the factory's values, which CAT still reads | FREQ_CAL (75), DBM_CALIBRATE (379), VOLTMETER_CALIBRATE (178) | -1499 to 1499 tenths of a ppm; -100 to 100 dB; 0-200 | store |
| | Frequency translation (TX; AM, FM and CW need it, so picking one turns it on at -12 kHz and off is refused in them), RX codec gain, TX start muting (TX) | FREQ_CONV_MODE (174), RX_CODEC_GAIN (9), TXRX_SWITCH_AUDIO_MUTE_DELAY (297) | off, +6, -6, +12, -12 kHz; 0-8, auto; 0-250 ms in 10 | store |
| | ALC release, ALC input gain (TX; set only at the custom compressor level, as the menu) | ALC_DECAY_TIME (157), ALC_POSTFILT_TX_GAIN (158) | 0-20; 1-25 | store |
| | Model check (TX): the answer when the saved model names another radio; a matching radio is never asked | PMR171_MODEL_ASK (671) | not asked (receive only until asked at the next start), PMR-171, TX at own risk, receive only | not asked |
| | About: RAM size, audio codec found, clock found, licence (GPLv3 text in the source archive), GPS fix (satellites and 6-character grid, NO FIX, or OFF) | `no store id`, info lines | info | - |
| | Satellites: tracking on or off; the list sent from the app with each next pass (rise UTC and peak elevation, or now); track the one shown on the dial frequency | `no store id; the satellite glue, Pmr171Sat_Menu` | off, on; list; an action, press the knob | off; -; - |
| | Transverter factor (TX) | XVERTER_DISP (145) | off, 1-10 | store |
| | RX IQ auto correction; RX IQ gain and phase, 80m and 10m | IQ_AUTO_CORRECTION (373); RX_IQ_* (19-20, 141-142) | off, on; -128 (off) to 127 | store |
| | TX IQ gain and phase (TX), 80m, 20m, 15m, 10m, 10m up, with translation on and off (CW) | TX_IQ_* (17-18, 139-140, 168, 300-301, 358, 414-425) | -128 (off) to 127 | store |
| | RTC calibration | RTC_CALIB (382) | -487-488 ppm | store |
| | CAT IQ frequency | CAT_XLAT (315) | off, on | store |

Dropped, with why (UHSDR's ids, so nothing else changes):
- Touchscreen via Menu (6): no touch panel. SI570, HMC1023 (6), Si5351a PLL reset, TCXO (2), I2C bus speeds (2), step and band button swaps: not on this board (TCXO: checked in integ-11, nothing in the image reads it; the store keeps it, on the rows check's NOT_READ list).
- FT817 clone TX and RX, TX audio via USB, show gains, debug info display, Rst Conf EEPROM, backup and restore config: test aids or EEPROM writers; our link, CAT and the web app's backup file do these, and our firmware never writes the EEPROM.
- Filter Selection (14): the BW key steps every path, as the stock does.
- Per-band power adjust (30), coupling (11), Pwr. Det. Null, FWD/REV swap: the stock's calibration, shown read only in System. IQ balance and phase (24), Freq. Calibrate, Voltmeter Cal. and dBm calibrate came back in System (menu-out-fix): the image reads them.
- Scope, meter and waterfall-grid colours (7), menu inverse scrolling, step marker, filter width display, spectrum size, filter, AGC adjust and divisions: the main view's layout table sets them. (The TX carrier colour, frequency font, S-meter attack and decay and TX meter came back as rows in menu-out-fix: the image reads them.)
- DSP NR and notch internals (8), NR beta, asnr, smoothing and leak (8), SAM PLL (7), AGC WDSP slope, decay and hang (5), TX ALC (2), RX codec gain and RX/TX freq xlate (back in System, menu-out-fix: the image reads them), max RX gain, stereo, restart codec, spectrum type and magnify, dynamic tune (2), LSB/USB auto select, digital mode: expert values kept at their defaults, or done by the Modes list and the BW panel.
- Transmit Disable, TX on Out-Of-Band Freq., Band Definition, Menu SW on TX disable: replaced by TX lock, TX range and Region.
- XVTR offsets (2; the factor is in System), Koch lessons (4) and CW beacon (3) now in Modes, FM radio in Sound (menu-out-fix; questions 4 and 5). SAT TRACK and SAT LIST, GPS FIX, TUNER STATE, Bluetooth family: moved to their apps, not dropped. Hall of Fame: in About.

Lists the rows check keeps (`tools/settings-rows-check.py`), each with why a store field or flag bit has no row:
- HELD, 11 calibration fields and 2 band-scale bits: the image reads them, but a wrong value can weaken a protection, so they get no row and the store keeps their saved or imported values. SENSOR_NULL feeds the power and SWR the trip reads. The 8 DETECTOR_COUPLING_COEFF fields (2200m, 630m, 160m, 80m, 40m, 20m, 15m, 6m) did too; the meter now takes the stock's factors from the calibration chip at every start (`docs/reports/stock-cpl.md`), and the fields stay on the list with no row. PA_BIAS and PA_CW_BIAS go to the PA bias DAC, which the TX drive also uses. The two bits, FLAGS2 LOW_BAND_BIAS_REDUCE (below 8 MHz) and HIGH_BAND_BIAS_REDUCE (8 MHz up), say how a band's power calibration is read: off, it is divided by 100 and not 400, so one toggle quadruples the drive against the calibration. A row for any of them fails the check.
- NOT_READ, 25 store fields and 7 flag bits: the image never reads the stored value (no use has a line in the built image's line table), so a row would do nothing. Some were only read by UHSDR's menu or code this build leaves out; the step size and the two I2C speeds are overwritten at start; TCXO_STATE came off the rows when legacy-temp put the temperature code under the board switch. The 7 bits are the band-button and FWD/REV swaps, the frequency limit relax, the scope light, UHSDR's TX outside bands (our TX range governs that), the touch screen's X/Y flip and menu inverse scrolling.
- Touch-only bits, 2: FLAGS1 REVERSE_X_TOUCHSCREEN and REVERSE_Y_TOUCHSCREEN are read only to set up a touch panel, and none is fitted. They are kept apart from NOT_READ, so a future touch board shows up here.
- INTERNAL, 30 store fields that are no setting: bookkeeping (the entry count, the version, the zero location), state the panel's own keys and knobs set (audio gain, TX power, DSP mode, memory mode, the manual notch and peak, RF gain, A/B, spectrum magnify, scale, size and graticule, the compressor level, the digital mode), the six touch panel calibration words (no touch panel), the TX range's Regional mirror and the one-time SWR step flag, the notch buffer length and taps (one value each), and BAND_REGION, which follows our region setting.

## 2. The screens

- Way in: the Settings tile in the Apps grid (today's SET tile). Later the Modes list's ▶ opens Settings › Modes at that mode's rows, so a mode's panel and the app's page are the same rows.
- Frame: rows 0-15 the status strip with "Settings" and the group's name, as `strip()` draws SET today; rows 16-227 the body; rows 228-239 the key line. Nothing of the main view shows.
- Group list: 8 rows of 24 px (16-207) in `P171_FONT_17B`: the number, the group's name, and at the right in `P171_FONT_14` a short state where it helps ("TX lock off, filters" on Transmit). Rows 208-227: the picked group's one-line description. 11 groups, so it scrolls a row at a time.
- Group page: 8 rows of 20 px (16-175) in `P171_FONT_16`, label at x 6, value right-aligned at x 314, `P171_FONT_16B` on the picked row, picked row on amber as today, TX-related values amber. Rows 176-227: the help in 3 lines of 16 px in `P171_FONT_14`, wrapped at 308 px by `um_wrap`. A group longer than 8 rows scrolls a row at a time with a 4 px bar at x 316-319. A row whose condition is false (Time, unless set by hand) is hidden, not greyed. Stored-only rows keep " *".
- Moving: the knob or up and down move a row and stop at the ends (no wrap); 1-9 on the group list open groups 1-9; ▶, the knob's press or MENU opens a group or starts an edit.
- Editing, by kind. On/off and lists of up to 8 choices: the knob or ◀ ▶ step in place, the value shown as "◀ value ▶" in amber. Longer lists (the 57 sub tones): the Modes list's popup (`draw_list`), knob moves, MENU picks. Numbers: the knob steps by the row's step, up and down by 10 steps, 0-9 type a value, clamped when kept. Text (FT8 station, APRS path when it becomes text): multi-tap on 2-9 as the Keys screen does (`firmware/keyscreen`, not `t9`, so nothing is learned), ◀ deletes; or typed in the app. Actions: a confirm that names its keys, as the firmware update row has now. Info: no edit.
- A value applies as it steps (brightness and beep show at once), through the same setter the link uses. The press or MENU keeps it and ends the edit; MENU long or the knob long puts back the value from before the edit. A TX-related row while TX is on or asked for: refused with "Not while transmitting" on the help line (the link's ERROR 7 rule).
- Leaving: MENU long or the knob long goes back a level (edit, page, group list, Apps grid); ◀ on a page outside an edit goes to the group list. PTT works on every screen; Settings stays open through a transmission.
- Key line: group list "knob move, ▶ open, MENU hold: back"; page "knob move, press edit, ◀ groups"; edit "knob change, press keep, hold: undo".
- Saving: nothing is written on leaving. The store's autosave (`UiDriver_AutoSave`) writes 10 s after the last change, in receive only, never during a CAT band sandbox, and tries again after 60 s on a failure (`UITIME_SAVE_*`); power off saves too. So a knob turned through 30 steps is one save. Wear: sectors 10-11 take turns; a 128 KB page holds 4,094 flash words, one per written value, and a full page moves to the other sector, which erases it (`docs/reports/store-h7.md`). Guess, not measured: a save writes only the values that changed, so a page lasts thousands of changes. Job 1 counts the words one save writes on the store's host harness.

## 3. One table, two lists

- `firmware/settings/` (portable C, host-tested) holds the table: per entry a key, group, kind (list, number, on/off, text, action, info), flags (TX-related, restart, stored only, a show-when condition), lo, hi, step, a display multiplier, unit, zero text, choices, label, help or one help per choice, and a model mask (PMR-171, TBR-119, Q900, as the receive filters are keyed). It replaces `ua_rows`.
- The glue keeps one get and one set per key (today's `row_get` and `row_set`, grown), calling UHSDR's own update function wherever the menu's handler does (AGC, codec, filters), so the radio, the app and the stock CAT get the same side effects and limits.
- The link walks the same table: menuwalk's `mw_get_fn` reads it, so MENU_READ lists the radio's own groups and labels in its order. Ids: 0x4000 + key, the key being the store id of the setting's value (stable across builds; store ids end at 668), or 0x1000 + n for one with none (actions, info, CW break-in); groups 0xD000 + the group's number. UHSDR's remaining tree follows ours under one group, "UHSDR menu", with its build-fixed ids, until job 4.
- Messages kept as they are: MENU_READ, MENU_ITEM, MENU_END, SET_GET, SETTING (and its push on a change), SET_STEP, SET_VALUE. Added: capability bit 29, "settings table" (ids stable, MENU_READ starts with the table); MENU_ITEM kind 6, text, and flag bit 3, hidden now (its show-when is false); SET_DESC 0x87 (C: u16 id, u16 from), answered by SET_DESC_R 0x88 (R: u16 id, u16 choice count, s32 step, unit[n], help[n] when from is 0, then choice names from `from`, as many as fit the client's longest payload); SET_TEXT 0x89 (C: u16 id, text[n], n up to 32), answered by SETTING, with SET_VALUE's TX-related and range rules. 0x87-0x89 are free in `docs/protocol.md` today.
- The app builds its Settings page from MENU_READ and SET_DESC: `PAGES` in `web/settings.js` and its label matching go. The backup file keeps id, label and value; a restore matches by id, and by label for a file from before.

## 4. The way off UHSDR's menu

What still needs it, in the order it moves: the web app's label lookups (job 2); every kept setting with no setter of ours yet, most of Receive, Modes, Radio and Links (job 3); System Info and calibration as info rows (job 3); then whatever else calls `UiMenu_*` outside `drivers/ui/menu/` (job 4 lists it first). Hold MENU, then 0 (`UA_A_UHSDR_MENU`) goes in job 4, once every §1 row is in the table, the app reads only the table, a device run has stepped every row and seen each survive a restart, and nothing outside the menu calls it. Then `ui_menu.c` (5,199 lines), `ui_menu_structure.c` and the menu tree in `pmr171_menu_glue.c` are compiled out.

## 5. Size

- Free (`build/merge-check.txt`, from the brief): bank 1 67,772 B, sectors 8-9 22,572 B. `tools/check-pmr171-layout.sh` fails a build with under 65,536 B free in bank 1, so bank 1 has 2,236 B of room.
- The table goes in sectors 8-9 (`.bank2_ro.settings`, as `ui_configuration.c` puts its descriptor in `.bank2_ro.config`); it is read only from the main loop (the pages and the link), as rule 5 of the layout check needs. Estimate, not measured: about 130 entries at 28 B (3.6 KB), labels 2 KB, help at most 80 characters each (about 9 KB), choice names 2 KB (sub tones made from their table, not strings): about 17 KB of the 22,572 B.
- Code in bank 1: pages about 5 KB, setters about 4 KB, link about 1 KB: about 10 KB, against 2,236 B of room. So each job pays as it goes: job 1 moves `ua_rows`' strings to bank 2 (about 2 KB back), and job 3 removes each UHSDR menu entry and handler case in the commit that moves its setting (guess: 30-60 B of code each, 25-40 KB for the whole menu in job 4). A job that can't stay above the floor stops and asks (question 1).

## 6. The jobs

1. `settings-table` (Opus high): the table, today's 22 SET rows moved into it with meaning and defaults unchanged, and the new group list, group page and edits for list, on/off, number and action. About 700 lines and a 300-line test; bank 2 about +5 KB, bank 1 at most +2 KB. Tests: host `test_settings` (keys unique, lo below hi, a step, choices matching the range, each label fits 180 px in `P171_FONT_16`, each help wraps to 3 lines of 308 px, the TX flag on TX lock, TX range, Region and SWR trip, their defaults unchanged), `test_uiapps` (keys to actions, undo on hold), panelsim scenes `setgroups`, `setpage`, `setedit`, with `set`'s help walk at 3 lines. Leaves alone: the link, the web app, UHSDR's menu, the store, the TX policy.
2. `settings-link` (Opus high): menuwalk over the table and UHSDR's remaining tree, the stable ids, bit 29, kind 6, SET_DESC, SET_TEXT, `docs/protocol.md`; the web app builds its page from them and drops `PAGES`; the backup keys by id; the duplicate UHSDR menu items of the SET rows go. About 400 lines of C and 300 of JS. Tests: host `test_menuwalk` and the link's tests (the new messages, a client longest payload of 64), the web app's tests; one runner call on the radio, linked, no TX. Leaves alone: the radio's pages.
3. `settings-move` (Opus high; split by group if it runs long): the rest of §1, each setter on UHSDR's own update function, its UHSDR menu entry and handler case removed in the same commit; text entry and the popup list. About 900 lines, bank 1 net at most 0. Tests: host tests per kind, a panelsim scene per group, a check that every §1 row is in the table; a runner steps every row once, restarts, and reads each back. Leaves alone: calibration data, the EEPROM, the TX policy.
4. `menu-out` (Opus high, xhigh review): hold MENU, then 0 goes, UHSDR's menu compiled out. Tests: the full host suite, every panelsim scene, the layout check (bank 1 back far above the floor), a device run with no TX. Leaves alone: the store and calibration.

## 7. Questions for the owner

1. If a job can't pay for its code by removing UHSDR menu entries, may it lower the 64 KB bank-1 floor for a while? Recommend no: it stops and asks. If you say nothing: no.
2. Calibration (frequency, S-meter, power and SWR trims, IQ): read only in Settings › System? Recommend read only now, editing later with its own design. If you say nothing: read only.
3. A "Reset settings" action (erases sectors 10-11 only, never the EEPROM)? Recommend yes, in System, behind a confirm. If you say nothing: not built.
4. CW Koch lessons and beacon: drop them? Recommend drop, keeping the stock's practice switch. If you say nothing: dropped.
5. Transverter offsets: drop them? Recommend drop until someone needs them. If you say nothing: dropped.
6. The tile reads "Settings" in place of "SET"? Recommend yes. If you say nothing: Settings.
