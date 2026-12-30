# 3. Keys and screens

Hold a key for 1 second and it counts as a long press; let go sooner and it is a short press. On the stock firmware a hold takes about 2 seconds.

## The keys

This is the main screen's key table. Other screens use the same keys differently, and each says so on its help line.

| Key | Short press | Hold |
|---|---|---|
| Knob, turn | Tunes. | |
| Knob, press | Next tuning step. | The Apps grid. |
| MENU | The Apps grid. | A list of what every key does, press and hold. Turn to read it, press MENU to close it. |
| Up, down | Tunes. | Ten steps at each repeat while held. |
| Left, right | One tuning step. | Scan. |
| 0-9 | Frequency entry. | Keys 1 to 4: A-CALL sends that slot's stored text. 7: tunes onto the carrier you hear. The other keys do nothing on a hold. <!-- TX --> |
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
| TUNE | The radio's own tuner on or off. | Starts a tune, or recalls the band's stored match; with Hold TUNE on Outside tuner, sends a carrier for an outside tuner ([chapter 5](05-transmitting.md#the-radios-own-tuner)). <!-- TX --> |
| `.` | The DMR screen. DMR is groundwork only. | Nothing. TUNE gives a carrier. |
| Power | Cycles the meter shown, on a channel too. | Powers the radio off. |

Volume 0 mutes the radio, and holding AF brings the last volume back. Keys 1 to 4 held send A-CALL slots 1 to 4; the other four slots are on the A-CALL screen and a USB keyboard. Some holds have not been seen on a radio yet. <!-- TX -->

Key 7 held tunes the dial onto the strongest signal inside the filter, to the hertz, in about a second. It works in AM, in PSK31 and in CW, where it listens only while a dot or dash is heard. If it hears nothing for 5 seconds it leaves the dial alone. Tune close first: it can't see past the filter's edges. Not seen on a radio yet.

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

TAB and ALT+F1 to ALT+F5 are the only keys on it that transmit. ENTER, F9 and the arrows stop a send but start none: CQ in FT8, the SWR sweep, a KEYER clip, the CW beacon and turning on VOX, the APRS beacon, KISS TNC, PTT by USB RTS, RS-232 CAT or USB control's Allow all need the radio's own keys. The keyboard can't say yes to a question that asks for the radio's own ▶, such as a firmware update. The mic's PTT, a program that switches transmit off, a protection trip, the TX timer and pulling the keyboard out all end what TAB started. <!-- TX -->

Built and tested on a computer; no USB keyboard has been tried on a radio yet.

<!-- source: firmware/uikeys/uikeys.c (map_main), docs/stock-firmware.md §1, docs/public/release-notes-test11.md, docs/tester-guide.md -->

## Turning on and off

Hold the power key until the screen comes on; Guohetec's figure is about 3 seconds. To switch off, hold it for 3 seconds. OpenPMR saves your settings as it switches off and comes back where you left it.

## Entering a frequency

Type the frequency in kHz, then press MENU or the knob.

| To get | Type |
|---|---|
| 7.074 MHz | 7074 |
| 14.270 MHz | 14270 |
| 14.0705 MHz | 14070.5 |
| 145.670 MHz | 145670 |

The `.` key puts in the decimal point, for parts of a kHz. You can type up to 8 digits. Hold MENU or the knob to give up. A frequency the radio can't tune says "Out of range for this radio". The stock manual shows another way of typing it (in MHz or Hz), which doesn't work here.

<!-- source: firmware/uikeys/uikeys.c (entry_key, uk_entry_hz) -->

## Typing on the number keys

You can type words on the number keys (the radio's or the hand microphone's) in two places: an A-CALL slot, and a JS8 message ([chapter 7](07-modes-and-apps.md#writing-a-js8-message-on-the-radio)).

| Key | Letters and signs |
|---|---|
| 0 | space, 0 |
| 1 | . , ? / - ' ! : = + @ < > 1 |
| 2 to 9 | ABC2, DEF3, GHI4, JKL5, MNO6, PQRS7, TUV8, WXYZ9 |

MODE switches between three ways of typing:

- ABC: press a key again within a second to step through its letters. Wait, or press ▶, to move on. An A-CALL slot starts this way, which suits call signs.
- T9: press each letter's key once and the radio guesses the word. Turn the knob (or ▲ ▼) for another guess, and ▶ to take it.
- 123: digits.

◀ deletes. To write an A-CALL text, open the A-CALL tile, pick the slot, press ▶, type, and press MENU or the knob to keep it. Hold to leave the slot as it was. A slot holds 32 characters, and a sign the mode can't send is left out.

Channel names, and your call sign and grid in Settings, are picked with the knob instead. A USB keyboard types into all of them except channel names. Tested on a computer; typing on the keys has not been checked on a radio for this manual.

<!-- source: firmware/t9/t9.c, firmware/uiapps/uiapps.c (acall_key), uhsdr/mchf-eclipse/drivers/pmr171/pmr171_acall_glue.c -->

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

## Make and name a channel

1. Set up the VFO as you want the channel: frequency, mode, filter.
2. Hold BAND, turn to My channels and press MENU.
3. Turn to an empty line and press MENU.
4. Give it a name: the knob picks each character, ◀ ▶ move along, and MENU saves. The characters are capitals, digits, space, `-`, `/` and `.`.
5. To change it later, go to the channel and press MENU. The channel programmer has these rows:

| Row | What it sets |
|---|---|
| TX tone, RX tone | CTCSS tones for FM |
| DCS | A DCS code, kept with the channel. OpenPMR doesn't send or check it |
| Offset | How far the transmit frequency is from the receive one: 0, or plus or minus 100, 500, 600 kHz, 1, 1.6, 5 or 7.6 MHz |
| Power | The channel's own power |
| Skip | Leaves the channel out of a scan |
| TX | Off refuses every key-up on this channel |
| Name | As above |
| Clear, Save over | Empties the channel, or writes the VFO over it |

A channel copied from the stock radio may show as DMR. OpenPMR can't receive or send DMR voice.

The app's Channels page does all of this on a bigger screen, and can fill empty places from the lists for your region ([chapter 8](08-the-app.md#channels-by-region)).

<!-- source: firmware/chanui/chanui.c, firmware/chanui/chanui.h -->

## Levels saved with a channel

Every save from the VFO also keeps the levels in use: volume, handset volume, squelch, RF gain, preamp, AGC mode and threshold, bass, treble, mic gain and the mic key's compressor. Turn on Settings › Receive › Channel levels, and a channel comes up with the levels saved with it. The VFO keeps its own: they come back when you leave the channel, when you go to a channel saved without any, and when you turn the setting off. It is off to start with, and channels then use the levels in use. <!-- TX -->

- A level you change on such a channel lasts until you leave it. To keep it, save the channel again.
- Channels imported from the stock firmware, written by a CAT program or the app at a new frequency, or saved by an earlier version have no levels of their own until you save them on the radio.
- A settings backup made in the app holds the VFO's levels, not the channel's, and one put back sets the VFO's: the app turns Channel levels off for a moment, so you may hear the volume change.
- Mute stays on when you go to such a channel or leave it, and a channel saved while muted keeps the volume from before the mute.
- Transmit power is not one of these levels: it is the channel's own Power row, as before. The volume limit in Settings › Sound still holds.
- A scan listens with the levels in use, and takes a channel's own when it stops there.

On the stock firmware this switch is called "Factory Reset", and it resets nothing. Built and tested on a computer, not yet seen on a radio.

## If you know the stock keys

Most keys do what they did. These don't:

| Key | On the stock radio | On OpenPMR |
|---|---|---|
| MENU | press to confirm, hold for the apps | press for the Apps grid, hold for the key list |
| AF, held | channel mode | mute. Channel mode is BAND held |
| BAND, held | CW settings | channel mode. CW settings are in the MODE list: CW, then ▶ |
| MODE, held | USB or LSB, FM width | the mode's own settings. LSB and USB are both in the MODE list |
| PA, held | jumps between the 5 W and 20 W ranges | TX lock on or off. <!-- TX --> |
| DSP, held | NR and NB off | noise reduction and the notches off |
| `.`, held | 5 W carrier | nothing. For a tune carrier see [chapter 5](05-transmitting.md#an-outside-automatic-tuner). <!-- TX --> |

<!-- source: docs/stock-firmware.md §1, firmware/uikeys/uikeys.c (map_main) -->

## Getting the most from receive

1. Pick the band, the mode and the frequency. Set the volume with AF.
2. RF opens RF gain, IF gain, AGC, squelch and preamp. Turn the gains up for weak signals and down when strong ones distort or the noise is loud. More gain brings more noise with it. Guohetec advises keeping RF gain at 50 or less.
3. BW narrows the filter to shut out neighbours. Press it, then turn the knob.
4. NR turns noise reduction on. DSP has its strength, the noise blanker and the notches. The spectral type weakens steady tones as much as noise, so it is for voice, not CW. The CW, RTTY, PSK, FT8, JS8, NAVTEX and DSC decoders listen ahead of it and of the blanker, so you can leave either on.
5. Hold BW to set how much spectrum you see.

The S-meter isn't checked against a known signal.

<!-- source: docs/stock-firmware.md §3, chapter 4 -->

## The panels

A panel is a short list of settings a key opens. Turn the knob to pick a row. Press the knob or MENU to change it: the value shows between < and >, and turning changes it. Press again to go back to picking rows. ▲ ▼ also pick a row and ◀ ▶ also change the value. Hold the knob or MENU to go back a page: to the Modes list for a panel opened from there, else to the main screen. The panel's own key also closes it.

| Panel | Opened by | Rows |
|---|---|---|
| Audio | AF | Volume (0-30), Line out, Treble, Bass |
| RF and IF | RF | RF gain, AGC (I to V, off), IF gain, Squelch (the mode's own), Preamp A/B |
| Spectrum | BW hold | Span (48 to 1.5 kHz), Range (5 dB/div to 3 S/div), Waterfall speed. A change of Span or Range redraws the spectrum, then the panel over it. |
| DSP | DSP | NR, NR type (spectral or LMS), NR strength, NB, NB threshold, Auto notch, Manual notch, Notch, Notch width, TONE |
| Power | PA | Power (0.1-20 W, a new radio starts at 5 W; a step, 1-30, on a band with no power table or with Power set by on Steps; 26-30 show red), Watt protection (1-50 W, default 20), TX range, Tune power, SWR trip, TX timer, PA temp limit, PA throttle from, Antenna tuner, Auto tune at SWR, Tuner accepts SWR. The last seven are the same settings as in Settings, not copies. |
| CTCSS | SPLIT hold | TX tone, RX tone, Tone burst (off, 1750 Hz, 2135 Hz), Burst length (500 to 3000 ms) |
| USB audio | RF hold | Format (receive audio, or I/Q for SDR), Line in gain |
| RIT and XIT | R/X hold | RIT and XIT, plus or minus 1200 Hz in 20 Hz steps |
| CW keyer | Modes list, CW, ▶ | Speed (5-48 wpm), Keyer (iambic, reversed, straight), Pitch, Break-in |

Each mode also has its own panel from MODE hold: SSB (AGC, Compressor, Mic gain), AM (AGC, Mic gain), FM (Squelch, Deviation, TX and RX tone, Mic gain), DIGI (Sideband, AGC). The RTTY, PSK31, FT8, JS8 and WSPR panels have no settings of their own yet.

On the JS8 screen a knob press writes a message and MENU opens ready answers ([chapter 7](07-modes-and-apps.md)). Hold MENU for the apps, as before. <!-- TX -->

XIT moves the transmit frequency only, and every TX rule checks the moved frequency. <!-- TX -->

The USB audio panel is built, not tested with a PC. Format is Settings' USB to the PC: receive audio, or I/Q for SDR programs. Line in gain is Settings' Line in gain, the line in jack's level. With USB audio as the TX source, the computer's level sets TX and the row keeps its value.

<!-- source: firmware/uikeys/uikeys.c (panels), docs/public/release-notes-test11.md, README.md -->

## The main screen

The main screen has:

- The spectrum and waterfall. The filter's passband shows on the scope.
- VFO A and B, the mode, the S-meter, and one meter on the right of the VFO line, chosen by the Power key: S units, dBm or supply volts.
- While you transmit, a red power bar (0 to 25 W) and the watts and SWR, as in "16.2 W SWR 1.3". "SWR --" means there was too little power to read one. <!-- TX -->
- The battery voltage, coloured by level, and the clock (seconds if you've turned them on, in Settings › Position and time).
- The T icon for the radio's own tuner: grey when off, white when on, green when matched, grey again when a tune failed. <!-- TX -->
- A TX mark, and the reason, when a key-up is refused ([chapter 6](06-protections.md)). <!-- TX -->

The screen layout is a setting: 1/3, 2/5 (default), 1/2, waterfall only or spectrum only.

<!-- source: firmware/mainview/mainview.h, docs/tester-guide.md, docs/settings-app.md §1 -->

## The Apps grid

Press MENU or hold the knob on the main screen. A grid of tiles, four across, opens. Turn the knob to pick, press to open, press 1 to 9 to open that tile, hold MENU to go back. A second page follows the last tile. The tiles, in the order of the numbers: DMR, A-CALL, GPS, HFSS, MUSIC, VSWR, APRS, Settings (press 8), ABOUT, then LINKS, FT8, TEXT, KEYS, RADIO and KEYER. The Apps shown setting can put the ones you use first.

| Tile | What it does |
|---|---|
| Settings | Every setting ([chapter 4](04-settings.md)) |
| A-CALL | Sends a stored text in CW, RTTY, PSK31 or Hellschreiber from 8 slots. On this screen, keys 1 to 8 each send their slot. The slots start empty. <!-- TX --> |
| APRS | Stations heard, newest first, with distance and direction once the GPS has a fix. Receive only. |
| FT8 | The FT8 screen. BAND tunes to the band's FT8 frequency; MENU calls CQ. <!-- TX --> |
| TEXT | The CW, RTTY and PSK31 text screen |
| VSWR | The SWR sweep across the band <!-- TX --> |
| GPS | Grid square, position, speed, heading, height, satellites, sunrise and sunset, and a compass. Without a GPS module it says "No GPS data". |
| RADIO | The broadcast FM receiver: the knob steps 100 kHz, seek, volume, 10 presets, no RDS. Hold a key to store a preset. Its sound goes to the speaker and the headphones only: over USB and in the app you still hear the main receiver. |
| MUSIC | Plays Bluetooth music and ends when you key up <!-- TX --> |
| KEYER | A voice keyer. It records received audio into a clip and plays it back. Sending a clip refuses until recording from the mic exists. <!-- TX --> |
| HFSS | Frequency hopping. The knob's press turns it on or off. Keyed hopping with no key in the slot stays off and says why. |
| KEYS | Crypt keys: four slots, net name and id |
| LINKS | USB, Bluetooth and LAN, and who is in control |
| DMR | Digital voice on DMR, not built yet |
| ABOUT | Version, build, board, serial number, calibration source, the day of the first transmission and licence. The day is taken once, at the first key-up on this firmware, from the radio's clock; if the clock wasn't set it says so instead of a day. The board line shows the model and board variant, such as "PMR-171, board variant A 2", or "not known: receive only". |

Not all of these have been seen on a radio.

<!-- source: firmware/uiapps/uiapps.c, docs/tester-guide.md, docs/screen-plan.md -->
