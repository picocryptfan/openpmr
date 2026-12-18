# 8. The companion app

The app controls and updates the radio over its USB-C cable. It runs in your browser from files on your own computer. It needs no install and no server on the internet. Linux is first. A `.deb` and an AppImage are on the release page.

## Start it

- Linux: run `./start-linux.sh`. It needs `python3`. It offers to install the rule the updater needs, in a password window.
- Windows: double-click `start-windows.bat`. It uses PowerShell and opens Edge. This script has not been tried on Windows yet, so tell the project if it fails. The WinUSB driver is needed only when the app updates through the chip's own updater, for a radio on a build before test.3 ([chapter 2](02-install-update-back.md)).
- Either script serves the app on your own computer only (127.0.0.1) and opens an app window in Chromium, Chrome or Edge, whichever is installed. If none is found, it prints an address to open yourself.

Use Chrome, Chromium or Edge. It was tested in Chromium. Firefox 151 and later may work and is untested. Safari and phones aren't supported yet. An Android app is planned.

Gap: the `.deb` and AppImage install steps aren't in the sources for this draft.

<!-- source: docs/tester-guide.md, README.md -->

## Connect

Press Connect radio, with control. The radio asks "Allow control?". From test.10, USB control is allowed by default on USB with no question. Bluetooth and other links still ask. Settings › Links › USB control, "Ask on the radio", brings the question back.

The app can't talk to a radio on the stock firmware yet. Backing up a stock radio from the app is in the works.

<!-- source: README.md, docs/tester-guide.md, docs/public/release-notes-test11.md -->

## What it does

- Control strip: the dial, Mode, Sideband, Filter, Power, the meters and Hold to transmit in one strip, at the top on a laptop and at the bottom on a phone. <!-- TX -->
- Settings: Read settings shows the radio's own list, with the same refusals. Back up and Restore.
- Update the radio, with a backup first ([chapter 2](02-install-update-back.md)).
- Lists you open yourself: park activation spots and satellite data. This is the only time the app goes online. Nothing else leaves your computer.

A knob turn from the app moves by every step it carries. One case of a knob turn failed in a radio check, and control can end during a key press sent from the app.

After an update, the app can show one "did not answer HELLO" line before it connects: the restarted radio takes about 2.5 s to answer. While the radio is muted, the app shows the volume as 0.

Gap: the app's other pages (logging, satellites, the keys) aren't described in the sources for this draft.

<!-- source: docs/tester-guide.md, docs/public/release-notes-test11.md, README.md -->

## The command line

`pmr171 fw update FW-NEW.bin` updates a radio from a computer without the app. It backs up first, then writes and checks, and it carries on where it stopped if the cable comes out.

<!-- source: README.md, docs/tester-guide.md -->
