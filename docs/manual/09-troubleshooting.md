# 9. When something goes wrong

## Known issues

From the README and test.11's release notes, as of 16 Dec 2026.

Transmit (see [chapter 5](05-transmitting.md)):

- The radio's power meter reads far below the real output until you set the Power meter scale. <!-- TX -->
- The radio showed no SWR where an outside meter read 1.9. <!-- TX -->
- CW gave about 10 W where FM gave 23 to 25 W at the same step. The cause isn't found. <!-- TX -->
- SSB hasn't been measured at full power, and which sideband it goes out on hasn't been checked on a receiver. <!-- TX -->
- Whether test.10's change to the PA9 line fixed the current a tester's radio drew with no power out is not known. <!-- TX -->
- The power, SWR and S-meter trims from your radio's calibration are shown read only, so a wrong imported trim can't be corrected from OpenPMR. <!-- TX -->

Everything else:

- The radio's own tuner can't tune yet.
- The USB audio panel drives nothing yet.
- The S-meter uses your radio's own calibration and isn't checked against a known signal. Noise reduction hasn't been listened to.
- Some frequencies show birdies, and the waterfall shows marks while you tune.
- Within 12 kHz of a filter edge, the receive filter is chosen by the radio's internal oscillator, not the signal's. Which it should follow isn't settled.
- A channel's power step can come back stale after an older build changes or saves over that channel.
- The sideband you pick for each digital mode is lost at power-off.
- The first start after installing over the stock firmware can fail to set up the settings store. Turn the radio off and on again.
- Whether your radio has a GPS or compass module is not known; without one the GPS app says "No GPS data".
- JS8 has never decoded a real signal on the radio.

<!-- source: README.md, docs/public/release-notes-test11.md, docs/tester-guide.md -->

## If the radio won't start

- After a failed stick update, see [chapter 2](02-install-update-back.md): turn the radio on with a good stick in, or hold the update key.
- If that fails, restore from your backup over the debug link.

<!-- source: docs/install.md -->

## Report a problem

Send:

- a photo of the screen, with the serial number covered if it shows (the ABOUT page shows it);
- what you did, what you expected, and what happened;
- the firmware name, from the radio's ABOUT page;
- the radio model and its hardware version.

Send it as a GitHub issue on the OpenPMR repository, post it in the OpenPMR group on Facebook, or join the SimpleX group (the link is in the README).

If you've had your radio open, say the board's marking as well as what the ABOUT screen says. The stock firmware doesn't report the board's version correctly.

<!-- source: README.md -->

## Licence and source

OpenPMR is licensed GPLv3 or later. Each build's source is published with it, as two archives and a `SHA256SUMS` file: the project and the UHSDR fork it is built on.

<!-- source: README.md, docs/tester-guide.md -->
