Test build 1.0-beta1-test.9 (pre-release). It is an early build, tested on one radio, mine. Read [docs/tester-guide.md](https://github.com/picocryptfan/openpmr/blob/master/docs/tester-guide.md) first. TX Lock is on when your radio has no setting saved.

What changed since test.6 (test.7 and test.8 were built but never published):

TX-PENDING: the headline line for transmit: what works on the air in test.9, per the owner's key-up tests

New
- The radio's own tuner: short TUNE switches it on and off, a T on the main screen shows its state.
- Apps: ABOUT, GPS, FT8 (calls CQ and answers, at most 5 calls), TEXT, a frequency hopping screen, and APRS (receive only).
- Picking a mode turns its decoder on and tunes to its usual frequency (FT8 7.074 MHz, JS8 7.078 MHz, FT8 on 70 cm 432.174 MHz).
- Hold `.` for a carrier for tuning; any key, PTT or 30 s ends it.
- Battery voltage and seconds by the clock; the voltage is coloured red, yellow or green by level.
- The Links and Radio settings, Broadcast FM, the CW beacon and the Koch trainer are in the Settings app.
- JS8 CQ and HB lines go out as JS8Call's heartbeat frames.
- A question at start-up on a radio that isn't a PMR-171, with TX at your own risk.

Fixed
- The S-meter uses your radio's own calibration (it read 15 to 20 dB high in test.6) and the old UHSDR S-meter no longer draws over other screens.
- The power key's short press works; MENU and the knob press are separate keys.
- Noise reduction turns on from the DSP panel and the NR key; the noise blanker's default is stronger.
- The BK4819 chip gets every setting even while the screen is drawing.
- JS8 free text is no longer sent as a directed message to its first word, and 332 of 332 lines in a test set built from JS8Call's own code now build as JS8Call builds them.
- The app lists GitHub releases without a token.
- The SWR trip's lowest setting is 2, with no off.

Changed
- UHSDR's own menu is gone; Settings and Apps replace it. The scope and waterfall are drawn by OpenPMR's own code.
- The radio reads PA temperature on a timer of its own, and start-up shows a "PA temperature" row.
- The calibration is read on radios whose calibration chip has no type byte, and checked against a safe range. With none, the radio says "No calibration found: TX off".

Install: README § Installing, https://github.com/picocryptfan/openpmr#installing. Over the USB-C cable from the app, from the command line, or by USB stick. Keep a copy of your stock `FW-NEW.bin` first: it is your way back.

Not tested on the radio: everything marked built in README § Built, not yet checked on the radio, including the S-meter against a known signal, the battery colours, the new apps, the decoders on the air and the tuner's relays. JS8 has never decoded a real signal on the radio.

Known bugs:
- Right after an update the app can show one "did not answer HELLO" line before it connects.
- On the Apps grid, the help line was cut off in test.6; fixes since are not yet seen on the radio.
- The JS8 word list is capped at 10,800 words, so a word outside it shows as "?".
- I found no chip answering where the extra memory chip (NOR flash) should be.
- Crypt and hopping isn't in the Settings app yet.
- Some frequencies show birdies, and the waterfall shows marks while you tune.
- Outside the ham bands (CB, marine and the like), TX power is about 5 mW, because UHSDR's old band table still sets the power there (from the code, not seen on the air).
TX-PENDING: the known bugs about the tuner and TX, settled after the key-up tests

The files:
- `FW-NEW.bin` and `manifest.json`: the firmware, for the stick, the app or `pmr171 fw update`.
- `OpenPMR_0.1.0_amd64.deb` (Debian, Ubuntu) and `OpenPMR_0.1.0_amd64.AppImage` (any Linux): the app, with this firmware built in.
- `OpenPMR-1.0-beta1-test.9.zip`: the tester package.
- The source archives (`pmr171-open-source-<commit>.tar.gz`, `pmr171-uhsdr-<commit>.tar.gz`) and `SHA256SUMS`: the source of everything here (GPLv3).

Report problems as an issue here, with a photo of the screen, what you did, and the firmware name from the About page.
