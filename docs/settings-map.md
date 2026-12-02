# Settings map: every radio setting and the web app

Written 2 Dec 2026 (`web-settings`). Item ids are UHSDR's `CONFIG_`/`MENU_` enum numbers (`firmware/menuwalk/menuwalk.h`), fixed only for a build, so the table names the menu label; the web app finds each by label (`web/settings.js` `PAGES`). "Web" is what the web app reads and writes: **tree** the whole menu (MENU_READ, SET_GET, SET_VALUE, SET_STEP; there before this job), **page** also on its radio page (this job), **no** none. "?" marks a label match not yet seen on the radio.

## SET page (`firmware/uiapps` `ua_rows`)

| Setting | Menu label (item) | Web |
|---|---|---|
| Brightness | BACKLIGHT (CONFIG_PMR171_BACKLIGHT) | page |
| Screen sleep | LCD Auto Blank (CONFIG_LCD_AUTO_OFF_MODE) | page |
| Key labels | none (config id only) | no |
| Screen layout | Screen Layout (CONFIG_PMR171_SCREEN_LAYOUT) | page |
| Key beep | Key Beep Volume (CONFIG_BEEP_VOLUME) | page |
| Tuning step | none (`df.tuning_step`, not stored as a menu item) | no |
| Linked view | none (config id only) | no |
| Apps shown | none (config id only) | no |
| TX lock (off by default, TX-related) | TX Lock (CONFIG_TX_DISABLE) | page |
| TX range (filters by default, TX-related) | TX Range (CONFIG_PMR171_TX_RANGE) | page |
| Region (TX-related) | Region (CONFIG_PMR171_REGION) | page |
| Clock | none (config id only) | no |
| MODE key, and the Modes list's ticks | MODE Key List (CONFIG_PMR171_MODE_KEYS; the SET row shows its presets, the menu the bits) | page |
| CW keyer | opens the CW keyer panel, not a setting | - |
| Scan range, from, to, on a signal, wait after, time on a signal, stop S-level, priority channel (8) | Scan Range, Scan From Channel, Scan To Channel, Scan On a Signal, Scan Wait After, Scan Time on Signal, Scan Stop Level, Scan Priority Channel (CONFIG_PMR171_SCAN_*) | page |

## Each mode's settings (`firmware/uikeys` panels, the Modes list's rows)

| Mode: setting | Menu label (item) | Web |
|---|---|---|
| CW: speed, keyer | CW Keyer Speed, CW Keyer Mode (MENU_KEYER_SPEED, MENU_KEYER_MODE) | page |
| CW: pitch | CW Side/Offset Freq (MENU_SIDETONE_FREQUENCY) | page |
| CW: break-in | none: stored on the panel only, nothing behind it | no |
| LSB, USB, AM: AGC | AGC WDSP Mode (MENU_AGC_WDSP_MODE) ? | page |
| LSB and USB: compressor | TX Audio Compress (MENU_TX_COMPRESSION_LEVEL) | page |
| LSB, USB, AM, FM: mic gain | Mic Input Gain (MENU_MIC_GAIN) | page |
| FM: squelch | none: rxpanel's RXP_SQL | no |
| FM: deviation, TX tone, RX tone | FM Deviation, FM Sub Tone Gen, FM Sub Tone Det (MENU_FM_*) | page |
| RTTY, PSK31, JS8 | no settings of their own yet (the radio's panel says so) | - |
| FT8: decoding, TX watchdog, station | FT8, FT8 TX WD, FT8 STATION (read only; FT8_STATION sets it) | page |
| FreeDV: submode, squelch level | FreeDV Mode, FreeDV Squelch threshold (MENU_DEBUG_FREEDV_*) ? | page |
| FreeDV: squelch on or off | none: `freedv_conf` through the panel only | no |
| FreeDV: text sent, clip | none: nothing behind them on the radio | no |

## Quick panels (`firmware/uikeys` POP)

Bound to UHSDR through rxpanel, cwpanel or the spectrum: volume, treble, bass, RF gain, AGC, IF gain, squelch, preamp, span, range, waterfall speed, NR strength, NB threshold (13; their menu items, where UHSDR has one, not traced: tree at most, no page). Stored on the panel only, nothing behind them: speaker, line out, attenuator, auto notch, AFC, power, PA range, drive, CTCSS tone and squelch, USB audio format and levels, repeater shift and offset (15): no.

## Menu items no radio page shows (tree only)

PMR-171 Lights and Fan: KEY-LED, LED_BRIGHTNESS, FAN-EN-TEMP, FAN-AUTO, BAND-PULL, VOX_EN, VOX_THRESHOLD, DECODER, GPS, GPS CLOCK, GPS GRID, GPS FIX (info), APRS BEACON, APRS SSID, APRS PATH, APRS SYMBOL. Configuration: TOT-TIMER, RX Filter Model, USB/SDR, RS-232 CAT, Import Channels (action), FM Radio, FM Frequency, FM Seek, FM Volume, FM Preset, FM Save Preset, FM Signal (info). Bluetooth: Module Family (info), BT Volume, BT Mic Level, BT MUSIC Volume. And the rest of UHSDR's menu.

## Counts

The radio's own pages hold 40 settings (SET 21, the modes 16 distinct, FT8 3). Before this job the web app reached the 30 with item ids through the menu tree only, none on a radio page; now all 30 are also on their radio page. 10 have no item id: key labels, tuning step, linked view, apps shown, clock, CW break-in, FM squelch, FreeDV squelch on or off, text sent, clip.

## Giving the rest an id

None is only a table entry and a host test, so none got one here. Each of key labels, linked view, apps shown and clock has a config id (`UA_ID_*`, `EEPROM_PMR171_*`) but no menu item: it takes a `CONFIG_PMR171_*` enum value and a row in `ui_menu_structure.c` (the fork's menu table) plus a case in `UiMenu_UpdateItem` that steps the variable the uiapps glue reads, and a host test that the SET row and the menu agree (range, text). Tuning step takes the same, with the step table of `uikeys` as its list. CW break-in, FM squelch and FreeDV squelch on or off need a value behind them first (cwpanel, rxpanel, `freedv_uhsdr.c`), then the same; text sent and clip have nothing behind them.
