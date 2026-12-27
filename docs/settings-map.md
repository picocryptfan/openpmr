# Settings map: every radio setting and the web app

Written 2 Dec 2026 (`web-settings`). Item ids are UHSDR's `CONFIG_`/`MENU_` enum numbers (`firmware/menuwalk/menuwalk.h`), fixed only for a build, so the table names the menu label; the web app finds each by label (`web/settings.js` `PAGES`). "Web" is what the web app reads and writes: **tree** the whole menu (MENU_READ, SET_GET, SET_VALUE, SET_STEP; there before this job), **page** also on its radio page (this job), **no** none. "?" marks a label match not yet seen on the radio.

## SET page (`firmware/uiapps` `ua_rows`)

| Setting | Menu label (item) | Web |
|---|---|---|
| Brightness | BACKLIGHT (CONFIG_PMR171_BACKLIGHT) | page |
| Screen sleep | LCD Auto Blank (CONFIG_LCD_AUTO_OFF_MODE) | page |
| Key labels | Key Labels (CONFIG_PMR171_KEY_LABELS) | page |
| Screen layout | Screen Layout (CONFIG_PMR171_SCREEN_LAYOUT) | page |
| Key beep | Key Beep Volume (CONFIG_BEEP_VOLUME) | page |
| Tuning step | Tuning Step (CONFIG_PMR171_TUNE_STEP, `uikeys`' step table) | page |
| Linked view | Linked View (CONFIG_PMR171_LINKED_VIEW) | page |
| Apps shown | Apps Shown (CONFIG_PMR171_APPS_SHOWN) | page |
| TX lock (off by default, TX-related) | TX Lock (CONFIG_TX_DISABLE) | page |
| TX range (filters by default, TX-related) | TX Range (CONFIG_PMR171_TX_RANGE) | page |
| Region (TX-related) | Region (CONFIG_PMR171_REGION) | page |
| Clock | Clock Source (CONFIG_PMR171_CLOCK) | page |
| CW keyer | opens the CW keyer panel, not a setting | - |
| Scan range, from, to, on a signal, wait after, time on a signal, stop S-level, priority channel (8) | Scan Range, Scan From Channel, Scan To Channel, Scan On a Signal, Scan Wait After, Scan Time on Signal, Scan Stop Level, Scan Priority Channel (CONFIG_PMR171_SCAN_*) | page |

## Each mode's settings (`firmware/uikeys` panels, the Modes list's rows)

| Mode: setting | Menu label (item) | Web |
|---|---|---|
| CW: speed, keyer | Settings, Modes: CW speed (store 13), Keyer mode (14); UHSDR's items gone (settings-move-5) | page |
| CW: pitch | Settings, Modes: CW pitch (80, a TX row, 400-2000 Hz in 10); UHSDR's item gone | page |
| CW: weight, sidetone level, paddles reversed, TX to RX delay | Settings, Modes: Keyer weight (388, 50-150 %), Sidetone level (15, 0 off to 15), Paddles reversed (88), TX to RX delay (89, a TX row, 0-500 ms in 10); UHSDR's items gone | page |
| CW: break-in | none: stored on the panel only, nothing behind it | no |
| LSB, USB, AM: AGC | AGC WDSP Mode (MENU_AGC_WDSP_MODE) ? | page |
| LSB and USB: compressor | TX Compressor (MENU_PMR171_TX_COMP, row 655; UHSDR's TX Audio Compress held at 0 while it is on) | page |
| LSB, USB, AM, FM: mic gain | Mic Input Gain (MENU_MIC_GAIN) | page |
| FM: squelch | FM Squelch (CONFIG_PMR171_FM_SQL, `ts.fm_sql_threshold` as RXP_SQL) | page |
| FM: deviation, TX tone, RX tone | FM Deviation, FM Sub Tone Gen, FM Sub Tone Det (MENU_FM_*) | page |
| RTTY, PSK31 | no settings of their own yet (the radio's panel says so) | - |
| JS8: INFO text | JS8 INFO text (row 997-1011) | page |
| JS8: the speeds heard | All JS8 speeds (row 501) | page |
| FT8: decoding, TX watchdog, station | FT8, FT8 TX WD, FT8 STATION (read only; FT8_STATION sets it) | page |
| FreeDV: submode, squelch level | FreeDV Mode, FreeDV Squelch threshold (MENU_DEBUG_FREEDV_*) ? | page |
| FreeDV: squelch on or off | FreeDV Squelch (CONFIG_PMR171_FDV_SQL, `freedv_conf.squelch_snr_thresh` stored, 0 off) | page |
| FreeDV: text sent, clip | none: nothing behind them on the radio | no |

## EQ, compressor and passband edges (store rows 649-659)

The radio has no page of its own for these: the menu tree, and the web app's "EQ and compressor" page by label.

| Row | Setting | Menu label (item) | Web |
|---|---|---|---|
| 649, 650, 651 | RX EQ peaks at 500 Hz, 1 kHz, 2 kHz, dB -20..20 (0) | RX EQ 500Hz, RX EQ 1kHz, RX EQ 2kHz (MENU_PMR171_EQ_RX_500, _1K, _2K) | EQ and compressor: RX 500 Hz, RX 1 kHz, RX 2 kHz |
| 652, 653, 654 | TX EQ peaks, the same | TX EQ 500Hz, TX EQ 1kHz, TX EQ 2kHz (MENU_PMR171_EQ_TX_500, _1K, _2K) | EQ and compressor: TX 500 Hz, TX 1 kHz, TX 2 kHz |
| 655 | TX compressor, 0 off (0) to 10 | TX Compressor (MENU_PMR171_TX_COMP) | EQ and compressor: TX compressor; LSB and USB: Compressor |
| 656, 657 | SSB passband low edge, Hz, 0-1000 (300); high edge, 1000-5000 (2700), 50 Hz steps, on the Custom filter path | Settings, Receive: SSB edge low, high; UHSDR's items gone (settings-move-4) | EQ and compressor: RX low edge, RX high edge |
| 658, 659 | CW passband low edge, 0-1500 (500); high edge, 200-2000 (1000) | Settings, Receive: CW edge low, high; UHSDR's items gone | EQ and compressor: CW low edge, CW high edge |
| 660, 661 | WeFax lines a minute, 0 60, 1 90, 2 120 (2), 3 240; IOC, 0 576 (0), 1 288 | WEFAX LPM, WEFAX IOC (CONFIG_PMR171_WEFAX_LPM, _IOC) | Weather fax: Lines a minute, IOC (by label) |

The EQ's bass and treble bands are UHSDR's rows 360-361 (RX) and 364-365 (TX), on the same page as RX bass, RX treble, TX bass, TX treble.

## Quick panels (`firmware/uikeys` POP)

Bound to UHSDR through rxpanel, cwpanel or the spectrum: volume, treble, bass, RF gain, AGC, IF gain, squelch, preamp, span, range, waterfall speed, NR strength, NB threshold (13; their menu items, where UHSDR has one, not traced: tree at most, no page). Stored on the panel only, nothing behind them: speaker, line out, attenuator, auto notch, AFC, power, PA range, drive, CTCSS tone and squelch, USB audio format and levels, repeater shift and offset (15): no.

## Menu items no radio page shows (tree only)

PMR-171 Settings: KEY-LED, LED_BRIGHTNESS, FAN-EN-TEMP, FAN-AUTO, VOX_EN, VOX_THRESHOLD, DECODER, WEFAX LPM, WEFAX IOC, GPS, GPS CLOCK, GPS GRID, GPS FIX (info), APRS BEACON, APRS SSID, APRS PATH, APRS SYMBOL. Configuration: TOT-TIMER, USB/SDR, RS-232 CAT, Import Channels (action), FM Radio, FM Frequency, FM Seek, FM Volume, FM Preset, FM Save Preset, FM Signal (info). Bluetooth: Module Family (info), BT Volume, BT Mic Level, BT MUSIC Volume. And the rest of UHSDR's menu.

## Counts

The radio's own pages hold 40 settings (SET 21, the modes 16 distinct, FT8 3). Before web-settings the web app reached the 30 with item ids through the menu tree only, none on a radio page; web-settings put all 30 on their radio page, and settings-ids gave 7 more an id: 37 now. 3 have none: CW break-in, text sent, clip.

## Giving the rest an id

Done for key labels, linked view, apps shown, clock and tuning step (settings-ids): each menu item reads and sets its SET row through the uiapps glue (`ua_menu_rows`), so the menu and the SET page share one value, range and text; FM squelch steps `ts.fm_sql_threshold`, as the FM panel does. Left: CW break-in and FreeDV squelch on or off need a value behind them first (cwpanel, `freedv_uhsdr.c`), then the same; text sent and clip have nothing behind them.
