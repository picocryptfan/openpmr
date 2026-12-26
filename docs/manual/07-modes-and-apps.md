# 7. Modes and apps

This chapter says where each mode stands. Which of them transmit is in [chapter 5](05-transmitting.md). The full list of what the project means to cover, with a row each, is `docs/coverage.md`; its status counts change as work lands, so read them there.

Sideband is your choice in every mode, digital modes too. Each mode starts on the recommended side for the band: SSB voice and SSTV on LSB below 10 MHz and USB from 10 MHz up, with USB on 60 m; FT8, FT4, JS8, WSPR, Olivia, PSK31 and FreeDV on USB on every band; RTTY on LSB from 160 m to 10 m and on USB from 6 m up; plain DIGI and the receive-only utility modes on USB. FT8, FT4, JS8, WSPR and Olivia work on LSB as well as USB, receive and send. <!-- TX --> In SSB voice, a band change (band keys, band list, CAT) or a jump to a frequency in another band (keypad, CAT, the app) puts the radio on the new band's recommended side, whatever side you left; LSB or USB picked by hand holds until you change band, through power-off too. A mode a CAT program sets holds through the next frequency it sets, onto a new band too, unless you turn the dial or change band by hand in between (built after test.13). A jump to general coverage outside the ham bands keeps the side in use. A saved channel's LSB or USB still applies as stored. State: built, in builds after test.11.

CW is its own mode with no sideband choice: the CW-L and CW-R of CAT are taken as CW. When you pick a side for a digital mode, the radio keeps that pick for the mode on every band, through power-off, until you pick again; the starting side doesn't count as a pick. The head line of the digital modes' screens shows the side in use after the mode's name: `RTTY-L` is on LSB, `FT8-U` on USB; plain DIGI shows `DIGL` or `DIGU`. In SSTV, picking the other sideband on the Mode row moves SSTV to that side and stays in SSTV; picking the side SSTV is already on leaves SSTV for plain SSB. These came after test.11 (pull requests #72 and #239). State: built; the starting sides and a pick kept across a band change and a restart were seen on the radio on 22 Dec 2026, receive only.

## Picking a mode

Press MODE for the Modes list. Picking a mode turns its decoder on and tunes to its usual frequency, by ITU region: FT8 on 7.074 MHz, JS8 on 7.078 MHz, FT8 on 70 cm at 432.174 MHz. A mode with no usual frequency on the band you're on stays where it is and says so. The frequency you left a mode at is kept, and each mode remembers its last frequency. Hold MODE for the mode's own settings.

<!-- source: docs/tester-guide.md, docs/public/release-notes-test11.md -->

## Where each mode stands

| Mode | State |
|---|---|
| SSB, AM, FM, NFM, DIGI | works in part. Every mode set and read back by CAT and by the link on 10 Dec 2026, receive only; receive audio was clean on 1 Dec 2026. FM transmit was seen on 40 m and, by an outside meter, on every HF ham band from 160 m to 10 m on 16 Dec 2026. SSB transmit was measured on a second test radio on 20 Dec 2026 (USB with a tone: 11.5 to 19.1 W at step 25 on nine HF bands at 12.0 V); AM and DIGI transmit are built, not measured (up to test.15 plain DIGI sent nothing: [chapter 5](05-transmitting.md#power)), and SSB's sideband on air hasn't been checked on a receiver. <!-- TX --> |
| CW | works in part. A CW key-up was seen on 15 Dec 2026 (about 10 W at step 25, where FM gave 23 to 25 W) and on every HF ham band on 16 Dec 2026. The keyer and the decoder are built, and the decoder is OpenPMR's own. CW practice is receive only. <!-- TX --> |
| RTTY | works in part. The decoder ran when chosen from a client, on an earlier build on 10 Dec 2026. Sending (A-CALL, TEXT) is built. <!-- TX --> |
| PSK31 | in part. Built; a decode did not show when chosen from a client. Sending (A-CALL, TEXT) is built. <!-- TX --> |
| FT8, FT4 | built: decoding, free text, directed CQs, compound calls, and the CQ call. Receive decoded real signals on the radio on 10 Dec 2026: FT8 on 40 m (165 decodes) and 80 m (53), FT4 on 40 m (44). That run was receive only; no later receive run is recorded. An FT8 send was measured on a bench on 25 Dec 2026, on an earlier build of test.15 (2.5 W for 13 s at step 10 on 20 m), and no station has been recorded decoding it; FT4 sending has not been tried. In test.13 and test.14 these sends gave almost no power. From test.14 the decoder reads much weaker stations (about 4 dB in FT8 and 5 dB in FT4 on a fading signal, on a computer), and the list comes in two parts: the strongest first, in time for a reply, and the weaker ones up to about 5 seconds into the next slot. <!-- TX --> |
| JS8 | built. Receive decoded a real signal on the radio on 10 Dec 2026: 7 messages on 40 m, receive only. Sending JS8 on the radio has not been tried. Free text keeps its first word. Its word list holds 15,600 of JS8Call's words, chosen for what hams talk about, and every grid square JS8Call's list has. A word outside it shows as "?" on the radio, and the app shows the word (chapter 8): in my two sets of made-up messages 1.9% and 1.8% of words did, and 16.5% and 12.7% of lines had one. Of 200 callsigns drawn by rule, 17% show one. Accented letters are sent and passed to the phone or laptop right; the radio's screen shows them as "?". From test.14 it hears weaker stations, most of all on Slow (about 2 dB, about 1 dB ahead of JS8Call on made-up signals), keeps two stations within 10 Hz apart, follows 30 messages at once and keeps MSG and QUERY messages whole for JS8Call. Those were tested on a computer. |
| WSPR | built. Receiving, and sending beacons from the radio itself ([WSPR beacons](#wspr-beacons)), tested on a computer. Sending has not been tried on the radio. <!-- TX --> |
| Olivia, Contestia | built: receive on the radio, and sending text from the app, tested on a computer. Not yet seen decoding a real signal on the radio. |
| Hellschreiber | built: receive, and sending text, tested on a computer. Sending has not been tried on the radio. Pick Feld Hell from the modes list, then send from the app's Text modes page or from A-CALL with its mode on HELL. Letters go out as capitals, 2.5 characters a second, and 255 characters at most: 1 min 45 s, longer than the TX timer's default of 60 s. The tone is at 1000 Hz of audio on USB and 2000 Hz on LSB, where the radio's own decoder listens. An accented letter goes out as its plain letter. The signs [ \ ] ^ _ ` { | } ~ and any other character go out as blanks. <!-- TX --> |
| DSC, SSTV, WeFax | built. The modes list has them. DSC and WeFax only listen. |
| NAVTEX | in part. Built; a decode did not show when chosen from a client. |
| APRS, KISS TNC (1200 baud) | in part. The APRS tile is receive only. A decode did not show when APRS was chosen from a client on 10 Dec 2026. Mic-E, object, item and weather positions show as "no position". From test.13 the packet receiver measures each tone's amplitude with its own detector and runs three slicers at once (level, and the lower tone weighted +3 dB and -3 dB, to undo the audio's twist), and a frame the slicers decode twice shows once (pull request #187, tested on a computer only). KISS TNC stays on over a restart, so a program left running on the computer keys the radio again with its next frame. From test.14 it hears packets 1.3 to 1.9 dB weaker in white noise, tested on a computer. From test.15 packets and beacons go out with both tones at 3 kHz deviation in wide FM and 2.5 kHz in narrow; in test.14 they were far too weak. A packet was measured on a bench on 25 Dec 2026, on an earlier build, and no station has been recorded decoding one. <!-- TX --> |
| FreeDV | built: 1600 and 700D, on USB or LSB. From test.16 both work with FreeDV's own code in each direction and on each sideband, tested on a computer, not on the air. Up to test.15 the radio sent FreeDV on the other sideband, and its 700D was 55.6 Hz off, so neither this build nor another FreeDV program can work with such a radio in 700D ([known issues](../known-issues.md), 41). <!-- TX --> |
| DMR | later. Groundwork only, tested on a computer; the screen says "TX off: DMR TX not traced yet". |
| WFM | not a mode. The broadcast FM receiver is the RADIO app. |

Gap: the sources don't say which of the "built" modes have been seen decoding a real signal on the radio, other than those named. The 10 Dec 2026 run did not cover CW (it heard nothing), RTTY, PSK31 or APRS.

<!-- source: README.md, docs/public/release-notes-test11.md, docs/coverage.md, docs/deferred-features.md, commits fbda15b0, 47f054c6, f8f2b266, 981b0a0a, pull requests #72, #130, #160, #164, #166, #170, #179, #181, #183, #187 -->

You don't have to change "TX audio from" for a send the radio makes itself (FT8, FT4, JS8, WSPR, Olivia, SSTV, Hellschreiber, A-CALL): it works on mic, and your microphone works at the next PTT. In test.15 and before, set it to USB audio first. <!-- TX -->

A program on the computer can also key the radio by its sound alone, with VOX on and TX audio from USB (in plain DIGI, mic will do too). Make another device the computer's default sound output first, and give the radio's to your program only, or the computer's own sounds go out on the air too ([how, on Linux and Windows](05-transmitting.md#vox)). VOX did not work in earlier test builds. After the radio starts, or USB comes back, wait for 3 seconds of quiet before the first send: a send begun during that wait is not transmitted. If the program keys the radio by CAT or the RTS line, keep VOX off: the end of its first transmission locks VOX. [Chapter 5](05-transmitting.md#vox) says how to set the level for your computer, what locks VOX and how to open it. Built, tested on a computer, not yet on a radio. <!-- TX -->

## Station aids

Built, not yet seen on a radio: scanning, ATU control and the SWR sweep, GPS time and grid squares, satellite pass tracking with Doppler (the app sends the list), logging and ADIF, and channel backup and restore (Settings › System). The encryption and frequency hopping features from the stock firmware are kept (Settings › Crypt and hopping, and the HFSS tile). Transmitting while hopping is refused. <!-- TX -->

The scope and waterfall are OpenPMR's own code. Some frequencies show birdies, and the waterfall shows marks while you tune.

<!-- source: README.md, docs/tester-guide.md -->

## Coming

In open pull requests, not in any build. Each is described by what it does:

- FX.25 and IL2P received on packet: the code is written (pull requests #170 and #179 to #182), but the radio doesn't use it yet. FX.25 on send for APRS and KISS, off by default, is built in an open pull request (#183; [chapter 10](10-what-it-doesnt-do-yet.md)). <!-- TX -->

## Writing a JS8 message on the radio

No phone or laptop needed. Built and tested on a computer, not yet tried on the radio. Set your callsign first: Settings › Modes, FT8 station. <!-- TX -->

1. Turn the knob to a message on the JS8 screen and press it. The list of who it goes to opens on that station. The knob moves to CQ, HB, @ALLCALL, free text, any station heard, or a group such as @JS8NET. The lit row is who it goes to.
2. Press again to write. Free text goes to no one in particular, so the radio puts "DE" and your callsign in front, unless your callsign is in the text already. The screen shows it as it will go. The number keys type words by T9, 0 is a space, and a number held is the digit itself. The knob picks another word on the same keys and ▶ takes it. ◀ deletes, and ◀ held clears the text. The dot key puts in the last callsign heard, and pressed again the one before.
3. The bottom line counts the frames, the seconds on the air and the characters left.

From test.17 the radio hears JS8 Normal, Fast, Turbo and Slow at once. Each row of the JS8 screen starts with its speed's letter: N, F, T or S. The radio sends only on the speed you picked, so when the station you answer was heard on another one, the screen says so, as in "Heard Fast, goes Normal". Automatic replies go only to calls heard on your speed. To hear one speed alone, turn off Settings › Modes, All JS8 speeds. This was tested on a computer, not on a radio.
4. The top line shows the audio offset, for example "A/B 1500 Hz". The radio picks one near 1500 Hz where it has heard nobody, or between 500 and 1000 Hz for HB. Press A/B to set your own: the knob moves it 10 Hz, ◀ and ▶ 50 Hz, MENU goes back to a clear one, and a knob press returns to the message. It turns amber when someone was heard there. An offset you set stays until MENU there or power-off.
5. Press the knob to send. It goes out in the next slot. MENU or PTT stops it at once, and so does any other key; only turning the knob doesn't. The press that stops it does nothing else: it opens no page, and PTT doesn't transmit until you let go and press it again. <!-- TX -->

If T9 doesn't have a word it says "No word: MODE for letters". What it shows in brackets is then a wrong guess, and the radio won't send it. Press MODE and type that word in letters, or press ▶ if the guess is what you want. T9 offers it from then on, until you edit an A-CALL text or turn the radio off.

For a short answer, pick the station's message and press MENU: SNR, HEARING, INFO, GRID, 73, AGN? and the eight A-CALL texts. INFO sends "PMR-171 OPENPMR" until you write your own: Settings › Modes, JS8 INFO text, 30 characters at most. The automatic reply to INFO?, when it's on, sends your text too, and doesn't answer while you have none. The app's settings backup keeps it. An A-CALL text with {NR} is refused here.

CQ and HB go out once each time you press, never by themselves. Hold the knob or MENU to go back a page. The text you were writing stays until it has gone out whole, you clear it (hold ◀) or the radio is turned off. JS8 reports run from -30 to +31, so an SNR outside that is refused.

TX lock, your TX range and every protection apply as they do for the microphone. When one of them stops a message, the bottom line says which. <!-- TX -->

<!-- source: firmware/js8/js8_compose.c, uhsdr/mchf-eclipse/drivers/pmr171/pmr171_js8_ui.c, pmr171_js8_glue.c -->

## Later

Left out for now, with nothing built: ATAK output, a mesh dashboard and the JS8Call API bridge for JS8; Subspace decoding on the radio, and JTTY; MFSK, THOR and DominoEX; DMR, D-STAR, Fusion, P25 and NXDN; RDS on the broadcast FM screen; our own ARQ data modes with FreeDATA and a Winlink gateway. `docs/deferred-features.md` has each one with what brings it back.

## Not planned

Winlink over VARA and a few other closed or unspecified modes aren't planned. `docs/coverage.md` names each and says why.

<!-- source: README.md, docs/coverage.md -->

## WSPR beacons

<!-- TX -->
A beacon sends your call sign, grid and power in one transmission of 1 min 51 s, starting one second into an even minute. Other stations report who heard it. On the WSPR page, press MENU:

| Row | What it does |
|---|---|
| Send | Off, or one slot in 2, 3, 5 or 10. The slot is picked at random in each group, so you don't fall in step with another station. At least one slot stays free after every beacon, and the radio receives in the free ones. A new choice starts when you press MENU or leave the row; off is at once. Off again each time the radio is turned on. |
| For | How long it goes on: 1, 2, 4, 8 or 24 hours, 2 to start with. Then Send goes off and the status line says so. While it runs, the row shows the time left. |
| Power | The beacon's own power: 0.2, 0.5, 1, 2 or 5 W, 1 W to start with. The beacon goes out at this power whatever power the radio is set to, and your own setting is back when it ends. The dBm beside it goes in the message. Where the band or a protection holds the power lower, the row shows both: "5 W, 3.2 here: 35 dBm". On 17 m and 12 m, 0.5, 1 and 2 W are inside a range the radio stays out of ([Transmitting](05-transmitting.md)): the whole beacon goes out at about 0.4 W on 17 m or 0.3 W on 12 m, and the row and the message give that power. On 17 m with a 13.8 V supply, 5 W is inside too and goes out at about 0.4 W; on 12 m it stays 5 W. The TX compressor changes nothing in a beacon. With no power figures for the band the beacon is refused. |
| Tone | Where in the 200 Hz window the beacon goes: "a free one", clear of what the receiver last heard, or your own from 1410 to 1590 Hz. |
| Send next | MENU here sends one beacon in the next slot. |

The up and down arrows pick the row; the left and right arrows or the knob change it. The line under the rows says what is missing:

- Your call sign and grid, from Settings, FT8 station.
- The clock. GPS or the app must have set it in the last 12 hours. A time set by hand isn't close enough.
- The dial. It has to be on a WSPR frequency, for example 14.0956 MHz on USB. There is no WSPR window on 60 m or 70 cm in the radio's list.
- One clock. With GPS on, the app's time has to be within 1 second of it.
- A call sign that fits one WSPR message. One with a stroke, like K1ABC/P, needs two and is refused.
- The last beacon's power. If the radio's meter read 25 % or more over the Power row, the next one doesn't start until you change the row.
- This beacon's power. If the meter reads over 1.5 times the Power row, and at least 0.5 W over it, for one second, the beacon ends at once and the schedule stops.
- The band. A schedule stays on the band you started it on. If the dial goes to another band while it waits, the schedule ends.

PTT, any key or a turn of the knob ends a beacon at once and turns Send off. So does a protection trip, a refused transmission, TX lock, another program keying the radio, or a program's PTT off or stop. Leaving the WSPR page for 10 seconds turns Send off too, and a menu, a list or an app opened over it counts as leaving. Unplugging USB doesn't. The status line keeps the reason until you press a key. While Send waits for its slot you can still scroll the list; a PTT press then transmits at once, as it does with no beacon on, and turns Send off.

A program with control can start and stop beacons too, over USB or Bluetooth (WSPR_CTL in `docs/protocol.md`). A beacon it started goes on with the page closed, and ends when the program leaves or loses control. With the page closed, the screen says "WSPR beacon in 10 s: Send off stops it" before each one, with fewer seconds when the program started it later than that: open the WSPR page, press MENU and turn Send to off. PTT before it starts transmits at once, and turns the beacon off too. The app has a view for it: [WSPR](08-the-app.md#wspr-beacons-from-the-app).

A beacon is 1 min 51 s of steady carrier. If the TX protection would cut its power part-way, because the radio has sent a lot in the last 5 minutes, it waits for a later slot.
