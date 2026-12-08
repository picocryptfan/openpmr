# Changelog

## 1.0-beta1-test.9 - 2026-12-08

The ninth build for testers, not a release. TX Lock is on in this build when your radio has no TX Lock setting saved yet. Changes since test.8:

TX-PENDING: what the first key-up tests showed, in the owner's words, and whether the tuner now tunes
- UHSDR's own menu is gone from the radio. MENU and the Apps grid use only the Settings app, and Apps then 0 says there is nothing there. The settings that were only in the old menu are Settings rows now: Broadcast FM (Sound), CW beacon and Koch trainer (Modes). The panel items (mic gain, compressor, FM deviation, tones, noise reduction, notch) show the Settings app's text
- The battery voltage is coloured by level: red under 13.20 V, yellow under 14.00 V, green from 14.00 V on a 4-cell pack (the low-voltage setting raises the red and yellow edges when it is set higher). I picked the edges from common Li-ion cell figures, and haven't measured this pack's charge at each
- PA temperature: the radio reads it on its own 80 ms timer, and start-up shows a "PA temperature" row, ok or failed (a failed one holds the start-up screen 6 s or until a key)
- UHSDR's oscillator temperature probe no longer runs on the Bluetooth module's lines at start-up
- JS8: CQ and HB lines go out as JS8Call's own heartbeat frames (CQ CQ CQ, CQ DX, CQ QRP, HB and the rest), and the decode list shows them as JS8Call does, as in K1ABC: @ALLCALL CQ DX FN84
- JS8: on a 332-line test set from JS8Call's own code, every line now builds frame for frame as JS8Call builds it (19 lines with a comma or full stop and one compound-call line were wrong before). Checked on a computer, not on the air
- The settings table takes under a quarter of the room it did (10.9 kB, from 46.6 kB), which frees flash for more settings

## 1.0-beta1-test.8 - 2026-12-08

The eighth build for testers, not a release. TX Lock is on in this build when your radio has no TX Lock setting saved yet. Changes since test.7:

- The radio's own tuner: a short TUNE press turns it on and off, and a T on the main screen shows its state (grey off, white on, green matched, grey after a failed tune). The tuner settings follow the stock firmware's (SWR accepted 1.5 to 8.0, auto, time, steps). The tune itself stays held off until its relays are tested with the owner: a long TUNE says so and keys nothing
- At start-up the tuner relays are set the way the stock firmware sets them
- The SWR trip's lowest setting is 2, and there is no off
- On a radio whose saved model isn't a PMR-171, start-up asks whether it is one; if not, a second question offers TX at your own risk, so testers on other models can try it. A PMR-171 is never asked
- Picking a mode in Modes turns its decoder on and tunes to that mode's usual frequency, each one checked against JS8Call, WSJT-X or the IARU band plans; FT8 on 70 cm at 432.174 MHz
- New apps: FT8, TEXT, a frequency hopping screen, and APRS (receive only: stations heard, detail, messages)
- The scope and waterfall are drawn by OpenPMR's own code, about half the panel commands per frame; UHSDR's old drawing and layouts are out of the build
- Settings: the Links and Radio groups (USB/SDR, RS-232 CAT, PTT by RTS, fan, tuner, low voltage) are in the Settings app; their old menu entries are gone
- JS8: free text is no longer sent as a directed message to its first word
- The BK4819 chip now gets every setting even while the screen is drawing; before, some could be skipped

## 1.0-beta1-test.7 - 2026-12-07

The seventh build for testers, not a release. TX Lock is on in this build when your radio has no TX Lock setting saved yet. Changes since test.6:

- TX works in this build: PTT, CAT and the app key up through the TX rules and the protections (SWR trip, PA temperature, supply, TX timer). The radio's own tuner stays off until its relays are tested: holding TUNE says so.
- The radio reads its calibration on radios whose calibration chip has no type byte, as on the developer's radio, and checks every value against a safe range first. With no calibration, or one value out of range, it refuses to transmit and says "No calibration found: TX off".
- Holding `.` sends a carrier for tuning. Any key, PTT or 30 seconds ends it, whatever the TX timer is set to, and it refuses while a tune or an SWR sweep runs.
- The FT8 screen calls CQ and answers by itself: at most 5 calls, any key stops it, and the screen says why it stopped.
- The old UHSDR S-meter is no longer drawn over other screens. The S-meter uses your radio's own calibration: it read 15-20 dB high in test.6. While you transmit, the same bar shows power in red, 0-25 W.
- The battery voltage shows beside the clock, and the clock shows seconds.
- The power key's short press works. MENU and the knob press are separate keys now: hold MENU for the Apps grid.
- Noise reduction turns on from the DSP panel and the NR key; the noise blanker's default is stronger.
- Two new apps: ABOUT (version, build, board, serial number, calibration source, licence) and GPS (grid square, position, speed, heading, height, satellites, sunrise and sunset, compass). Whether this radio has a GPS module fitted isn't confirmed yet: without one it says "No GPS data".
- The app lists GitHub releases without a token.
- More of UHSDR's old code is out of the build (the old meters, touch screen, encoders and key handling), with a build check that stops any of it coming back.

## 1.0-beta1-test.6 - 2026-12-06

- An update over the cable works on a 12 V supply: the radio says no only under 11.0 V (it was 14.4 V, which refused every 12 V supply).
- The app's update carries on by itself after the radio hands over to its updater, and connects again when the radio restarts (it waited for a press before).
- The app finds the firmware built into it (as its own program on Linux it said none came with it), connects on Linux, and offers a GitHub release's firmware without the radio refusing it as another model's.

## 1.0-beta1-test.5 - 2026-12-06

The fifth build for testers, not a release. TX Lock is on in this build. Changes since test.4:

- The Settings app on the radio: hold the knob or MENU for the Apps grid, then open Settings. One full-screen app with the groups Display, Sound, Transmit, Receive, Modes, Scan, Position and time and System, each setting with a help text under it.
- Display and Sound settings (brightness, sleep, layout, key labels, beep, volume limit, bass, treble, equalizer and the rest) are now set there.
- Transmit: TX lock, TX range, region, TX timer, SWR trip, tune power, mic and line gain, VOX and the TX equalizer are there too. The ones that change what goes out show in amber, and the radio refuses to change them while it is transmitting. VOX can still be turned off or down then; only turning it on waits.
- Receive: tuning step, AGC, noise blanker, noise reduction, notch and more.
- Modes: the CW keyer, the CW decoder and FM settings.
- Scan, and Position and time, in the same app.
- In the app on your computer, the Settings page is built from the radio's own list over the cable, so it shows the same groups, names and help texts and applies the same checks as the radio does.
- A settings backup from test.4 or older still restores.
- Settings not yet moved are still in UHSDR's menu, under the last groups in the Settings app.

## 1.0-beta1-test.4 - 2026-12-06

The fourth build for testers, not a release. TX Lock is on in this build. Changes since test.3:

- The backup before a cable update reads every sector that holds firmware. With test.3 the radio said none did, so the backup the app and the command line took first would have been empty.
- `pmr171 fw status` no longer asks you to press ▶ on the radio: it only reads.

## 1.0-beta1-test.3 - 2026-12-06

The third build for testers, not a release. TX Lock is on in this build. Changes since test.2:

- Updating over the USB-C cable without the updater mode: from the app, or `pmr171 fw update` on the command line. The radio is backed up over the cable first, shows a 5 s notice (any key on the radio stops it), then writes, checks and restarts. If the cable comes out partway, the same update carries on where it stopped. The battery must be at 14.4 V or more.
- The `pmr171` command line: `fw backup`, `fw update` and `fw status`; it waits for your answer on the radio and says what to press.
- The radio's "allow control?" question: ▶ allows and ◀ refuses from any screen (menus, Apps, a mode's screen), and the question lights a dark screen.
- The USB link no longer drops at random during long transfers such as a backup.
- The app as a program of its own for Linux (.deb and AppImage), and a list of testing and stable firmware from the project's private repository, behind a read-only token in the app's settings (nothing is published there yet).

## 1.0-beta1-test.2 - 2026-12-05

The second build for testers, not a release. TX Lock is on in this build. Changes since test.1:

- USB-C: the radio no longer freezes when a computer connects, and replies longer than 64 bytes no longer stop the port.
- The app keeps its link open (it pings the radio), and a screen error in the app no longer drops the link.
- The radio's scope and waterfall no longer flash while the app is connected.
- The fan stays off at start-up until the PA temperature is read; it still runs in TX and runs full if the sensor fails.
- Updating by cable: one guided flow in the app, the firmware built in, the backup made and kept by itself.
- The radio's "update firmware?" question is a page of its own, in plain words, and stays on top until answered.
- FreeDV's text no longer draws over the mode list or stays on screen in other modes; the boot screen stays 2 s.
- A watchdog restarts the radio by itself if its main loop ever stalls.
- The Regional TX range also covers the region's CB, marine, MURS, FRS/GMRS and PMR446 channels.
- Channel sets: CB, marine VHF, MURS, FRS/GMRS and 2 m and 70 cm calling channels by region, loaded at first start.

## 1.0-beta1-test.1 - 2026-12-04

The first build for testers, not a release. The tester guide that comes with it says what it holds, how to install it, how to go back to the stock firmware, and the known issues. TX Lock is on in this build.
