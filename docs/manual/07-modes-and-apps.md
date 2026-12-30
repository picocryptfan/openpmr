# 7. Modes and apps

## Picking a mode

Press MODE for the Modes list: LSB, USB, CW, AM, FM, RTTY, PSK31, FT8, FT4, JS8, WSPR, Olivia, DIGI, NavTex, DSC, Feld Hell, APRS, SSTV, WeFax and other. Picking a mode turns its decoder on and tunes to its usual frequency, by ITU region: FT8 on 7.074 MHz, JS8 on 7.078 MHz, FT8 on 70 cm at 432.174 MHz. A mode with no usual frequency on the band you're on stays where it is and says so. Each mode remembers its last frequency. Hold MODE for the mode's own settings.

<!-- source: firmware/settings/settings.c, docs/tester-guide.md -->

## Sideband

Sideband is your choice in every mode, digital modes too, and each mode starts on the recommended side for the band.

- SSB voice and SSTV: LSB below 10 MHz, USB from 10 MHz up, and USB on 60 m.
- FT8, FT4, JS8, WSPR, Olivia and PSK31: USB on every band. All of these work on LSB too.
- RTTY: LSB from 160 m to 10 m, USB from 6 m up.
- Plain DIGI and the receive-only modes: USB.

In SSB voice, a change of band puts you on the new band's side, whatever you left; a side you pick by hand holds until you change band. A side you pick for a digital mode is kept on every band, through power-off too, unless it is the recommended side on the band where you pick it: that puts the mode back on the recommended side for each band. The digital screens show the side in use after the mode's name, as in `RTTY-L` or `FT8-U`. CW is its own mode with no sideband choice.

<!-- source: docs/tester-guide.md, firmware/settings/settings.c -->

## Every mode

"Heard on the air" says whether a real signal has been received and read on a radio. "Not yet shown" means it has been built and tested on made-up signals on a computer, and no record of a real signal exists yet.

| Mode | Receive | Send | How to start it | Heard on the air |
|---|---|---|---|---|
| FT8 | yes | yes | MODE or the FT8 tile; MENU calls CQ | yes <!-- TX --> |
| FT4 | yes | yes | MODE, as FT8 | yes <!-- TX --> |
| JS8 | yes, all four speeds | yes | MODE; press a message to write one | yes <!-- TX --> |
| WSPR | yes | beacons | MODE; MENU on its page for a beacon ([below](#wspr-beacons)) | yes <!-- TX --> |
| WeFax | yes, pictures | no | MODE; set lines a minute and IOC under Settings › Modes | yes |
| CW | yes, text decoder | yes | MODE; send with a key, the TEXT tile or a keyboard | yes <!-- TX --> |
| RTTY | yes | yes | MODE or the TEXT tile | not yet shown <!-- decoder-proof --> <!-- TX --> |
| PSK31 | yes | yes | MODE or the TEXT tile | yes <!-- TX --> |
| Olivia, Contestia | yes | text from the app | MODE; pick the pair under Settings › Modes | yes, Olivia 8/250; the other pairs not yet <!-- TX --> |
| Hellschreiber | yes | text from the app or A-CALL | MODE › Feld Hell | not yet shown <!-- decoder-proof --> <!-- TX --> |
| NavTex | yes | no | MODE › NavTex | yes |
| DSC | yes | no | MODE › DSC | yes on HF; not yet on VHF |
| SSTV | yes | a picture from the app | MODE; picture armed in the app | yes, Scottie 1; Martin 1, Robot 36 and PD120 not yet <!-- TX --> |
| APRS and packet | yes | beacons, KISS TNC | the APRS tile, or MODE › APRS | not yet shown <!-- decoder-proof --> <!-- TX --> |

Voice has no decoder: SSB, AM, FM, NFM and plain DIGI (for a computer's own programs) are picked from the same list. The broadcast FM receiver is the RADIO app, not a mode. DMR isn't built yet.

Sending: TX lock, the TX range and every protection apply to these as they do to the microphone. FT8, FT4, JS8, WSPR, Olivia, SSTV, Hellschreiber and A-CALL texts are made by the radio, so "TX audio from" can stay on mic. <!-- TX -->

<!-- source: firmware/settings/settings.c, firmware/uiapps/uiapps.c, docs/tester-guide.md, docs/coverage.md -->

## A program on your computer

A logging or digital-mode program can use the radio's USB audio and CAT. It can also key the radio by sound alone, with VOX on and TX audio from USB (in plain DIGI, mic will do too). Make another device the computer's default sound output first and give the radio's to your program only, or the computer's own sounds go out on the air too ([how](05-transmitting.md#vox)). If the program keys the radio by CAT or the RTS line, keep VOX off. <!-- TX -->

<!-- source: docs/rigctld.md, docs/tester-guide.md -->

For FT8 with a program such as WSJT-X:

1. Connect the USB-C cable. The radio shows up as a sound card and a serial port.
2. In the program, pick the radio's sound card for input and output, and set CAT as [rigctld.md](../rigctld.md) describes for your program.
3. Set "TX audio from" to USB audio, or use the program's Data mode, which picks the radio's DIGI. <!-- TX -->
4. Key at low power first and check the SWR. <!-- TX -->

Wireless FT8 from a phone over Bluetooth, which the stock radio offers, isn't built.

## Notes on the modes

- FT8 and FT4: decoding, free text, directed CQs, compound calls and the CQ call. The list comes in two parts, the strongest first in time for a reply, then the weaker ones up to about 5 seconds into the next slot.
- JS8: the radio hears Normal, Fast, Turbo and Slow at once, and each row starts with its speed's letter: N, F, T or S. To hear one speed alone, turn off Settings › Modes, All JS8 speeds. It sends only on the speed you picked. A word outside the radio's list shows as "?" there, and the app shows it. Accented letters are sent and passed to the app correctly; the radio shows them as "?".
- RTTY and PSK: RTTY is 45.45 baud with a 170 Hz shift, and PSK is PSK31. Neither has a setting for another speed yet. RTTY prints only while it hears a station, so a lone letter on a weak signal may not show.
- Hellschreiber: capitals, 2.5 characters a second, 255 characters at most. That is 1 minute 45 seconds, longer than the TX timer's default, so raise the timer first. The tone is at 1000 Hz of audio on USB and 2000 Hz on LSB. <!-- TX -->
- APRS: the APRS tile receives only. Mic-E, object, item and weather positions show as "no position". KISS TNC stays on over a restart, so a program left running on the computer can key the radio with its next packet. <!-- TX -->
- FreeDV: not on the radio. To use it, run FreeDV on a computer with the radio's USB audio. Test releases up to test.16 had its older 1600 and 700D modes; a radio left in one of them starts in plain USB or LSB after the update. <!-- TX -->

<!-- source: CHANGELOG.md, docs/known-issues.md -->

## Station aids

Scanning, the SWR sweep, GPS time and grid squares, satellite tracking with Doppler (the app sends the list), logging and ADIF, and channel backup and restore are built, not yet seen on a radio. The stock's encryption and frequency hopping are kept (Settings › Crypt and hopping, and the HFSS tile). Transmitting while hopping is refused. <!-- TX -->

The scope and waterfall are OpenPMR's own. Some frequencies show birdies, and the waterfall shows marks while you tune.

<!-- source: README.md, docs/tester-guide.md -->

## CW: set-up and automatic calls

1. Plug the key or paddle into the 3.5 mm jack on the back ([chapter 11](11-sockets-power-battery.md#on-the-back)).
2. Pick CW with MODE.
3. In the Modes list, press ▶ on CW for the keyer: Speed (5 to 48 wpm), Keyer (iambic, reversed, straight), Pitch and Break-in. Set a straight key to straight. <!-- TX -->
4. Settings › Modes has the rest: weight, paddles reversed, TX-to-RX delay (320 ms to start), the decoder and practice.
5. To practise, turn CW practice on: the paddles sound at the pitch you set and every key-up is refused. Turn it off to transmit. The Koch trainer teaches the letters. <!-- TX -->

OpenPMR has no sidetone while it transmits yet.

The decoder prints what it hears on the text screen. To type CW and have the radio send it, use a USB keyboard or the app.

Automatic calls (A-CALL) send stored texts in CW, RTTY, PSK31 or Feld Hell:

1. Open the A-CALL tile, pick a slot and press ▶ to type its text ([typing](03-keys-and-screens.md#typing-on-the-number-keys)).
2. In Settings › A-CALL set the mode, the count (1 to 99) and the delay between calls (1 to 60 s), and switch the slot on.
3. Put the radio in that mode. On the A-CALL screen press 1 to 8, or on the main screen hold 1 to 4. <!-- TX -->
4. PTT stops it. <!-- TX -->

<!-- source: firmware/settings/settings.c, firmware/uiapps/uiapps.c, CHANGELOG.md -->

## Writing a JS8 message on the radio

No phone or laptop needed. Set your call sign first: Settings › Modes, FT8 station. <!-- TX -->

1. Turn the knob to a message on the JS8 screen and press it. The list of who it goes to opens on that station. The knob moves to CQ, HB, @ALLCALL, free text, any station heard, or a group such as @JS8NET. The lit row is who it goes to.
2. Press again to write. Free text goes to no one in particular, so the radio puts "DE" and your call sign in front unless it is in the text already. Number keys type words by T9, 0 is a space, and a held number is the digit. The knob picks another word on the same keys and ▶ takes it. ◀ deletes, held ◀ clears. The dot key puts in the last call sign heard.
3. If T9 doesn't have a word it says "No word: MODE for letters". The radio won't send a bracketed guess: press MODE and type the word in letters, or ▶ to keep the guess.
4. The bottom line counts the frames, seconds on the air and characters left. The top line shows the audio offset, as in "A/B 1500 Hz". The radio picks a clear one. Press A/B to set your own (knob 10 Hz, ◀ ▶ 50 Hz, MENU for a clear one). It turns amber when someone was heard there.
5. Press the knob to send. It goes out in the next slot. MENU, PTT or any key stops it (turning the knob doesn't). When you answer a station heard on another speed, the screen says so, as in "Heard Fast, goes Normal". <!-- TX -->

For a short answer, pick the station's message and press MENU: SNR, HEARING, INFO, GRID, 73, AGN? and the eight A-CALL texts. INFO sends "PMR-171 OPENPMR" until you write your own in Settings › Modes, JS8 INFO text. The automatic reply to INFO? sends your text and doesn't answer while you have none. CQ and HB go out once each time you press, never by themselves. A report outside -30 to +31 is refused. Automatic replies go only to calls heard on your speed, and stop when a protection or refusal cuts one. <!-- TX -->

<!-- source: firmware/js8/js8_compose.c, uhsdr/mchf-eclipse/drivers/pmr171/pmr171_js8_ui.c, CHANGELOG.md -->

## WSPR beacons

A beacon sends your call sign, grid and power in one transmission of 1 minute 51 seconds, starting one second into an even minute. Other stations report who heard it. On the WSPR page, press MENU: <!-- TX -->

| Row | What it does |
|---|---|
| Send | Off, or one slot in 2, 3, 5 or 10, picked at random in each group. At least one slot is free after every beacon, and the radio receives then. Off each time the radio is turned on. |
| For | 1, 2, 4, 8 or 24 hours (2 to start). Then Send goes off. |
| Power | 0.2, 0.5, 1, 2 or 5 W (1 W to start), whatever power the radio is set to, which is back afterwards. Where a band or protection holds it lower, the row shows both, as in "5 W, 3.2 here: 35 dBm". On 17 m and 12 m the radio holds some of these down to about 0.4 or 0.3 W ([Transmitting](05-transmitting.md#power-the-radio-holds-back-on-17-12-and-10-m)). |
| Tone | A free one, clear of what was last heard, or your own from 1410 to 1590 Hz. |
| Send next | One beacon in the next slot. |

The up and down arrows pick the row; left, right or the knob change it. The line under the rows says what is missing: <!-- TX -->

- Your call sign and grid (Settings › Modes, FT8 station). A call sign with a stroke, like K1ABC/P, needs two messages and is refused.
- A clock set by GPS or the app in the last 12 hours. With GPS on, the app's time must be within 1 second of it.
- A WSPR frequency on the dial, such as 14.0956 MHz USB. There is none for 60 m or 70 cm in the radio's list.
- A power reading in bounds. If the meter reads 25 % over the Power row, the next beacon waits until you change the row. Over 1.5 times it for a second, the beacon ends and the schedule stops.
- The band you started on. Changing band while it waits ends the schedule. <!-- TX -->

PTT, any key or a turn of the knob ends a beacon and turns Send off. So do a trip, a refused transmission, TX lock, another program keying the radio, or a program's PTT off. Leaving the WSPR page for 10 seconds turns Send off too. A program with control can start and stop beacons over USB or Bluetooth, and one it started goes on with the page closed: the screen warns "WSPR beacon in 10 s: Send off stops it". The app has a page for it ([chapter 8](08-the-app.md#wspr-beacons-from-the-app)). A beacon is nearly two minutes of carrier, so one that the TX protection would cut waits for a later slot. <!-- TX -->

Beacons are tested on a computer, not yet on a radio. <!-- TX -->

<!-- source: CHANGELOG.md, docs/protocol.md -->

## Later and not planned

Nothing is built yet for: ATAK output, a mesh dashboard and the JS8Call API for JS8; Subspace and JTTY decoding on the radio; MFSK, THOR and DominoEX; DMR, D-STAR, Fusion, P25 and NXDN; RDS on the broadcast FM screen; our own ARQ data modes with FreeDATA and a Winlink gateway. [deferred-features.md](../deferred-features.md) says what would bring each back. Winlink over VARA and a few other closed or unspecified modes aren't planned ([coverage.md](../coverage.md)).

<!-- source: README.md, docs/coverage.md -->
