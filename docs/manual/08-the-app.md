# 8. The companion apps

There is one app page, `web/`, and it comes two ways: opened in your browser from files on your own computer (the web app), and built into a window of its own (the desktop app). Both control and update the radio over its USB-C cable. Neither needs a server on the internet. Linux is first.

| App | State |
|---|---|
| Web app, in Chrome, Chromium or Edge | built. Its start-up error in test.10 was fixed in test.11. Whether test.11's web app was run on a radio is not known. The pages are tested against the demo radio and in a stand-in page. |
| Web app in Firefox 151 or later | built; untested |
| Desktop app on Linux (`.deb`, AppImage) | works. Connecting, the "allow control?" question and control were seen on a radio, and so was the update from it (6 and 7 Dec 2026). Its other pages are built, not seen. |
| Desktop app on Windows | later. The build isn't scheduled, and the Windows start script has not been tried. |
| Desktop app on Mac | later. Last priority; nothing is built or signed. |
| Safari, iPhone, iPad, Firefox on Android | later. These browsers have no Web Serial. The plan is for them to reach the radio through a LAN page the radio serves, which is not built. |
| Android app | later |

<!-- source: README.md, web/README.md, app/tauri.conf.json, docs/deferred-features.md -->

## Start it

- Linux, from the web files: run `./start-linux.sh`. It needs `python3`. It offers to install the rule the updater needs, in a password window.
- Linux, desktop app: install the `.deb` or the AppImage from the Releases page. The app is the same page in its own window, with the radio's firmware built in.
- Windows: double-click `start-windows.bat`. It uses PowerShell and opens Edge. This script has not been tried on Windows yet, so tell the project if it fails. The WinUSB driver is needed only when the app updates through the chip's own updater, for a radio on a build before test.3 ([chapter 2](02-install-update-back.md)).
- Either script serves the app on your own computer only (127.0.0.1) and opens an app window in Chromium, Chrome or Edge, whichever is installed. If none is found, it prints an address to open yourself.
- The page also opens straight from disk: open `index.html` in desktop Chrome or Edge (version 89 or later), with every `.js` file beside it. Tested in headless Chromium on Linux.

Use Chrome, Chromium or Edge. Firefox 151 and later may work and is untested. Safari and phones aren't supported yet.

Gap: the `.deb` and AppImage install steps aren't in the sources for this draft.

<!-- source: docs/tester-guide.md, README.md, web/README.md, app/src/main.rs -->

## Connect

Press Connect radio, with control. The radio asks "Allow control?". From test.10, USB control is allowed by default on USB with no question. Bluetooth and other links still ask. Settings › Links › USB control, "Ask on the radio", brings the question back. A CAT or KISS program on Bluetooth asks on the radio too, before it can change anything or transmit; it can read the radio without an answer.

To try the app with no radio, press Try the demo. The demo radio is in the page and answers with made-up signals. Nothing goes on the air. Press Ask for control, then Allow on the demo radio's screen.

Connect radio works only on a radio running OpenPMR. With the stock firmware the radio doesn't answer, and after a second the page says so. That case hasn't been tried.

<!-- source: README.md, docs/tester-guide.md, docs/public/release-notes-test11.md, web/README.md -->

## Back up the stock radio

Since test.11, built (pull request #161): the page can read a radio still on the stock firmware, over its USB-C port, into a backup file. It reads the model, the region, 30 audio, receive and CW settings, and all 1000 channels (frequencies, modes, tones, the first 12 letters of each name and the DMR fields). It only reads. Before you start, turn SET › TX-EN off on the radio, and any setting that lets the serial port's RTS line key PTT: opening a port can raise RTS for a moment, and the page sets RTS low as soon as the port opens. Open a saved backup from the same section. Whether this has been tried on a stock radio is not known.

Writing a backup back to a stock radio is later: planned, not built.

<!-- source: web/index.html (stock-backup), web/README.md, git log 2396c404, 8d34aa73 -->

## What it does

Each line is built unless it says otherwise.

- Control strip: the dial, Mode, Sideband, Filter, Power, the meters and Hold to transmit in one strip, at the top on a laptop and at the bottom on a phone. Control from the desktop app was seen on a radio. <!-- TX -->
- Spectrum and waterfall, DSP, and a front panel that mirrors the radio's keys. A hold on keys 1 to 4 on the app's front panel starts an A-CALL slot, which can transmit. <!-- TX -->
- Settings: Read settings shows the radio's own list, with the same refusals. Back up and Restore. The watt protection has no off in the app either.
- Update the radio, with a backup first ([chapter 2](02-install-update-back.md)). Works (seen on a radio, 6 and 7 Dec 2026).
- Channels: read the radio's channels, edit one, move one, export CSV and import one. Memories read and edit.
- CW: the decoder's text, a send box with message buttons, and the Koch trainer, which needs no radio. Sending needs control.
- FT8 and FT4: a dashboard after WSJT-X's main window: the radio line, Band activity, RX frequency, an audio waterfall, and a Send box with Tx1 to Tx6, Next and Now, Auto sequence and Enable TX (standard and nonstandard messages, no free text from the page). A tap on a decode fills in the DX, the messages and the RX offset, and sends nothing, with Auto sequence on or off: Enable TX or a Now sends. The page never sends on its own. <!-- TX -->
- JS8: a dashboard with the stations heard and their status colours, traffic by group and #tag, the band's frames, a send box with heartbeat, CQ, SNR?, check-in, SITREP and position lines, and an audio waterfall. Words the radio shows as "?" read whole here, if the app was connected when the message came in; the Inbox tab shows the radio's own text. A message with a lost frame has Ask again (AGN?): it fills in the call and AGN?, and Send sends it. Automatic replies are off until you turn them on. <!-- TX -->
- Text modes: RTTY, PSK, Olivia, Contestia, NBEMS, NavTex, DSC, Hell and APRS on one page, with a switch for the mode, the text with the newest at the foot, a send line with macros (they fill the line; you press Send), and the APRS station list.
- SSTV pictures and weather fax views.
- NBEMS forms: ICS-213, radiogram and plain-text forms in flmsg's file format, sent through the radio's PSK sender. Not yet tried against flmsg itself. <!-- TX -->
- Log: QSOs, ADIF, and POTA activation export, one file per park and UTC day.
- Spots and tune links: POTA and WWFF activators from their public lists. Nothing is fetched until you press Refresh. Tune sets the frequency and mode for receive and never keys. Spot me (POTA) shows what goes to the POTA service and sends it only when you press Send. SOTA is left out for now.
- Satellites: pass tracking with Doppler, from a list you open yourself.
- GPS: the radio's position and clock, when it has a GPS.
- Keys: the radio's four key slots for Crypt. You enter a net name and a passphrase, make a key, and send it to a slot.
- SWR sweep: opens a sweep saved as CSV, or the made-up stand-in sweep, and draws SWR or return loss with the 2:1 band, the lowest point and the 2:1 and 1.5:1 bandwidths. Save sweeps in the browser, draw saved ones over each other and download CSV. Since test.11 (pull request #167). It sends nothing to the radio. Reading a sweep from the radio is coming: the firmware side is in open pull requests #160 and #166. <!-- TX -->
- Back up the stock radio, above.

Lists you open yourself (park activation spots and satellite data) are the only time the app goes online. Nothing else leaves your computer.

A knob turn from the app moves by every step it carries. One case of a knob turn failed in a radio check, and control can end during a key press sent from the app.

After an update, the app can show one "did not answer HELLO" line before it connects: the restarted radio takes about 2.5 s to answer. While the radio is muted, the app shows the volume as 0.

Keys in the web page: Space held transmits; the up and down arrows tune one step; left and right make the step smaller or larger; M and F pick the next mode and filter; G types a frequency (7.074 is MHz, 7074 is kHz); C asks for control; Esc stops whatever is sending, from any box. Space keys only while no button, key, link or box has focus. <!-- TX -->

The transmit button names what is sending and is its one stop: Space or Enter on it only stops, and never keys. The page shows "Stopped" only when the radio confirms the stop; when it doesn't within 3 s, the page says the stop was not confirmed. Olivia, RTTY and PSK stay on the button until the radio stops keying their text. The CW stop clears the radio's keyer with or without control. <!-- TX -->

Gap: which pages were checked on a real radio, beyond connecting, control, settings read and the update, is not in the sources.

<!-- source: web/README.md, web/index.html, docs/tester-guide.md, docs/public/release-notes-test11.md, README.md -->

## Safety in the page

- The page lowers RTS as soon as the port opens, twice, because on Windows one call left it high until the port closed. It never raises it. Only PTT frames key the radio.
- While you hold transmit, the page repeats PTT every 250 ms from a background worker. If the repeats stop (a crashed tab, a pulled cable, a phone out of range), the radio unkeys within a second.
- Every key-up still passes the radio's own TX check. The page can't remove any of it. <!-- TX -->

<!-- source: web/README.md -->

## Coming

In open pull requests, not in any build:

- The app reconnecting by itself after a replug (pull request #95), and the front panel's main button only, with pointer capture and a let-go when the panel is hidden (#99).
- The front panel drawn from a table by model and variant (#81).
- A refused client too small for a receive-audio frame, and the audio pausing during a flash backup (#96).

<!-- source: pull requests #81, #95, #96, #99 -->

## Save a report for the developers

If the radio crashed or restarted by itself, connect it before you turn it off, open Radio › Connection and press Save a report for the developers. You get a small text file to attach to your bug report; the page sends it nowhere. It holds the firmware's name and the model, why the radio last restarted, its uptime and last crash, the last transmission's length, step, watts, SWR, temperatures, supply and whole MHz, some counters, the receiver's mode, AGC, noise blanker and filter width, how full the settings memory is, and the time you saved the file. It has no calibration, callsign, position or keys. Turning the radio off loses the crash. Built, not yet tried on a radio; older firmware can't do it, and the page says so.

<!-- source: docs/protocol.md, DIAG_GET -->

## The command line

`pmr171 diag` prints what that file holds. `pmr171 diag --full` adds your radio's calibration words and the exact transmit frequency: don't post that one in public. `pmr171 diag --sector 14` prints the SHA-256 of one flash sector, worked out on the radio; sectors 14 and 15 hold your radio's own calibration, so their hashes are its alone. `pmr171 restart` saves the settings and restarts the radio, over the USB cable or Bluetooth; it refuses while the radio transmits or tunes. Over Bluetooth the radio first asks on its own screen, and the link drops with the restart: the command connects again and says whether the radio restarted. It never works for a guest or over a network. If the save fails, the radio doesn't restart; `--no-save` restarts it anyway. Built, not yet tried on a radio.

`pmr171 fw update FW-NEW.bin` updates a radio from a computer without the app. It backs up first, then writes and checks, and it carries on where it stopped if the cable comes out. Works (seen on a radio, 6 and 7 Dec 2026).

<!-- source: README.md, docs/tester-guide.md -->
