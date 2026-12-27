# 9. When something goes wrong

## Known issues

The full list for test.16 is [docs/known-issues.md](../known-issues.md): 45 items in six groups (transmit and power; the tuner and keyed changes; channels, settings and the link; receive, modes and the apps; what test.14 added; what test.15 added), each with what to do and, where there is one, the pull request that fixes it. [Chapter 10](10-what-it-doesnt-do-yet.md) lists what is missing and what is coming.

## The settings store's warnings

From test.14. The radio shows these at start. With the first four, TX stays off. Switch off and on before anything else. <!-- TX -->

| What you see | What it means | What to do |
|---|---|---|
| "STORE DAMAGED, TX OFF" | The newest copy of the store failed its check. Nothing in it is used, moved or erased. | Reset store (a row in SET; a short RIGHT confirms, and the radio restarts). Its confirm says what is lost. Don't put an older build over it: that can erase what is in the store. <!-- TX --> |
| "STORE CLOSED, TX OFF" / "SWITCH OFF AND ON" | The radio crashed on two starts in a row. | Switch off and on: nothing is lost. Reset store is for when it closes again, and it erases the key slots too. <!-- TX --> |
| "STORE READ ONLY, TX OFF" | Another build wrote the store and this one can't write to it. | Install that build again to keep it. Reset store erases its channels, settings and keys. <!-- TX --> |
| "STORE NOT MOVED, TX OFF: RESTART" | The move into the new store failed twice. The old copies are untouched. | Restart. If Reset store is offered, it erases the channels an earlier build saved (except what is in the app's backup) and keeps your settings and key slots. <!-- TX --> |
| "SAVE LOST: OLDER VALUE USED" (once) | One saved change failed its check, so the value before it is used. TX stays on. | Check your TX lock, power limit and other settings. <!-- TX --> |

After Reset store every key slot is usually empty, so a key you cleared doesn't come back: enter the ones you use again, and check your settings, TX lock and channels. <!-- TX -->

## The ones most likely to catch you first

| What you see | What to do | Item |
|---|---|---|
| The radio's power differs from an outside meter's | Check against an outside meter: set Power set by to Steps (Settings › Transmit), key 3 s each at steps 5, 10, 15 and 25 and send the pairs. <!-- TX --> | 1 |
| Steps 1 to 6 give little or no power on 40, 20 and 17 m | Choose steps by the outside meter. <!-- TX --> | 2 |
| The SWR reads high into a good load | Trust an outside SWR meter. <!-- TX --> | 5 |
| Narrow FM on 10 m from 28 MHz puts out about 15 W or more at any step | That is test.15 or older, with your voice from the microphone (any sound in test.14). Check your antenna and supply first, and try USB before FM. test.16 follows the power you set. <!-- TX --> | 4 |
| Voice in narrow FM on 6 m puts out a few watts at step 1 | Check your antenna and supply first, and try USB before FM. <!-- TX --> | 4 |
| "TX off: no calibration loaded" after the first install over stock | Turn the radio off and on again. | 17 |
| The radio's own tuner does nothing | It is off by default, and it hasn't matched an antenna on a radio yet. Use an external tuner. <!-- TX --> | 11 |
| WSJT-X or fldigi through Hamlib's own PMR-171 driver shows no S-meter, power or SWR | Use the app's rigctld server with Hamlib model 2. | 19 |

<!-- source: docs/known-issues.md -->

If you use an outside automatic tuner and transmit stops right after you key on a band it hasn't matched yet, the radio's SWR trip has ended that key-up while the tuner was still looking (about 0.3 s on 20 m). Let go and key again. On the one radio where this was seen, the second key-up held. <!-- TX -->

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
