# 7. Modes and apps

This chapter says where each mode stands. Which of them transmit is in [chapter 5](05-transmitting.md). The full list of what the project means to cover, with a row each, is `docs/coverage.md`; its status counts change as work lands, so read them there.

Sideband is your choice in every mode, digital modes too. Each mode starts on the recommended side for the band: SSB voice and SSTV on LSB below 10 MHz and USB from 10 MHz up, with USB on 60 m; FT8, FT4, JS8, WSPR, Olivia, PSK31 and FreeDV on USB on every band; RTTY on LSB from 160 m to 10 m and on USB from 6 m up; plain DIGI and the receive-only utility modes on USB. FT8, FT4, JS8, WSPR and Olivia work on LSB as well as USB, receive and send. <!-- TX --> In SSB voice, a band change (band keys, band list, CAT) or a jump to a frequency in another band (keypad, CAT, the app) puts the radio on the new band's recommended side, whatever side you left; LSB or USB picked by hand holds until you change band, through power-off too. A jump to general coverage outside the ham bands keeps the side in use. A saved channel's LSB or USB still applies as stored. State: built, in builds after test.11.

CW is its own mode with no sideband choice: the CW-L and CW-R of CAT are taken as CW. When you pick a side for a digital mode, the radio keeps that pick for the mode on every band, through power-off, until you pick again; the starting side doesn't count as a pick. The head line of the digital modes' screens shows the side in use after the mode's name: `RTTY-L` is on LSB, `FT8-U` on USB; plain DIGI shows `DIGL` or `DIGU`. In SSTV, picking the other sideband on the Mode row moves SSTV to that side and stays in SSTV; picking the side SSTV is already on leaves SSTV for plain SSB. These came after test.11 (pull requests #72 and #239). State: built; the starting sides and a pick kept across a band change and a restart were seen on the radio on 22 Dec 2026, receive only.

## Picking a mode

Press MODE for the Modes list. Picking a mode turns its decoder on and tunes to its usual frequency, by ITU region: FT8 on 7.074 MHz, JS8 on 7.078 MHz, FT8 on 70 cm at 432.174 MHz. A mode with no usual frequency on the band you're on stays where it is and says so. The frequency you left a mode at is kept, and each mode remembers its last frequency. Hold MODE for the mode's own settings.

<!-- source: docs/tester-guide.md, docs/public/release-notes-test11.md -->

## Where each mode stands

| Mode | State |
|---|---|
| SSB, AM, FM, NFM, DIGI | works in part. Every mode set and read back by CAT and by the link on 10 Dec 2026, receive only; receive audio was clean on 1 Dec 2026. FM transmit was seen on 40 m and, by an outside meter, on every HF ham band from 160 m to 10 m on 16 Dec 2026. SSB transmit was measured on a second test radio on 20 Dec 2026 (USB with a tone: 11.5 to 19.1 W at step 25 on nine HF bands at 12.0 V); AM and DIGI transmit are built, not measured, and SSB's sideband on air hasn't been checked on a receiver. <!-- TX --> |
| CW | works in part. A CW key-up was seen on 15 Dec 2026 (about 10 W at step 25, where FM gave 23 to 25 W) and on every HF ham band on 16 Dec 2026. The keyer and the decoder are built, and the decoder is OpenPMR's own. CW practice is receive only. <!-- TX --> |
| RTTY | works in part. The decoder ran when chosen from a client, on an earlier build on 10 Dec 2026. Sending (A-CALL, TEXT) is built. <!-- TX --> |
| PSK31 | in part. Built; a decode did not show when chosen from a client. Sending (A-CALL, TEXT) is built. <!-- TX --> |
| FT8, FT4 | built: decoding, free text, directed CQs, compound calls, and the CQ call. Receive decoded real signals on the radio on 10 Dec 2026: FT8 on 40 m (165 decodes) and 80 m (53), FT4 on 40 m (44). That run was receive only; sending these on the radio has not been tried, and no later run is recorded. <!-- TX --> |
| JS8 | built. Receive decoded a real signal on the radio on 10 Dec 2026: 7 messages on 40 m, receive only. Sending JS8 on the radio has not been tried. Free text keeps its first word. Its word list holds 15,600 of JS8Call's words, chosen for what hams talk about, and every grid square JS8Call's list has. A word outside it shows as "?" on the radio, and the app shows the word (chapter 8): in my two sets of made-up messages 1.9% and 1.8% of words did, and 16.5% and 12.7% of lines had one. Of 200 callsigns drawn by rule, 17% show one. Accented letters are sent and passed to the phone or laptop right; the radio's screen shows them as "?". |
| WSPR | built. |
| Olivia, Contestia | built: receive on the radio, and sending text from the app, tested on a computer. Not yet seen decoding a real signal on the radio. |
| Hellschreiber, DSC, SSTV, WeFax | built. The modes list has them. |
| NAVTEX | in part. Built; a decode did not show when chosen from a client. |
| APRS, KISS TNC (1200 baud) | in part. The APRS tile is receive only. A decode did not show when APRS was chosen from a client on 10 Dec 2026. Mic-E, object, item and weather positions show as "no position". Since test.11 the packet receiver measures each tone's amplitude with its own detector and runs three slicers at once (level, and the lower tone weighted +3 dB and -3 dB, to undo the audio's twist), and a frame the slicers decode twice shows once (pull request #187, tested on a computer only). KISS TNC stays on over a restart, so a program left running on the computer keys the radio again with its next frame. <!-- TX --> |
| FreeDV | built. |
| DMR | later. Groundwork only, tested on a computer; the screen says "TX off: DMR TX not traced yet". |
| WFM | not a mode. The broadcast FM receiver is the RADIO app. |

Gap: the sources don't say which of the "built" modes have been seen decoding a real signal on the radio, other than those named. The 10 Dec 2026 run did not cover CW (it heard nothing), RTTY, PSK31 or APRS.

<!-- source: README.md, docs/public/release-notes-test11.md, docs/coverage.md, docs/deferred-features.md, commits fbda15b0, 47f054c6, f8f2b266, 981b0a0a, pull requests #72, #130, #160, #164, #166, #170, #179, #181, #183, #187 -->

A program on the computer can also key the radio by its sound alone, with VOX on and TX audio from USB. Make another device the computer's default sound output first, and give the radio's to your program only, or the computer's own sounds go out on the air too ([how, on Linux and Windows](05-transmitting.md#vox)). VOX did not work in earlier test builds. After the radio starts, or USB comes back, wait for 3 seconds of quiet before the first send: a send begun during that wait is not transmitted. If the program keys the radio by CAT or the RTS line, keep VOX off: the end of its first transmission locks VOX. [Chapter 5](05-transmitting.md#vox) says how to set the level for your computer, what locks VOX and how to open it. Built, tested on a computer, not yet on a radio. <!-- TX -->

## Station aids

Built, not yet seen on a radio: scanning, ATU control and the SWR sweep, GPS time and grid squares, satellite pass tracking with Doppler (the app sends the list), logging and ADIF, channel sets by region, and channel backup and restore (Settings › System). The encryption and frequency hopping features from the stock firmware are kept (Settings › Crypt and hopping, and the HFSS tile). Transmitting while hopping is refused. <!-- TX -->

The scope and waterfall are OpenPMR's own code. Some frequencies show birdies, and the waterfall shows marks while you tune.

<!-- source: README.md, docs/tester-guide.md -->

## Coming

In open pull requests, not in any build. Each is described by what it does:

- FX.25 and IL2P received on packet: the code is written (pull requests #170, #179 to #182), but the radio doesn't use it yet. FX.25 on send for APRS and KISS, off by default, is built (#183; [chapter 10](10-what-it-doesnt-do-yet.md)). <!-- TX -->
- A voice keyer that records received audio into a RAM clip and plays it back through every TX check, with a KEYER app (#164, #165, #171, #190). <!-- TX -->
- CW power that follows the pitch, with the carrier on the dial (#130). <!-- TX -->
- An SWR sweep that reads each point on its own frequency, with return loss and the 2:1 and 1.5:1 bandwidths (#160, #166). <!-- TX -->

## Writing a JS8 message on the radio

No phone or laptop needed. Built and tested on a computer, not yet tried on the radio. Set your callsign first: Settings › Modes, FT8 station. <!-- TX -->

1. Turn the knob to a message on the JS8 screen and press it. The list of who it goes to opens on that station. The knob moves to CQ, HB, @ALLCALL, free text, any station heard, or a group such as @JS8NET. The lit row is who it goes to.
2. Press again to write. Free text goes to no one in particular, so the radio puts "DE" and your callsign in front, unless your callsign is in the text already. The screen shows it as it will go. The number keys type words by T9, 0 is a space, and a number held is the digit itself. The knob picks another word on the same keys and ▶ takes it. ◀ deletes, and ◀ held clears the text. The dot key puts in the last callsign heard, and pressed again the one before.
3. The bottom line counts the frames, the seconds on the air and the characters left.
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
