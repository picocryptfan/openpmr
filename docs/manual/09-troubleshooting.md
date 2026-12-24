# 9. When something goes wrong

## Known issues

The full list for the 1.0 candidate is [docs/known-issues.md](../known-issues.md): 26 items in five groups (transmit and power, the tuner and keyed changes, channels, settings and the link, receive and modes, the apps), each with what to do and the pull request that fixes it. [Chapter 10](10-what-it-doesnt-do-yet.md) lists what is missing and what is coming.

The ones most likely to catch you first:

| What you see | What to do | Item |
|---|---|---|
| The radio's power reads far below what an outside meter shows | Check against an outside meter: turn on Low power (Settings › Transmit), key 3 s each at steps 5, 10, 15 and 25 and send the pairs. <!-- TX --> | 1 |
| Steps 1 to 6 give little or no power on 40, 20 and 17 m | Choose steps by the outside meter. <!-- TX --> | 2 |
| The SWR reads nothing, or too much, into a known load | Trust an outside SWR meter. <!-- TX --> | 5 |
| FM on 6 m from 30 MHz puts out several watts at step 1 (on 10 m too, before pull request #318) | Check your antenna and supply first, and try USB before FM. <!-- TX --> | 4 |
| "TX off: no calibration loaded" after the first install over stock | Turn the radio off and on again. | 17 |
| On test.11, a recalled channel comes up in the wrong mode | Check the mode after recalling. Fixed since test.11 (#98, #108), not in that build. | 15 |
| The radio's own tuner does nothing | It is off by default, and it hasn't matched an antenna on a radio yet. Use an external tuner. <!-- TX --> | 11 |
| WSJT-X or fldigi through Hamlib's own PMR-171 driver shows no S-meter, power or SWR | Use the app's rigctld server with Hamlib model 2. | 19 |

<!-- source: docs/known-issues.md -->

## If the radio won't start

- If the screen says OPENPMR RESCUE, the firmware crashed three times in a row: write one that works over the USB-C cable ([chapter 2](02-install-update-back.md)).
- After a failed stick update, see [chapter 2](02-install-update-back.md): turn the radio on with a good stick in, or hold the update key.
- If that fails, restore from your backup over the debug link.

<!-- source: docs/install.md -->

## Report a problem

Send:

- a photo of the screen, with the serial number covered if it shows (the ABOUT page shows it);
- what you did, what you expected, and what happened;
- the firmware name, from the radio's ABOUT page;
- the radio model and its hardware version;
- after a crash, the file from Save a report for the developers in the app ([chapter 8](08-the-app.md)), saved before you turn the radio off.

Send it as a GitHub issue on the OpenPMR repository, post it in the OpenPMR group on Facebook, or join the SimpleX group (the link is in the README).

If you've had your radio open, say the board's marking as well as what the ABOUT screen says. The stock firmware doesn't report the board's version correctly.

<!-- source: README.md -->

## Licence and source

OpenPMR is licensed GPLv3 or later. Each build's source is published with it, as two archives and a `SHA256SUMS` file: the project and the UHSDR fork it is built on.

<!-- source: README.md, docs/tester-guide.md -->
