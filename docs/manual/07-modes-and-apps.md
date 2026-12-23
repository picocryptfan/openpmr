# 7. Modes and apps

This chapter says where each mode stands. Which of them transmit is in [chapter 5](05-transmitting.md). The full list of what the project means to cover, with a row each, is `docs/coverage.md`; its status counts change as work lands, so read them there.

Sideband is your choice in every mode, digital modes too. USB is the default. FT8, FT4, JS8, WSPR and Olivia work on LSB as well as USB, receive and send. <!-- TX -->

CW is its own mode with no sideband choice: the CW-L and CW-R of CAT are taken as CW. RTTY and PSK start on USB until you pick a side. SSTV starts on LSB at 3845, 3735 and 7171 kHz and on USB elsewhere, until your first pick; the starting side doesn't count as a pick. These came after test.11 (pull request #72). State: built. The sideband you pick for a digital mode is lost at power-off.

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
| JS8 | built. Receive decoded a real signal on the radio on 10 Dec 2026: 7 messages on 40 m, receive only. Sending JS8 on the radio has not been tried. Free text keeps its first word. Its word list holds 15,600 of JS8Call's words, chosen for what hams talk about, and every grid square JS8Call's list has. A word outside it shows as "?": in my two sets of made-up messages 1.9% and 1.8% of words did, and 16.5% and 12.7% of lines had one. Of 200 callsigns drawn by rule, 17% show one. Accented letters are sent and passed to the phone or laptop right; the radio's screen shows them as "?". |
| WSPR | built. |
| Olivia, Contestia | built: receive on the radio, and sending text from the app, tested on a computer. Not yet seen decoding a real signal on the radio. |
| Hellschreiber, DSC, SSTV, WeFax | built. The modes list has them. |
| NAVTEX | in part. Built; a decode did not show when chosen from a client. |
| APRS, KISS TNC (1200 baud) | in part. The APRS tile is receive only. A decode did not show when APRS was chosen from a client on 10 Dec 2026. Mic-E, object, item and weather positions show as "no position". Since test.11 the packet receiver measures each tone's amplitude with its own detector and runs three slicers at once (level, and the lower tone weighted +3 dB and -3 dB, to undo the audio's twist), and a frame the slicers decode twice shows once (pull request #187, tested on a computer only). |
| FreeDV | built. |
| DMR | later. Groundwork only, tested on a computer; the screen says "TX off: DMR TX not traced yet". |
| WFM | not a mode. The broadcast FM receiver is the RADIO app. |

Gap: the sources don't say which of the "built" modes have been seen decoding a real signal on the radio, other than those named. The 10 Dec 2026 run did not cover CW (it heard nothing), RTTY, PSK31 or APRS.

<!-- source: README.md, docs/public/release-notes-test11.md, docs/coverage.md, docs/deferred-features.md, commits fbda15b0, 47f054c6, f8f2b266, 981b0a0a, pull requests #72, #130, #160, #164, #166, #170, #179, #181, #183, #187 -->

## Station aids

Built, not yet seen on a radio: scanning, ATU control and the SWR sweep, GPS time and grid squares, satellite pass tracking with Doppler (the app sends the list), logging and ADIF, channel sets by region, and channel backup and restore (Settings › System). The encryption and frequency hopping features from the stock firmware are kept (Settings › Crypt and hopping, and the HFSS tile). Transmitting while hopping is refused. <!-- TX -->

The scope and waterfall are OpenPMR's own code. Some frequencies show birdies, and the waterfall shows marks while you tune.

<!-- source: README.md, docs/tester-guide.md -->

## Coming

In open pull requests, not in any build. Each is described by what it does:

- FX.25 and IL2P on packet: receive of FX.25 (pull requests #181, #182), receive of IL2P at the lower FEC level (#179, #180), IL2P framing with error correction (#170), and FX.25 on send for APRS and KISS, off by default (#183). <!-- TX -->
- A voice keyer that records received audio into a RAM clip and plays it back through every TX check, with a KEYER app (#164, #165, #171, #190). <!-- TX -->
- CW power that follows the pitch, with the carrier on the dial (#130). <!-- TX -->
- An SWR sweep that reads each point on its own frequency, with return loss and the 2:1 and 1.5:1 bandwidths (#160, #166). <!-- TX -->

## Later

Left out for now, with nothing built: ATAK output, a mesh dashboard and the JS8Call API bridge for JS8; Subspace decoding on the radio, and JTTY; MFSK, THOR and DominoEX; DMR, D-STAR, Fusion, P25 and NXDN; RDS on the broadcast FM screen; our own ARQ data modes with FreeDATA and a Winlink gateway. `docs/deferred-features.md` has each one with what brings it back.

## Not planned

Winlink over VARA and a few other closed or unspecified modes aren't planned. `docs/coverage.md` names each and says why.

<!-- source: README.md, docs/coverage.md -->
