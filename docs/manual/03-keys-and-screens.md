# 3. Keys and screens

A short press is about 0.5 s. A hold is about 2 s on the stock radio. OpenPMR's key table acts on a long press the same way.

## The keys

This is the main screen's key table. Other screens use the same keys differently, and each says so on its help line.

| Key | Short press | Hold |
|---|---|---|
| Knob, turn | Tunes. | |
| Knob, press | Next tuning step. | The Apps grid. |
| MENU | The Apps grid. | A list of what every key does, press and hold. Turn to read it, press MENU to close it. |
| Up, down | Tunes. | Ten steps at each repeat while held. |
| Left, right | One tuning step. | Scan. |
| 0-9 | Frequency entry. | Keys 1 to 4: A-CALL sends that slot's stored text. The other keys do nothing on a hold. <!-- TX --> |
| MODE | The Modes list. | The mode's own settings. |
| BAND | The band list. | Channel mode. |
| BW | Opens the filter width for the knob. Each press steps through every width the mode allows, then Custom, then back to the narrowest. | The Spectrum panel. |
| A/B | Swaps VFO A and B. | Copies A to B. Refused while keyed or tuning. |
| SPLIT | Split on or off. | The CTCSS panel. |
| AF | The Audio panel. | Mute. |
| RF | The RF and IF panel. | The USB audio panel. |
| R/X | Steps off, RIT, XIT, off. | The RIT and XIT panel. |
| NR | Noise reduction. | The display choice. |
| DSP | The DSP panel. | Noise reduction and the notches off. Hold again to turn them back on as they were. |
| PA | The Power panel. | TX lock on or off. <!-- TX --> |
| PTT | Transmits while you hold it, as the mic's PTT does. Over anything the radio sends by itself it stops the send instead: see [chapter 5](05-transmitting.md). <!-- TX --> | |
| TUNE | The radio's own tuner on or off. | Starts a tune, or recalls the band's stored match (from test.13; it hasn't matched an antenna on a radio yet): see [chapter 5](05-transmitting.md). <!-- TX --> |
| `.` | The DMR screen. DMR is groundwork only. | Nothing. TUNE gives a carrier. |
| Power | Cycles the meter shown, on a channel too. | Powers the radio off. |

Gap: the sources say AF hold and NR hold act, but not exactly what they do. Volume 0 mutes the radio, and holding AF brings the last volume back (test.11 release notes). The NR hold's choices aren't listed. Check both on the radio.

Gap: the keypad's long press for A-CALL is key-dependent: the stock uses keys 1 to 4 (RTTY 1 to 5), and the app's A-CALL has 8 slots. Which keys hold which slot is not in the sources.

State of the keys: works, seen on a radio: the short presses of R/X and SPLIT and their panels, the band list recalling a band's memory, a frequency jump keeping the mode, and the dial kept through a restart. Built, not seen on a radio: the rest of the key table, including the holds, BW stepping through every width, volume 0 muting with AF hold bringing it back, and the PA key's panel. The holds that transmit (PTT, TUNE, 1 to 4 for A-CALL) are covered in [chapter 5](05-transmitting.md). <!-- TX -->

A USB keyboard on the radio's USB-A port has the stock firmware's keys:

| Key | What it does |
|---|---|
| F1, F2, F3 | PA, BAND, BW, as a short press of the front key. |
| F4, F5 | The RF and IF panel, at RF gain (F4) or at IF gain (F5). |
| F6 | MODE. |
| F7 | The Spectrum panel, as holding BW. |
| F8 | AF. |
| F9 or ENTER | MENU, pressed: the Apps grid on the main screen. Where you type text or a frequency, it is the OK. |
| F10 | MENU, held: the list of what every key does, on the main screen. |
| Arrows | The front panel's arrows, held ones too. |
| TAB | In RTTY, PSK and CW: starts sending what you type. Press it again to stop: text not yet sent is dropped. If sending ended by itself less than a second before you press it, it starts nothing and the screen says "TAB: sending had just ended": press it again after that second to start. Pressed while you hold the PTT, it ends as you let the PTT go. In CW it needs a keyer type other than straight key. <!-- TX --> |
| ALT+F1 to ALT+F5 | A-CALL sends that slot's stored text. In channel mode and during a scan they do nothing. <!-- TX --> |
| ESC | Clears the text you typed and stops a send. <!-- TX --> |
| Letters, digits, BACKSPACE | The text to send, or the entry that is open: the typed frequency, a text row in Settings, an A-CALL text, a JS8 message, the Keys screen. A channel's name still takes the knob and arrows only. |

TAB and ALT+F1 to ALT+F5 are the only keys on it that transmit. ENTER, F9 and the arrows stop a send but start none: calling CQ in FT8, the SWR sweep, a KEYER clip and the CW beacon need the radio's own keys, and so does turning on VOX, the APRS beacon, KISS TNC, PTT by USB RTS, RS-232 CAT, or Allow under USB control. The screen says so. What you type in CW waits for TAB. A question that asks for the radio's own ▶, such as a firmware update, an app that asks for control or Reset store, takes no yes from it; its left arrow still says no. While a question covers the screen, TAB starts nothing and letters are not kept. Any key on it cancels the 5-second notice before an update an app started, as any of the radio's keys does. No key on it answers the question about the radio's model at start-up. A key already down when you plug the keyboard in, or switch the radio on, does nothing until you let it go and press it again, except that ESC stops a send, and neither does one pressed in the first half second. Pulling the keyboard out ends what TAB started and drops what you typed and didn't send. The mic's PTT, a program that switches transmit off, a protection trip and the TX timer end it too. <!-- TX -->

State: built and tested on a computer. No USB keyboard has been tried on a radio with OpenPMR yet.

<!-- source: firmware/uikeys/uikeys.c (map_main), docs/stock-firmware.md §1, docs/public/release-notes-test11.md, docs/tester-guide.md -->

## Channel mode and the channel programmer

Hold BAND to open Channels, a page of lists; a list, a panel or a decoder's screen that is open closes first. In the Apps grid and its screens, hold MENU to leave them first. My channels, the first line, holds your own 1000. Under it are the built-in lists: first those of the Region set in Settings, then the rest under headings.

1. Turn the knob to a list. ▶ goes to the next heading.
2. Press MENU to open it.
3. Turn the knob to a channel, or type its number, and press MENU to go to it. In a list where a number comes more than once, typing it finds the first.

That is channel mode, where the knob picks another channel of the same list. Hold BAND there to open its list again. ◀ in a list goes back to the page of lists, and there it closes the page. Press A/B to go back to the VFO from anywhere in channel mode.

To save the VFO: hold BAND, press MENU on My channels, then MENU on an empty line.

On one of your own channels, press MENU to open the channel programmer, and turn the knob to a row to change it. Your channels also show in the app's channel table.

A built-in channel can't be changed. Press ▶ on it, in the list or in channel mode, to copy it to the first empty place in My channels, where you can edit it. The radio says where it went ("Copied to CH035"), where it is if you have it already, or "My channels is full".

The marks at the end of a line are explained at the top of the list. S: the channel has two frequencies. K: data, nothing to hear by ear. ?: only one source gives it, and not a regulator. The bottom line names the country where a channel is not used in all of the list's places. [All the lists and their sources](../world-channels.md).

If you switch the radio off on a channel, it starts on that channel again. If the channel was cleared or changed meanwhile, it starts on the VFO.

The line over the spectrum gives the channel's number and name. The key line at the bottom stays up in channel mode and says what each key does there:

| Where | Keys |
|---|---|
| On a built-in channel | Knob: another channel of its list. ▶: copy it to My channels. Hold BAND: its list. MENU says how to edit it. Hold ◀ or ▶: scan down or up through its list only. |
| On your own channel | Knob: another channel. ◀ or ▶: save the VFO to a channel. Hold ◀ or ▶: scan down or up. MENU: the channel programmer. |
| Clear or Save over | MENU: yes. ◀: no. The knob and the arrows up and down do nothing. |
| Saving | Knob: which channel. A channel in use is named: "Replace CH001 SIMPLEX?". MENU: save here, then the name. ◀: back. |
| The name | Knob: the letter. ◀ ▶: move. MENU: save. |
| Scanning | ◀: scan down. ▶: scan up. Any other key stops. |

A scan of a built-in list passes over its data channels (K in the list), such as marine 70. If all of them are data channels, it says "No channels to scan". The app's Scan does the same when the radio is on a built-in channel. Your priority channel is still checked: it is always one of your own channels. A scan that starts from the VFO goes by Settings › Scan › Range, over the band or your own channels.

The TX row is on or off. It is on for every channel unless you turn it off: old channels, new channels and any channel saved from the VFO all start with TX on. With TX off, the channel line shows " TXOFF", and every key-up on that channel is refused: PTT, the mic, CAT and the app's PTT, and TUNE. The screen shows "TX off: set off for channel", and the radio's links report it as refusal 64. The app's PTT gets it in the answer, before anything keys. The tuner's own refusal on that channel (TUNE, or the automatic trigger) shows the same text. In the app's channel table the row is the "TX off" box.

TX off holds while the radio is on that channel. It lifts when you turn the row back on, when you pick another channel, and when you leave channel mode with A/B for the VFO. A frequency set that moves the radio off the channel's frequency also lifts it, because that set takes the radio out of channel mode to the VFO: CAT and Hamlib, the app's link, the knob, a band key or the keypad. A set to the frequency the radio is already on lifts nothing. TX off is a setting you pick: TX lock, the TX range and the protections are separate and unchanged. <!-- TX -->

State: built and tested on the host only, not yet seen on a radio. Not known: whether a key-up from DMR is refused (it has no key-up yet), and whether the screen shows the tuner's refusal text twice.

## The panels

A panel is a short list of settings a key opens. Turn the knob to pick a row. Press the knob or MENU to change it: the value shows between < and >, and turning changes it. Press again to go back to picking rows. ▲ ▼ also pick a row and ◀ ▶ also change the value. Hold the knob or MENU to go back a page: to the Modes list for a panel opened from there, else to the main screen. The panel's own key also closes it.

| Panel | Opened by | Rows |
|---|---|---|
| Audio | AF | Volume (0-30), Line out, Treble, Bass |
| RF and IF | RF | RF gain, AGC (I to V, off), IF gain, Squelch, Preamp A/B |
| Spectrum | BW hold | Span (48 to 1.5 kHz), Range (5 dB/div to 3 S/div), Waterfall speed. A change of Span or Range redraws the spectrum, then the panel over it. |
| DSP | DSP | NR, NR type (spectral or LMS), NR strength, NB, NB threshold, Auto notch, Manual notch, Notch, Notch width, TONE |
| Power | PA | Power (0.1-20 W, a new radio starts at 5 W; a step, 1-30, on a band with no power table or with Power set by on Steps; 26-30 show red), Watt protection (1-50 W, default 20), TX range, Tune power, SWR trip, TX timer, PA temp limit, Antenna tuner, Auto tune at SWR, Tuner accepts SWR. The last six are the same settings as in Settings, not copies. |
| CTCSS | SPLIT hold | TX tone, RX tone, Tone burst (off, 1750 Hz, 2135 Hz) |
| USB audio | RF hold | Format (receive audio, or I/Q for SDR), Line in gain |
| RIT and XIT | R/X hold | RIT and XIT, plus or minus 1200 Hz in 20 Hz steps |
| CW keyer | Modes list, CW, ▶ | Speed (5-48 wpm), Keyer (iambic, reversed, straight), Pitch, Break-in |

Each mode also has its own panel from MODE hold: SSB (AGC, Compressor, Mic gain), AM (AGC, Mic gain), FM (Squelch, Deviation, TX and RX tone, Mic gain), FreeDV (Submode, Squelch), DIGI (Sideband, AGC). The RTTY, PSK31, FT8, JS8 and WSPR panels have no settings of their own yet.

On the JS8 screen a knob press writes a message and MENU opens ready answers ([chapter 7](07-modes-and-apps.md)). Hold MENU for the apps, as before. <!-- TX -->

XIT moves the transmit frequency only, and every TX rule checks the moved frequency. <!-- TX -->

The USB audio panel is built, not tested with a PC. Format is Settings' USB to the PC: receive audio, or I/Q for SDR programs. Line in gain is Settings' Line in gain, the line in jack's level. With USB audio as the TX source, the computer's level sets TX and the row keeps its value.

<!-- source: firmware/uikeys/uikeys.c (panels), docs/public/release-notes-test11.md, README.md -->

## The main screen

From the stock firmware's layout, and what OpenPMR adds:

- The spectrum and waterfall, drawn by OpenPMR's own code. The filter's passband shows on the scope.
- VFO A and B, the mode, the S-meter, and the one meter on the VFO line's right, chosen by the Power key: S units, dBm or supply volts.
- A red power bar while you transmit, 0 to 25 W. Its reading comes from a curve measured on one PMR-171, so yours may differ (chapter 5). <!-- TX -->
- The battery voltage, coloured by level. The clock, with seconds if you've turned them on (Settings › Position and time).
- The T icon for the radio's own tuner: grey when off, white when on, green when matched, grey again when a tune failed. <!-- TX -->
- A TX mark, and the reason when a key-up is refused (chapter 6). <!-- TX -->
- The screen layout is a setting: 1/3, 2/5 (default), 1/2, waterfall only, spectrum only.

The screen has a two-part notice, "TX off: hold PA. Muted: hold AF". Whether it fits on the screen hasn't been checked, and when it shows isn't described in the sources for this draft.

Gap: this is not a picture of the screen. The project has no screenshots in the sources for this draft.

State: the screen, the spectrum and the waterfall work (seen on a radio, 1 Dec 2026). The waterfall and scope code is OpenPMR's own and was checked against the old pictures on a computer only. The battery colours, the clock seconds, the red power bar and the T icon are built, not yet seen on a radio.

<!-- source: docs/stock-firmware.md §1, docs/tester-guide.md, docs/settings-app.md §1, docs/public/release-notes-test11.md, README.md -->

## The Apps grid

Press MENU or hold the knob on the main screen. A grid of tiles, four across, opens. Turn the knob to pick, press to open, press 1 to 9 to open that tile, hold MENU to go back. A second page follows the last tile.

The tiles named in this project's notes: Settings (press 8), APRS, HFSS, TEXT, A-CALL, RADIO, MUSIC, ABOUT, GPS and FT8.

- Settings: [chapter 4](04-settings.md).
- APRS: a list of stations heard, newest first, with distance and direction once the GPS has a fix. Receive only. Set Settings › Modes' text decoder to APRS and tune FM to your local APRS frequency.
- HFSS: frequency hopping. The knob's press turns hopping on or off. With no key in the slot it stays off and says why.
- TEXT: opens the last text mode you used (CW, RTTY or PSK31).
- A-CALL: sends a stored text in CW, RTTY, PSK31 or Hellschreiber from 8 slots, typed on the keypad. The slots start empty. <!-- TX -->
- RADIO: the broadcast FM receiver. The knob steps 100 kHz. Seek, volume, 10 presets, no RDS. Hold a key on this screen to store a preset.
- MUSIC: plays Bluetooth music and ends when you key up.
- ABOUT: version, build, board, serial number, calibration source and licence. The board line shows the model and the board variant the radio reads at start-up, such as "PMR-171, board variant A 2", or "not known: receive only" when it can't tell. It shows no hardware version number. The knob picks a line, and a long line scrolls.
- GPS: grid square, position, speed, heading, height, satellites, sunrise and sunset, and a compass. Whether your radio has a GPS or compass module is not known; without one it says "No GPS data".
- FT8: the decoder screen. BAND tunes to the band's FT8 frequency. MENU calls CQ, and it answers by itself too: at most 5 calls, any key stops it, and the screen says why it stopped. <!-- TX -->

Gap: the full list of tiles and their numbers is not in the sources for this draft. The Apps shown setting (all, or used ones first) changes their order.

State: every tile above is built and tested on a computer. None is recorded as seen on a radio, and the GPS app and its compass need a module that this project doesn't know the test radio has. The scope and waterfall tiles' own pictures work (seen on a radio).

New in test.13: the KEYER app, a voice keyer (pull requests #164, #165, #171 and #190). It records received audio into a RAM clip and plays it back. Every clip is received audio for now, so SEND and LOOP refuse until mic recording or an upload exists. <!-- TX -->

<!-- source: docs/tester-guide.md, README.md, docs/screen-plan.md, docs/settings-app.md §1, firmware/uikeys/uikeys.c (the Power panel), commit 1bcffc35 (A/B hold), pull requests #164, #165, #171, #190 -->
