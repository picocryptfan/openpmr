# Changelog

## 1.0-beta1-test.11 - (date when published)

The eleventh build for testers, not a release. Most of it is channel fixes, fixes to the saved frequency and to tuning, and a long run of HF key-up changes copied from the stock firmware's code. Nothing has keyed on a radio with this build, so whether the HF power problem is fixed is still not known. Changes since test.10, each marked tried on the radio (with the row of its radio check) or not yet tried:

- Channels imported from the stock firmware were read 0x24 bytes off, so frequencies, names, modes and tones landed in the wrong fields. Fixed. If you imported channels with test.10 or earlier, run Settings › Import channels again: it replaces the whole channel list, and edits made since are lost. Tried on the radio (radio-check-5, row 4): after the import 34 channels were in use, the same count as the stock's channel sector, all 34 with a receive frequency in range and a valid mode, 33 with a printable name. Before it, the radio showed 192 in use.
- Import channels can be run from a client (the web app, over the link): the radio answers with "Replaces every channel stored", and a second step within 15 s runs it. Tried on the radio over the link (radio-check-5, row 4: the question, then "Done"). The web app's Run dialog is tested on a computer only.
- The channel store has a new layout. A channel's power step, level and DCS now sit in the channel's own entry, so all 1000 channels keep them (before, a new extra was refused after 55 of 1000 in use), and a channel and its extras are stored together or not at all. The store moves to the new layout the first time a save changes an extra. An older build, test.10 included, shows an empty channel list on a moved store. Nothing is lost, and this build shows the channels again. Built and tested on a computer. On the radio (radio-check-6, row 2): 3 channels set and put back, the power step kept 3 of 3, and 1000 channels read in order in 0.15 s. The radio dropped the power index and DCS on those channels (this model keeps neither on a channel, from CHAN_INFO). Whether that radio's store moved to the new layout is not known.
- Reading channels no longer loses frames: a read of more than about 12 channels at once did (radio-check-4b). Tried on the radio over USB (radio-check-5, row 3: 1000 channels, in order, one CHAN_END, 0 errors, 0.33 s). Not tried over Bluetooth.
- CAT 0x42 switches between VFO and channel mode: 1 enters channel mode on the channel in use without opening the list, 0 goes back to the VFO. Before, 1 opened the list and 0 did nothing. Tried on the radio (radio-check-5, row 2, and radio-check-6, row 5).
- CAT 0x25 sets the spectrum layout: 0 both, 1 spectrum only, 2 waterfall only; 3 does nothing, since OpenPMR has no layout with both off. Tried on the radio (radio-check-5, row 6; radio-check-6, row 5).
- CAT 0x0B and 0x2D now carry the live values, and the controls 0x10 (compression), 0x18 (filter), 0x19 (NR), 0x1A (NB), 0x24 (spectrum speed), 0x26 (tones) and 0x2A (XIT) act. Tried on the radio, receive only: each set and read back as sent (radio-check-3, row 4); A=B answered 10 of 10 times within 50 ms. CAT 0x21 (the tuner) is built and not tried, since the tuner's relays are untested. CAT 0x23, 0x0C, 0x43, 0x45, 0x50, 0x51 and 0x65 do nothing beyond the echo (0x50 gives no reply): 0x50 and 0x51 may key the radio, and 0x65 changes TX and calibration access.
- The key slot a hop set uses now matches the Keys screen: setting 1 to 4 is the key shown as Slot 1 to 4. Before, hop read the key one slot up, and setting 4 found none. Two radios that hopped on the old firmware used the same wrong slot, so update both radios, or they won't hop together. Built and tested on a computer. Hop on and off by CAT 0x49 with a made-up key was tried on the radio before this fix (radio-check-5, row 5); the fix is not tried.
- R/X, SPLIT and the long presses work. R/X steps off, RIT, XIT, off and shows "RIT +120" or "XIT -200" on the main screen; R/X long opens a RIT and XIT panel (20 Hz steps, up to 1200 Hz). SPLIT turns split on and off; SPLIT long opens the CTCSS panel; RF long opens the USB audio panel (format and gain). Long 1 to 4 start an A-CALL slot. The Repeater offset rows, Speaker, Attenuator and the "to the laptop" gain were removed because nothing was behind them (`development/hidden-settings.md`). Tried on the radio, receive only, by reading the radio's state, not the screen (radio-check-2 and -3): split 0, 1, 0; R/X off, RIT, XIT, off; RIT 60 Hz and XIT 40 Hz set in the panel; the CTCSS panel's TX tone changed the radio's tone setting. The RF long panel's Format row changed in the panel; whether the setting behind it did is not known. Long 1 to 4, and the `.` key (it says "DMR settings: no DMR app yet"), are not tried. XIT shifts the transmit frequency, through the same TX range and TX lock checks: not keyed.
- The last frequency of each mode is kept: the 16 most recent mode frequencies are saved to come back after a restart. Tried on the radio inside one session (radio-check-6, row 3: FT8 moved 2 kHz, left and entered again, on the moved frequency) and across a restart (radio-check-7, rows 1 and 3: after the install's restart, FT8 entered from USB came up on the moved frequency).
- In test.10 and earlier the radio lost its last frequency at every restart: each band's stored frequency came back divided by four (7.123 MHz as 1 780 750 Hz), and a frequency outside its band was then reset to the band's default. Fixed: the divide is skipped on the PMR-171, and a stored frequency outside its band is kept when the radio can tune it. A frequency already saved divided stays as it is until you tune that band again (VFO B's memories too). Tried on the radio: radio-check-8 (row 3) saw every band's memory at a quarter after a restart; after the fix radio-check-9 (rows 1 and 3, two restarts) and radio-check-10 (row 1) saw no memory change across the install's restart.
- Tuning by the app, by CAT or by the keypad moves the band memory with it and keeps the mode. Before, the app's frequency set moved the dial only, CAT's set (0x09) wrote the dial without moving the band (it still doesn't while keyed or with the CAT sandbox on), and a set from 80 m LSB to 14.230 MHz came up in USB (radio-check-9, row 4). A frequency outside the bands, such as 14.360 MHz, goes under the nearest band (before, the radio stayed on 40 m and saved it there: radio-check-9, row 2). The band list recalls each band's last frequency and mode, and FT8 keeps its FT8 frequency; a band whose memory is outside it gets the list's frequency. A set from the app that carries a mode sets it. Each VFO keeps its own memory per band, as UHSDR does. Tried on the radio, receive only, by the app's link frames and CAT: radio-check-9 (rows 2, 4 and 5) and radio-check-10 (rows 2 to 4: 14.360 MHz from 40 m USB landed on 20 m USB, from 80 m LSB stayed LSB; the band list brought 20 m's memory, not 14.074 MHz); with Hamlib's rigctl (-m 40001, radio-check-12, row 4): F 14230000 from 80 m kept LSB, M USB 0 gave USB, F 7074000 set 7.074 MHz in USB, and f and m read them back. Keypad entry is built and tested on a computer, not tried on the radio. On HF, the filters, the TX range, the SWR trip and the power by frequency now go by the frequency in use and not the stored band number: built and tested on a computer, not keyed.
- The app's knob and keys. A knob turn sent by the app moves its full step count at the tune step and stops at the receive limits (before, it moved a fixed 500 Hz, whatever the count: radio-check-10). The knob press (key 0x21) works: in the band list it picks the band (radio-check-9, row 5). A key's reply (KEY_DONE) now carries the number of its own key and comes once the key has acted (radio-check-11, row 3; what a panel key had changed by then isn't measured). The first knob turn after the app connects used to be lost, because it closed the "linked view" screen that opens once per link: it now tunes (radio-check-12, row 2: every turn in two sessions moved its count). That first turn is slow, about 140 ms against 9 to 21 ms for the rest: a known limit. Only the app's turns were tried; the radio's own knob in the same case is not. The radio's state frame ends with RIT and XIT, sent only when either is not zero: tried with both at zero (absent, radio-check-8, row 4); a non-zero value over the link is not tried.
- Clock: "Clock seconds" (on by default) and "Daylight time" (off, adds one hour) are new rows above "Time zone", and the shown clock follows the zone. The Time rows and the RTC stay in UTC. Tried on the radio by reading values (radio-check-6, row 4): each row set and read back, and the main view's clock read 7200 s ahead of UTC with the zone and daylight both set. The screen's text was not read. Also fixed: the mode screens' and JS8's small clock overran its buffer by 3 bytes.
- FM chip: after 20 failed closes in a row the radio stops retrying, says "Bus stuck: turn off to retry", and keeps TX refused. Before, it retried forever. Built and tested on a computer.
- HF key-up, copied from the stock firmware's code. Each is built and tested on a computer, and not keyed on a radio: whether any of them bears on the HF power shortfall is not known. <!-- TX -->
  - The stock's exp 2 bits (band-dependent lines on one of the radio's port expanders) are written on every key-up, by band: an HF key-up writes one more (bit 4 low), a V/UHF key-up two more. The tuner strobe on exp 5 is pulsed the way the stock's latch does it everywhere except HF CW, where it is held low, and twice at the unkey. A CAT or VOX key-up writes no exp 1 bits 8 to 10, as the stock doesn't. TUNE and the paddle keep the source of the last key-up.
  - Readings of the stock firmware keying on a radio (exp-decode) differed from test.10 in several of these bits; that is why they changed.
  - The drive-steps gate is gone: no value written on any key-up changed (288 comparisons, none different).
  - The speaker amplifier (exp 0 bit 3) is switched off at a key-up in every mode but CW and DIGI, as the stock does (V3.7.2), and back on as the last unkey step; a failed write of it refuses the key-up. Built and tested on a computer, not keyed. In receive the bit reads 1, in USB and FM (radio-check-7, row 4).
- CW, FM and DIGI key-ups are built the stock's way (CW is refused while the exciter's path isn't known): the CW pitch offset by mode and sideband, the FM sub-tone from the stock's 55-tone table (OpenPMR keeps the tenth of a hertz where the stock cuts to whole Hz), the FM path edge at 28 MHz in place of 17 MHz with a 200 ms wait, DIGI keyed like SSB, and a power loop for FM from 28 MHz. SAM stays refused. V/UHF key-ups are still refused while their drive values are unconfirmed. Built and tested on a computer; no key-up tried. <!-- TX -->
- `tools/swd/run.py store-check` (read only) judges the channel store with the firmware's own checks, and reads the new layout too.
- Research that changed nothing else, in `docs/reports/`: what eight stock CAT commands do, the stock's expander bits, the stock's region byte and its Mic/Line Select, and the frequency set's exp 3 bit.

## 1.0-beta1-test.10 - 2026-12-10

The tenth build for testers, not a release. Its main purpose: a tester's radio on test.9 drew current on HF with no power out, and this build carries a change that may fix it. Whether it does is not known yet, since nothing has keyed on a radio with it. Changes since test.9:

- On HF, a key-up by the mic's PTT or by the paddle no longer raises PA9, the line for the V/UHF transmit side. The newer stock firmware (V3.7.7) doesn't raise it there; V3.7.2 did, and test.9 copied that. A test.9 radio keyed in SSB drew 0.3 to 2.9 A with 0 W on the tester's outside meter. V/UHF key-ups still raise PA9, and the unkey lowers it. Built, and tested on a computer (8 new checks fail with the old value). Not keyed on a radio: whether the current with no power out is fixed is not known. <!-- TX -->
- The PA key's panel has one row, "Power step", 1 to 25, and it sets the real step, as the app and CAT 0x28 do. Before, the radio's own keys couldn't change the step. Over the link the step set, read back and was put back on the radio (5, 8, 5). Not tried from the radio's keys by a person. The panel's Range and Drive rows and the PA key's hold are gone (see the last item). <!-- TX -->
- USB control: from the USB cable a client gets control at once, with no question on the radio. "USB control" is a new setting (Links group) with "Allow" by default, on USB only: Bluetooth and the other links keep the on-radio prompt, and every TX rule still applies. It survives a restart: the app and `tools/rx-trial.py` open the link again and ask for control by themselves. On the radio, control came back 4.8 s after a reset with no prompt. The status strip shows "USB CTL" or "BT CTL" while a client holds control. To go back to the prompt, set "USB control" to "Ask on the radio".
- Every decoder can be chosen from a client: a "Mode" settings row (Modes group) does what the Mode key does, so each decoder comes on with its mode. The web app has a "Decoder mode" list beside Mode. Over the link on the radio (receive only), the RTTY and FT8 rows ran clean; PSK31, APRS and NAVTEX showed no decode (no signal heard or none decoded: not known which).
- Modes by CAT and the link: AM was dropped by both and now applies. The link dropped NFM without "FM on Mode", and USB or LSB against the LSB/USB auto side, which CAT applied; both routes now follow one rule. The link read DIGI-L back as DIGI-U, and a change between them did nothing: fixed. On the radio, every mode set and read back by CAT and by the link, at 14.200 and 3.503 MHz, receive only: 0 failures. WFM, PKT and DMR (CAT 5, 8, 9) have no radio mode and are ignored, as before.
- A refused key-up keeps its first reason: after UHSDR's frequency check or TX disable refused, a later check could replace the reason on the screen and the links. Nothing keyed either way. Built and tested on a computer.
- Handset volume (Settings) now sets the front handset's volume. Its default is 64 (was 73); a store that holds the old default loads 64 once. Built and tested on a computer; I haven't listened to it.
- CW practice (Settings): with it on, in CW and in receive, the paddles key a keyer of our own and sound at the sidetone pitch, with no transmit. While it is on, every key-up is refused ("TX off: CW practice", code 60). Built and tested on a computer.
- Signal in dBm (Settings): the S label shows dBm, or dBm per Hz. Built and tested on a computer.
- Apps shown (Settings): "used ones first" orders the Apps screen by how often each app was opened, and the order survives a restart. Built and tested on a computer.
- PTT on RTS (Settings), off by default: with it on, the USB serial RTS line keys through the same TX rules and protections as CAT (TX lock, watt limit, SWR trip), and the radio unkeys when RTS drops, the port closes or a link starts (HELLO). Built and tested on a computer; no key-up tried. <!-- TX -->
- Rows removed because they drove nothing, listed in `development/hidden-settings.md`: Frequency font (OpenPMR draws the frequency in one 28 px font, and the stock firmware has no such setting); and the PA panel's Range and Drive (OpenPMR has no power range, since CAT 0x2C only scales the next CAT 0x28; the drive follows the stock's rule at the step).

## 1.0-beta1-test.9 - 2026-12-09

The ninth build for testers, not a release. TX Lock is on in this build when your radio has no TX Lock setting saved yet. Changes since test.8:

- Three new apps. A-CALL sends a stored text in CW, RTTY or PSK31 (8 slots, a count and a delay in its Settings group; any key, PTT or a refusal stops it). RADIO is the broadcast FM receiver: the knob steps 100 kHz, up and down seek, left and right set the volume, keys 1 to 9 and 0 call presets 1 to 10 and a long press stores one; it has no RDS. MUSIC plays Bluetooth music: a press turns it on and off, the knob sets the volume, and it ends by itself when you key up
- A-CALL's texts are typed on the keypad (multi-tap, digits and predictive entry with the radio's own word list), and the web app's CW presets are the same eight slots
- Power on the PMR-171 is a step from 1 to 25, as the stock firmware sets it, in place of UHSDR's five watt levels. A new setting starts at step 5. The step shows on the main screen ("PA L 7"); Settings › Transmit has it as Tune power. Steps are not watts: the one reading so far is full power on 40 m (last item). <!-- TX -->
- A watt limit, on by default: if the forward power stays over 21 W on HF (below 100 MHz) or 6 W on VHF and UHF for 25 readings in a row, transmit stops, as it does for the SWR trip. Both limits are settings, 1 to 50 W, next to the SWR trip. <!-- TX -->
- The link carries the power step (protocol 1.6) and a TX state message at 5 Hz while keyed. <!-- TX -->
- A refused key-up says why: every TX policy, protection and other refusal has its own text and code, and the main screen shows a TX mark. <!-- TX -->
- The wired mic PTT is read, the TX path switches by band as the stock firmware does, and a key-up is refused while a band's values are not known. A move to another band while keyed unkeys. On key-up the radio sets the transmit frequency as the stock does. HF drive values are filled in; VHF and UHF still refuse. RF has since been seen on 40 m only (last item). <!-- TX -->
- GPS app: a compass. The radio probes the three sensor modules the stock firmware knows and shows heading, with pitch and roll under it; with no module it shows the GPS course when moving. Whether this radio has the module fitted isn't known
- ABOUT: the knob picks a line, and a picked line too long for the screen scrolls
- Settings: GPS, APRS beacon and KISS TNC (group 7) and Crypt and hopping (group 10) are in the Settings app, and UHSDR's old menu is out of the build on the PMR-171. Settings can have more than 255 rows, and the web app shows every group the radio lists, A-CALL and Broadcast FM included
- Black boxes over the scope while the app's control question or a link panel was up are fixed; GPS, HFSS, APRS and MUSIC screens no longer redraw over the key line
- The PA temperature is read by OpenPMR's own code, and start-up shows a "PA temperature" row (ok, or failed in red). UHSDR's old LO temperature probe no longer runs on the Bluetooth module's lines
- The battery voltage is coloured by level, from the stock firmware's levels and a 4-cell pack's
- JS8: CQ and HB lines are built and shown as JS8Call's heartbeat frames
- For owners of other models: `development/hw-dump/hw_dump.py` reads a radio's flash, RAM and registers over SWD, read only, so you can send us a hardware dump (see `development/README.md`)
- More of UHSDR's old code is out of the build, and bank 1 has more room for what comes next
- Channels store a power step from 1 to 25. Recalling a channel applies its step; a channel with no step keeps the main screen's. A channel an older build saved with a power level reads as a step (minimum and 1 W as 1, low as 2, medium as 6, full as 25); an older build reads this build's step as a level not above it. The web app's channel view, bulk edit and CSV carry the step. A new channel made over the link starts with no extras from an old one. Built and tested on a computer
- The start-up checks come from our own table for each model, with a "clock synth" row and a "TX calibration" row on the PMR-171. UHSDR's PA bias code and its text printing are out of the build, and messages are drawn in our font. Built and tested on a computer
- Setting the mode by CAT: USB and LSB take effect at any frequency (below 10 MHz USB was dropped silently), NFM takes effect, and a mode change is ignored while keyed. Built and tested on a computer
- The TX IF comes from the radio's own calibration store, read at start-up and checked. A fixed 45 MHz gave no RF. <!-- TX -->
- Key-ups are decided by our own rules above 32 MHz. Refused with their own reasons: 2 m and 70 cm (57, "TX off: V/UHF drive not known"), FM from 17 MHz (58, "TX off: FM >17 MHz not known"), and from 60 MHz up unless the radio read that band's meter factor from its store (59, "TX off: meter cal not known"). Built and tested on a computer. <!-- TX -->
- First RF, on 9 Dec 2026, on 40 m only (FM and USB, the antenna through the tuner, no dummy load): at full power about 1.2 to 1.3 W forward by the radio's own meter, SWR about 1.5, against about 21 W from the stock firmware on my meter. A known bug, cause not found. The radio's own power and SWR readings aren't checked against an outside meter yet. Other HF bands and 6 m USB below 60 MHz are not yet tried; VHF and UHF are the next build's work. <!-- TX -->
- DMR: groundwork only, tested on a computer (the packet layer and call logic for the DMR module); nothing to use yet
- The start that first reads your radio's calibration now keeps it. Before, that one start ran on default calibration values (the S-meter read about 25 dB high) and saved them over it, until the start after.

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

- TX keying added in this build: PTT, CAT and the app key up through the TX rules and the protections (SWR trip, PA temperature, supply, TX timer). Correction, 9 Dec 2026: this line first said TX works. It doesn't yet: no build so far has sent RF on the test radio, and the fix is still being found. The radio's own tuner stays off until its relays are tested: holding TUNE says so.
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
- Channel sets: CB, marine VHF, MURS, FRS/GMRS and 2 m and 70 cm calling channels by region, loaded at first start.

## 1.0-beta1-test.1 - 2026-12-04

The first build for testers, not a release. The tester guide that comes with it says what it holds, how to install it, how to go back to the stock firmware, and the known issues. TX Lock is on in this build.
