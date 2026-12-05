# Screen plan: 320x240, no touch

Written 29 Nov 2026 (coverage-design). The views our firmware draws on the ST7789V panel (320x240 landscape, RGB565, no touch fitted), with their pixel rows, what each shows, and the keys and encoder each uses. Keys are named as the stock's are (`docs/stock-firmware.md` §1): Power, BAND, SPLIT, AF, RF, R/X, MODE, TUNE, A/B, BW, NR, DSP, PA, `.`, the D-pad (up, down, left, right), MENU, 0-9, and the encoder (turn, short press, long press). Short and long presses are the stock's (about 0.5 s and 2 s). Rows are inclusive; text rows are 12 px (UHSDR's small font, 8 px wide: 40 characters a line), the big digits 16x24.

## Common frame
- Rows 0-15, status strip: mode, VFO A or B, filter width, AGC, NR and NB, RIT or XIT, PA level H or L, tuner, battery volts, link icons (USB, Bluetooth, LAN, GPS), clock. The same on every view.
- Rows 228-239, key labels: what four keys or the encoder do on this view. Hidden 5 s after the last press; the view above grows into the space.
- Every view: MENU long or the encoder long goes back one level (the stock's "application menu / back"); Power short cycles the SWR, ALC and mic meters as the stock does.

## 1. Main
| rows | shows |
|---|---|
| 0-15 | status strip |
| 16-39 | main frequency (16x24 digits, left) and the S-meter bar (power and SWR when sending), right |
| 40-51 | VFO B or the split frequency, tuning step, the meter in numbers |
| 52-111 | spectrum, 60 px, with the passband marked |
| 112-227 | waterfall, 116 px |
| 228-239 | key labels |
- Encoder turn tunes, faster when turned fast; the marker moves on the waterfall with it. Encoder short press: next tuning step. D-pad up and down: the stock's fast step; left and right: snap to the nearest decoded signal (when a decoder is on).
- The stock's keys keep their jobs: BAND, MODE, BW (long: span, reference level, rate), AF, RF, NR (long: spectrum, waterfall, both or neither), and the rest of §1's table.
- Split slider: BW held while the encoder turns moves the spectrum and waterfall boundary in 8 px steps (Malahit's "pan percent"). To check: our key driver reports a held key while the encoder turns.

## 2. Decoder text (CW, RTTY, PSK, Hellschreiber, NavTex, DSC)
| rows | shows |
|---|---|
| 16-39 | frequency and meter, as main |
| 40-79 | waterfall, 40 px, with the decoder's marker |
| 80-91 | the decoder's state: WPM or baud, SNR, AFC, squelch |
| 92-227 | 11 lines of text, newest at the bottom; Hellschreiber draws its columns here instead |
- Encoder turn scrolls back; short press marks a callsign in the line under the cursor for a reply or the log. 1-4 long sends auto-call text 1-4, as the stock (RTTY 1-5). MENU short opens a send line (multi-tap on 2-9 as the stock, MODE deletes, or the USB keyboard). Left and right nudge the AFC.

## 3. FT8 (FT4 and JS8 use the same view)
| rows | shows |
|---|---|
| 0-15 | status strip, with a bar for the 15 s slot (7.5 s for FT4) |
| 16-39 | frequency, TX or RX, even or odd slot |
| 40-71 | waterfall over 3 kHz, 32 px (about 9.4 Hz a pixel, so a signal is 5 px wide) |
| 72-83 | column heads |
| 84-215 | left, 26 characters: dB, offset and message of each decode, 11 lines; right, 14 characters: the QSO in progress, step by step |
| 216-227 | the message we send next |
- Encoder turns through the decodes; short press answers the one picked; MENU short calls CQ; A/B swaps even and odd; 0 short stops sending at once; left and right change the sort (new, distance, SNR); BAND gives the band list with each band's FT8 frequency. A logged QSO goes to the logbook.

## 3a. Modes list (as built)
- MODE pressed opens it over the current view, and MODE again closes it with no change; it lists every mode. MODE held opens the settings page of the mode in use instead. There is no double press and no sideband hold on MODE.
- A popup box at x 24-296 (272 px wide), from y 56 (under the frequency) down to the key bar: an 18 px head, one 14 px row a mode, at most 10 rows shown, 4 px below. A longer list scrolls a row at a time. Amber frame; the head says "Modes" left and "MODE ticks" right.
- Each row: the mode's name, then "on MODE" for a ticked mode or "off"; the current mode adds "now". The picked row is highlighted.
- Knob moves; MENU picks the mode and closes the list; ▶ opens the picked mode's settings; MODE closes it. The key line reads "knob move, ▶ settings, MENU pick".
- Drawn by `pop_frame`, `pop_row`, `mode_row`, `draw_list` in `pmr171_uikeys_glue.c`; the mockup's `popup` with id `modes` is the same; panelsim scene `modes`.

## 4. App launcher (in place of the stock's app list)
- Rows 16-207: a 4x3 grid of tiles, 80x64 px each; rows 208-227: the picked app's name and one line on what it does.
- Encoder or D-pad moves; short press opens; long press goes back; 1-9 open tile 1-9 (the stock numbers its list). Past the last tile, a second page. Apps not wanted are hidden in SET.

## 4a. Settings
- The owner on UHSDR's menu (5 Dec 2026): "it needs a ton of work... It doesn't exist unless you know about it. And it includes a ton of stuff we don't need". So every setting lives in our own screens, opened from a Settings tile in the Apps grid, grouped, with only the settings this radio uses; the companion app shows the same list. UHSDR's menu goes once nothing needs it; until then hold MENU, then 0, opens it.
- Settings and Configuration in one Settings app that takes the whole screen, clear and easy to move around in (the owner, 5 Dec 2026: "It should take over the whole screen. And should be clear, and easily navicatable").

## 5. Links and pairing
- Rows 16-79 USB (serial and audio state, the web app's version when one is connected); 80-143 Bluetooth (the module's name, the phone paired, SPP or BLE, link rate); 144-207 LAN (link, the radio's address, the page to open: `http://` and the address). Rows 208-227: who has control (one controller at a time, any number listening) and, while pairing, a six-digit code in 16x24 digits.
- Encoder picks a link; short press shows its details; MENU short accepts a pairing; `.` short drops the controller. A network client's first key-up asks on this screen first.

## 6. SWR sweep (the stock's VSWR app, improved)
- Rows 16-39: the lowest SWR, its frequency, the 2:1 bandwidth, in numbers. Rows 40-215: the plot across the full 320 px (the band's edges, SWR 1 to 5), lowest point marked. Rows 216-227: the marker's frequency and SWR.
- The stock's items stay: BAND, Marker, START. Encoder moves the marker; MENU short starts a sweep (at low power, inside the TX bound, only on that press); 1-4 long saves to slot 1-4, 1-4 short draws that slot over the plot to compare.

## 7. Sleep
- Backlight dimmed, everything black but: rows 80-127 the frequency in 32x48 digits (the 16x24 font doubled: 10 characters fill 320 px), rows 140-163 the clock, rows 176-183 a thin S-meter bar. The first press of any key or turn of the encoder only wakes the screen.

## 8. The stock's apps, in the common frame (rows 16-227 for the body)
- A-CALL: the preset texts, 11 lines; encoder picks, short press sends, long press edits. DIR: grid locator, position, speed, heading, height, a 120 px compass rose, sun times. NETWORK: view 5. FHSS: hop set, key id, sync state, time source. MESSAGE (the stock's opens nothing): one inbox for APRS and JS8 messages. MUSIC: files on a USB stick, or Bluetooth. VSWR: view 6. APRS: stations (call, distance, bearing, age) and messages, beacon state. RADIO: broadcast FM presets and RDS. SET: the settings list, 11 lines, encoder and MENU as the stock. ABOUT: version and where its source is. DMR: as the stock, behind the module check.
- Text entry anywhere: the stock's multi-tap on 2-9, plus a letter wheel on the encoder; the phone's keyboard when linked.

## When a phone or laptop is linked
- A setting, "second display when linked", off by default. On: the phone or laptop draws the spectrum and waterfall (large, tap to tune), and the radio stops drawing them, which frees the panel's bus and CPU for the decoders (not measured).
- The radio's view then: rows 16-87 the frequency in 32x48 digits; rows 88-135 the S-meter, or power and SWR when sending, as 48 px bars; rows 136-207 six lines of the decoder's text or the FT8 QSO; rows 208-227 the link and who has control.
- The keys and encoder keep working on the radio, and the phone follows; a laptop adds the decode lists, the logbook and a keyboard.

## What UHSDR's layout code gives
- The fork's `drivers/ui/lcd/ui_lcd_layouts.c` has a 320x240 layout (and a 480x320 one): S-meter at x 116, y 0, 200x58; frequency at x 116, y 100 in 16x24 digits, the second frequency 20 px above; mode at y 80 and the power box 16 px above it; the left boxes from y 130 in 28 px rows; the digital mode at y 191; encoder labels at y 16; the clock at (0, 79); one decoder text line at (5, 92), 44 characters; CW WPM at (0, 108); FreeDV SNR and BER at (5, 116) and (5, 104). The spectrum and waterfall boxes come from `sd.Slayout` (rows to check). Its touch areas don't apply.
- So the main view and a one-line decoder exist; views 2-8 and the linked view are new code on UHSDR's LCD layer (fonts, rectangles, lines, bulk pixel blocks), with a layout table of ours per view keyed by the model id, as the receive filters are.

## What panelsim renders, and what it needs
- Now (`tools/panelsim/README.md`): `boot`, `test` and UHSDR's real main screen (`main`, `lsb`, `battery`) under qemu. That is UHSDR's main view, not view 1 above.
- For the rest: a scene per view in `sim_main.c` and `MAIN_SCENES` with `area` lines; data set by hand per scene (decoder text, FT8 decodes, link state, sweep points, a GPS fix); a scripted list of key presses and encoder turns in place of today's stubs, so a scene can move between views; the doubled font for views 7 and the linked view.

## Owner's answers on text size and the main screen (2 Dec 2026)

- The mode screens keep the mockup's top strip (mode, width, time and the rest) at the larger text size (the owner, 2 Dec 2026, about 06:15-06:40 UTC, on image U).
- The frequency stays its size and the rest of the text grows to the mockup's ratio. The top area may grow past 25% of the screen so the text is readable. No line under the top area (the owner, 2 Dec 2026, about 03:34-03:52 UTC).
- No break between the spectrum and the waterfall, as in the mockup, and no orange line above the spectrum (the owner, 2 Dec 2026, about 04:05 UTC).
