# 9. When something goes wrong

Start with the [known issues](../known-issues.md): what you may meet, grouped by transmit, receive, digital modes, the app and updating, and what to do about each.

## If the radio won't start

- If the screen says OPENPMR RESCUE, the firmware crashed three times in a row. Write one that works over the USB-C cable ([chapter 2](02-install-update-back.md#if-the-firmware-keeps-crashing-the-rescue-screen)).
- After a failed stick update, turn the radio on with a good stick in, or hold the update key ([chapter 2](02-install-update-back.md#if-a-stick-update-fails)).
- If that fails, restore from your own backup over the debug link.

If the receiver hears nothing after a crash or a long stay on the rescue screen, hold POWER for 3 seconds to switch off, then turn it on. A restart or an update doesn't cure it.

<!-- source: docs/install.md, docs/known-issues.md -->

## Warnings about your saved settings

The radio shows these at start. With the first four, it doesn't transmit. Switch off and on before doing anything else. <!-- TX -->

| What you see | What it means | What to do |
|---|---|---|
| "STORE DAMAGED, TX OFF" | The newest copy of your saved settings failed its check. Nothing in it is used, moved or erased. | Run Reset store (Settings › System; a short ▶ confirms, and the radio restarts). Its confirm says what you lose. Don't put an older version over it. <!-- TX --> |
| "STORE CLOSED, TX OFF" / "SWITCH OFF AND ON" | The radio crashed on two starts in a row. | Switch off and on: nothing is lost. Run Reset store only if it closes again; it erases the key slots too. <!-- TX --> |
| "STORE READ ONLY, TX OFF" | Another version wrote the settings and this one can't write to them. | Install that version again to keep them. Reset store erases your channels, settings and keys. <!-- TX --> |
| "STORE NOT MOVED, TX OFF: RESTART" | Moving your settings to their new place failed twice. The old copies are untouched. | Restart. If Reset store is offered, it erases the channels an earlier version saved (except what is in the app's backup) and keeps settings and keys. <!-- TX --> |
| "SAVE LOST: OLDER VALUE USED", once | One saved change failed its check, so the value before it is used. You can still transmit. | Check TX lock, power and your other settings. <!-- TX --> |

After Reset store every key slot is usually empty, so enter the ones you use again, and check your settings, TX lock and channels. <!-- TX -->

## When transmit stops right after you key

With an outside automatic tuner on a band it hasn't matched yet, the radio's SWR trip may end that key-up while the tuner is still looking. Let go and key again. <!-- TX -->

For any other refusal, the screen says why ([chapter 6](06-protections.md#why-a-key-up-is-refused)).

## Report a problem

Send:

- a photo of the screen, with the serial number covered if it shows (the ABOUT page shows it);
- what you did, what you expected and what happened;
- the firmware name, from the ABOUT page;
- the radio model and its hardware version. If you have had the radio open, give the board's marking too, since the ABOUT screen doesn't show it;
- after a crash, the file from Save a report for the developers in the app ([chapter 8](08-the-app.md#reports-and-the-command-line)), saved before you turn the radio off.

Send it as a GitHub issue on the OpenPMR repository, post it in the OpenPMR group on Facebook, or join the SimpleX group (the link is in the README).

<!-- source: README.md -->

## Licence and source

OpenPMR is licensed GPLv3 or later. Each build's source is published with it.

<!-- source: README.md, docs/tester-guide.md -->
