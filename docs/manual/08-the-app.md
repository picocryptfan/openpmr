# 8. The companion apps

There is one app page, `web/`, and it comes two ways: opened in your browser from files on your own computer (the web app), and built into a window of its own (the desktop app). Both control and update the radio over its USB-C cable. Neither needs a server on the internet. Linux is first.

| App | State |
|---|---|
| Web app, in Chrome, Chromium or Edge | built. Its start-up error in test.10 was fixed in test.11. Whether test.11's web app was run on a radio is not known. The pages are tested against the demo radio and in a stand-in page. |
| Web app in Firefox 151 or later | built; untested |
| Desktop app on Linux (`.deb`, AppImage) | works. Connecting, the "allow control?" question and control were seen on a radio, and so was the update from it (6 and 7 Dec 2026). Its other pages are built, not seen. |
| Desktop app on Windows (`-setup.exe`, `.msi`) | to try. Built by GitHub from the same source and not signed, so expect a warning from Windows. Not tried on Windows yet, and neither is the Windows start script. |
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

New in test.13, built (pull request #161): the page can read a radio still on the stock firmware, over its USB-C port, into a backup file. It reads the model, the region, 30 audio, receive and CW settings, and all 1000 channels (frequencies, modes, tones, the first 12 letters of each name and the DMR fields). It only reads. Before you start, turn SET › TX-EN off on the radio, and any setting that lets the serial port's RTS line key PTT: opening a port can raise RTS for a moment, and the page sets RTS low as soon as the port opens. Open a saved backup from the same section. Whether this has been tried on a stock radio is not known.

Writing a backup back to a stock radio is later: planned, not built.

<!-- source: web/index.html (stock-backup), web/README.md, git log 2396c404, 8d34aa73 -->

## What it does

Each line is built unless it says otherwise.

- Control strip: the dial, Mode, Sideband, Filter, Power, the meters and Hold to transmit in one strip, at the top on a laptop and at the bottom on a phone. Control from the desktop app was seen on a radio. <!-- TX -->
- Tune and Stop in the tuner section (from test.14): Tune does what holding TUNE on the radio does, so it transmits unless a stored match fits. Leaving the page ends a tune it started. <!-- TX -->
- VFO controls in the frequency box (from test.14): A/B, A=B, Split, and RIT and XIT up to 1200 Hz each way.
- Scan (from test.14): this band or the channels, up or down, with Skip and Stop.
- Listen (from test.14): the radio's receive audio over the USB cable, with the app's own volume and mute. It pauses while the app backs up the radio's flash, and says so.
- When another program shares the app's link, what it sends, tunes or keys ends when it leaves (from test.14). <!-- TX -->
- Preamp, A or B, beside RF gain under Receive. B keeps RF gain at 48 or less, and the app then shows the radio's new RF gain. The list appears only when the radio's firmware has the Preamp setting. Built, tested in the demo, not seen on a radio.
- Spectrum and waterfall, DSP, and a front panel that mirrors the radio's keys. R/X, NR, DSP and the point work from the app: R/X steps RIT, XIT and off at the offsets last on, and opens the RIT and XIT boxes when there is none yet; NR turns noise reduction on or off; DSP opens the DSP panel, and held turns the DSP off and back on; the point types in the app's frequency box, not in an entry begun with the digit keys. Turning XIT or RIT off from the app sets its offset on the radio to 0; the app keeps the offset until it disconnects. Power is drawn but off, because only the button on the radio turns it on again. BAND, MODE, BW, AF, RF, PA, MENU and the digits open something only the radio's own screen shows. Built, tested in the demo, not seen on a radio. A hold on keys 1 to 4 on the app's front panel starts an A-CALL slot, which can transmit. <!-- TX -->
- Settings: Read settings shows the radio's own list, with the same refusals. CW keyer, Clear tuner memory, Firmware update and Track satellite have a link to the app's own page in place of Run, and Reset store is on the radio only. A row marked "does nothing yet" is kept by the radio, but nothing uses it yet. Back up and Restore. The watt protection has no off in the app either.
- Update the radio, with a backup first ([chapter 2](02-install-update-back.md)). Works (seen on a radio, 6 and 7 Dec 2026).
- Channels: read the radio's channels, edit one, move one, export CSV and import one. Memories read and edit.
- Channels by region, on the Channels page: every known channel plan, ready to add ([all the lists and their sources](../world-channels.md)). Built, tested in the demo, not tried on a radio.
  1. Press Read channels, then Channels by region.
  2. Pick where you will use the radio. The radio's own Region setting picks the first guess. You see that region's lists, then the ones used everywhere: CB, walkie-talkies, marine, weather and time, ham radio, aviation. By type shows every list in the world instead.
  3. Tick what you want: a region, a type, a list, or one channel (press a list's number of channels to open it). A region starts with its lists ticked. Lists for digital radios only, lists no longer in use, and lists with a channel no second source confirms start unticked. Find looks for a name or a frequency in MHz, and while it holds something a tick covers only the channels it found.
  4. The foot shows how many empty places the ticks need, and how many the radio has. Press Add to empty places, check the list, then Write to the radio. Writing needs control.
  - Your own channels are never written over. A channel the radio has already is not added twice, one outside its range is left out, and when the places run out the rest are listed as left out. Data channels, such as marine 70, are set to be skipped in a scan.
- CW: the decoder's text, a send box with message buttons, and the Koch trainer, which needs no radio. Sending needs control.
- FT8 and FT4: a dashboard after WSJT-X's main window: the radio line, Band activity, RX frequency, an audio waterfall, and a Send box with Tx1 to Tx6, Next and Now, Auto sequence and Enable TX (standard and nonstandard messages, no free text from the page). A tap on a decode fills in the DX, the messages and the RX offset, and sends nothing, with Auto sequence on or off: Enable TX or a Now sends. The page never sends on its own. <!-- TX -->
- JS8: a dashboard with the stations heard and their status colours, traffic by group and #tag, the band's frames, a send box with heartbeat, CQ, SNR?, check-in, SITREP and position lines, and an audio waterfall. Words the radio shows as "?" read whole here, if the app was connected when the message came in; the Inbox tab shows the radio's own text. A message with a lost frame has Ask again (AGN?): it fills in the call and AGN?, and Send sends it. Automatic replies are off until you turn them on. The radio sends none while the app has no control. From test.14 they go off when you give control back, the radio takes it, or the link closes. With test.13's firmware they are on again when control comes back, so switch them off there when you are done. <!-- TX -->
- WSPR: starts and stops the beacons the radio sends by itself ([below](#wspr-beacons-from-the-app)).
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

The transmit button names what is sending and is its one stop: Space or Enter on it only stops, and never keys. The page shows "Stopped" only when the radio confirms the stop; when it doesn't within 3 s, the page says the stop was not confirmed. Olivia, Hell, RTTY and PSK stay on the button until the radio stops keying their text. The CW stop clears the radio's keyer with or without control. <!-- TX -->

From test.14, when something this page didn't start has the radio transmitting, the button says "Keyed elsewhere. Stop". Its Stop ends an A-CALL slot, an APRS packet, VOX, and text another program or link is sending. In A-CALL's pause between two calls the button says "Hold to transmit": press Esc to end it. With VOX on, a Stop while the radio transmits, or just after VOX sent, locks VOX until you turn it off and on again. A Stop can't end the radio's own PTT or a CW beacon that wasn't started from the app. If the radio stays keyed, the page says "Still keyed: stop it at the radio": stop it there. <!-- TX -->

From test.14, a Stop that ends or cancels something, by the button or Esc, also switches the APRS beacon off, so it doesn't transmit by itself afterwards. The page says how often it was on ("APRS beacon off, it was every 10 minutes"): set it again in Settings when you want it. Esc with nothing sending, waiting or keyed leaves the beacon as it is. Every Stop, Esc too, switches JS8's automatic replies off. Without control the page can't switch the beacon off, and says that it is still on. A Stop also works on a send the radio took more than a second to answer. <!-- TX -->

Gap: which pages were checked on a real radio, beyond connecting, control, settings read and the update, is not in the sources.

<!-- source: web/README.md, web/index.html, docs/tester-guide.md, docs/public/release-notes-test11.md, README.md -->

## WSPR beacons from the app

<!-- TX -->
Digital, WSPR. The radio sends the beacon; the app sets it up, starts it and shows what it does. Tested against the app's demo radio, not on a radio. [Chapter 7](07-modes-and-apps.md#wspr-beacons) says what a beacon is and what ends one.

1. Pick a band. The radio goes to WSPR mode on that band's WSPR frequency.
2. Press Set clock, unless the radio takes its time from GPS.
3. Save your call sign and grid, if the radio doesn't have them. FT8, FT4 and JS8 use the same ones.
4. Pick the power (0.2 to 5 W), how often (one slot in 2, 3, 5 or 10) and for how long (1 to 24 hours).
5. Press Start beacons, or Send one for a single beacon. The app asks once, with the most power it sends, the frequency and the time, and the radio starts when you press the button that says so. Cancel or Esc starts nothing. If the frequency changed while the question was open, nothing starts and the app says so.

The box at the top says what the radio does: waiting, with the time to the next beacon; sending, with the time left; or off, with why it stopped. Under it are the last beacon's watts and SWR by the radio's own meter. While a beacon can't start, the line under the buttons says why: TX lock is on, the clock is not set, or the app has no control, for example.

Stop, the red button in the bar or Esc ends it at once. An app that only listens can stop a beacon too, but not start one. A beacon started from the app also ends when the app closes, loads its page again, loses the link or gives control back. The app never starts it again by itself: after a reconnect, press Start beacons. With older or receive-only firmware the view says that the radio can't do it.

## Safety in the page

- The page lowers RTS as soon as the port opens, twice, because on Windows one call left it high until the port closed. It never raises it. Only PTT frames key the radio.
- While you hold transmit, the page repeats PTT every 250 ms from a background worker. If the repeats stop (a crashed tab, a pulled cable, a phone out of range), the radio unkeys within a second.
- Every key-up still passes the radio's own TX check. The page can't remove any of it. <!-- TX -->

<!-- source: web/README.md -->

## Earlier changes

New in test.14: a program too small for a receive-audio frame is refused (#96).

New in test.13: the app reconnects by itself when you plug the radio back in (#95), and the front panel answers the main button only, drawn from a table by model and variant (#99, #81).

<!-- source: pull requests #81, #95, #96, #99, CHANGELOG.md -->

## Save a report for the developers

If the radio crashed or restarted by itself, connect it before you turn it off, open Radio › Connection and press Save a report for the developers. You get a small text file to attach to your bug report; the page sends it nowhere. It holds the firmware's name and the model, why the radio last restarted, its uptime and last crash, the last transmission's length, step, watts, SWR, temperatures, supply and whole MHz, some counters, the receiver's mode, AGC, noise blanker and filter width, how full the settings memory is, and the time you saved the file. It has no calibration, callsign, position or keys. Turning the radio off loses the crash. Built, not yet tried on a radio; older firmware can't do it, and the page says so.

<!-- source: docs/protocol.md, DIAG_GET -->

## The command line

`pmr171 diag` prints what that file holds. `pmr171 diag --full` adds your radio's calibration words and the exact transmit frequency: don't post that one in public. `pmr171 diag --sector 14` prints the SHA-256 of one flash sector, worked out on the radio; sectors 14 and 15 hold your radio's own calibration, so their hashes are its alone. `pmr171 restart` saves the settings and restarts the radio, over the USB cable or Bluetooth; it refuses while the radio transmits or tunes. Over Bluetooth the radio first asks on its own screen, and the link drops with the restart: the command connects again and says whether the radio restarted. It never works for a guest or over a network. If the save fails, the radio doesn't restart; `--no-save` restarts it anyway. Built, not yet tried on a radio.

`pmr171 fw update FW-NEW.bin` updates a radio from a computer without the app. It backs up first, then writes and checks, and it carries on where it stopped if the cable comes out. Works (seen on a radio, 6 and 7 Dec 2026).

<!-- source: README.md, docs/tester-guide.md -->
