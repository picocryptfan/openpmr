# 8. The companion apps

There is one app page, `web/`, and it comes two ways: opened in your browser from files on your own computer (the web app), and built into a window of its own (the desktop app). Both control and update the radio over its USB-C cable. Neither needs a server on the internet. Linux is first.

The page is a dashboard: a bar across the top, the radio's own screen and keys on the Radio dashboard, and a dashboard of its own for FT8 and FT4, JS8, the text modes, CW and pictures. The page never scrolls: lists scroll inside their own box.

| App | State |
|---|---|
| Web app, in Chrome, Chromium or Edge | built. The dashboards are tested against the demo radio and in stand-in pages on a computer. They have not been seen on a radio. |
| Web app in Firefox 151 or later | built; untested |
| Desktop app on Linux (`.deb`, AppImage) | works. Connecting, the "allow control?" question and control were seen on a radio, and so was the update from it (6 and 7 Dec 2026). The dashboards, the hub and the rigctld server are built, not seen. |
| Desktop app on Windows | later. The build isn't scheduled, and the Windows start script has not been tried. |
| Desktop app on Mac | later. Last priority; nothing is built or signed. |
| Safari, iPhone, iPad, Firefox on Android | later. These browsers have no Web Serial. The plan is for them to reach the radio through a LAN page the radio serves, which is not built. |
| Android app | later |

<!-- source: README.md, web/README.md, app/tauri.conf.json, docs/deferred-features.md, docs/app-dashboard.md -->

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

Press Connect radio, with control. The radio asks "Allow control?". From test.10, USB control is allowed by default on USB with no question. Bluetooth and other links still ask. Settings › Links › USB control, "Ask on the radio", brings the question back.

To try the app with no radio, press Try the demo. The demo radio is in the page and answers with made-up signals. It starts with control held, so the mode list and every control work at once. A real radio starts listen-only and asks. Nothing goes on the air from the demo.

Connect radio, Try the demo, Disconnect and Theme are also in the foot of the menu (below).

Connect radio works only on a radio running OpenPMR. With the stock firmware the radio doesn't answer, and after a second the page says so. That case hasn't been tried.

The Mode list is shut until the page is connected and holds control. A line beside it says so: connect or Try the demo, then Ask for control. A pick the radio refuses shows the radio's own mode again, not the refused one.

<!-- source: README.md, docs/tester-guide.md, docs/public/release-notes-test11.md, web/README.md, pull request 272 -->

## The bar

One bar runs across the top of every page wider than 40 rem (a laptop, a desktop screen or a tablet), with:

- Radio, FT8, JS8, Text, CW and Pictures: the dashboards, in that order. Radio is first, in the same place on every page, and is the way back. Each dashboard has its own address, so the browser's back button and a reload work.
- Menu, which opens the menu (below).
- The link state and the time in UTC.
- Hold to transmit, at the right end, in the same place on every page. <!-- TX -->

Hold to transmit is also the one stop. While anything sends (a held PTT, FT8 or FT4, JS8, CW, Olivia, RTTY or PSK, NBEMS forms, SSTV) the button fills red and names it ("Sending FT8. Stop"), and a click or Esc stops it. The dashboards have no stop buttons of their own. Space or Enter on the button while it sends only stops, and never keys. The page shows "Stopped" only when the radio confirms the stop; when it doesn't within 3 s, the page says the stop was not confirmed. A tune and a radio keyed from somewhere else show on the button too, but the link has no stop for them, so it says so. Olivia, RTTY and PSK stay on the button until the radio stops keying their text. The CW stop clears the radio's keyer with or without control. <!-- TX -->

With touch, every button, field and list row is at least 44 px.

<!-- source: docs/app-dashboard.md, pull requests 273, 276, 292, web/index.html, web/nav.js -->

## The Radio dashboard

The radio's own screen, larger, with the radio's keys drawn around it.

- The status line has Mode, VFO, Filter, NR, NB, PA and the battery. Mode, VFO, Filter and PA each open a small popup under the line (mode and sideband, the step, the filter, power in watts); NR and NB open the DSP section. The line has no AGC, RIT or tuner state, since the link doesn't carry them yet.
- The frequency is tuned by digit: a tap or click picks a digit, the wheel or a drag over a digit tunes that digit, and with the frequency focused the up and down arrows tune the picked digit and left and right pick another. Typing a digit opens the frequency field: type MHz or kHz (7.074 is MHz, 7074 is kHz) and press Enter. Under the frequency are the VFO, the step and split.
- The S-meter reads S units with dBm beside it and the S9 mark. While keyed, Forward and SWR take its place. <!-- TX -->
- The spectrum and waterfall sit in the same box, with spot marks. A click or tap tunes.
- Receive: Volume (0 to 30, 0 is muted), RF gain (0 to 100) and Squelch (0 to 20, the FM squelch setting). They set the same values as the radio's Audio and RF and IF panels, and an open panel on the radio redraws when one changes from the app. Changing one needs control; without it the slider goes back to the radio's value. With preamp B the radio holds RF gain to 48 and the app shows its answer.
- DSP: noise reduction, noise blanker, notch and tone, when the radio has them.

<!-- source: web/screen.js, web/strip.js, web/index.html, docs/reports/ctl-rx.md, pull requests 274, 78, 272 -->

## The front panel

The keys are drawn from a table keyed by the radio's model and board, which the radio gives when you connect. The PMR-171 (model 6, board 0) has 15 keys left of the screen (Power, BAND, SPLIT, 1 to 9, PTT, 0 and the point) and 15 right (AF, RF, R/X, MODE, Up, TUNE, Left, MENU, Right, A/B, Down, NR, DSP, PA, BW), with the knob beside R/X. A radio with no row in the table gets no keys and a line naming its model and board; the TBR-119 and Q900 have no row yet. Before you connect, the page says to connect to see the keys.

- BAND, MODE, BW and PA show the radio's band, mode, filter and power.
- A key the link has no id for yet is drawn dashed, and says why when you hover: Power, SPLIT, R/X, A/B, the point, NR, DSP and TUNE. It does nothing. The keys that act are 0 to 9, MODE, BAND, RF, BW, AF, PA, MENU, Up, Down, Left, Right and the knob's press.
- Keys 1 to 4 and PA take a short press only from the app: their long press (the A-CALL slots, the TX lock) is not sent.
- PTT on the panel is the same code as Hold to transmit, with the same refusals, the same stop-first and the same release. <!-- TX -->
- The knob turns by a drag around its ring, an up or down drag on its cap, the wheel, or, with it focused, the arrow keys (Page Up and Page Down turn ten steps). A tap on the cap, or Enter or Space with the knob focused, is its press. The cap turns as you tune.

Under 40 rem the front panel is its own view, Operate › Front panel.

<!-- source: web/settings.js (PANELS), web/face.js, web/settings-ui.js, pull requests 285, 81, 99 -->

## The menu and its pages

Menu in the bar, F9, or Enter while the page doesn't hold control, opens the menu under the bar. It has 12 tiles, 4 by 3, the first nine numbered 1 to 9: FT8 and FT4, JS8, Text modes, CW, Pictures, Spots, Satellites, Channels, Log, Settings, Radio and SWR sweep. The arrows move; Enter, F9 or a tap opens the selected tile; 1 to 9 open that tile; Esc, F10 or a tap outside closes the menu. Hold to transmit and Space stay live beside it.

Pages open in the area under the bar, and Radio in the bar, or Esc, goes back. A page with several views has tabs for them:

- Spots and Satellites, Channels, and Log with Contest.
- Settings: Radio settings and This app. This app has the keys list and, in the desktop app, Other programs (Hamlib).
- Radio: Connection, Update, GPS, SWR sweep and Encryption keys.

Keys: F1, F3 and F6 open the Power, Filter and Mode popups. A digit starts a frequency. `[` and `]` step through the dashboards in the bar's order. Esc stops what is sending first, then closes a popup, then goes back to Radio. The older keys stay: Space held transmits, the up and down arrows tune one step, left and right make the step smaller or larger, M and F pick the next mode and filter, G types a frequency, C asks for control. Keys don't act while a text box has focus, and Space keys only while no button, key, link or box has focus. <!-- TX -->

<!-- source: web/menu.js, web/nav.js, web/index.html, docs/app-dashboard.md § 3 and § 5, pull request 275 -->

## FT8, JS8, Text, CW and Pictures

Each has its own dashboard with a radio line on top and an audio waterfall from 0 to 3000 Hz. Each is built, not seen on a radio.

- FT8 and FT4, after WSJT-X's main window: Band activity, RX frequency (calls to you on amber and marked "to you", your sends in red), and a Send box with DX call and grid, Tx1 to Tx6 each with Next and Now, Auto sequence, Hold TX frequency, the slot, Enable TX and Log QSO. Standard and nonstandard messages, no free text from the page. A tap on a decode fills in the DX, the messages and the RX offset, and sends nothing, with Auto sequence on or off: Enable TX or a Now sends. The page never sends on its own. <!-- TX -->
- JS8: the stations heard, with status colours and their words; traffic with tabs for all, each group, each #tag, band activity and the inbox; a send box with To, Send as per group, the message, and heartbeat, CQ, SNR?, check-in, SITREP and position lines. A message with a lost frame has Ask again (AGN?): it fills in the reply, and Send sends it. Automatic replies are off until you turn them on, and show as AUTO; after a reconnect the page shows the state the radio holds. <!-- TX -->
- Text: RTTY, PSK, Olivia, Contestia, NBEMS, NavTex, DSC, Hell and APRS on one dashboard, with a switch for the mode, the decoder's state, the text with the newest at the foot, a send line with macros (they fill the line; you press Send) and the APRS station list. NBEMS forms (ICS-213, radiogram and plain text, in flmsg's file format, through the radio's PSK sender) are here; not yet tried against flmsg itself. <!-- TX -->
- CW: tabs for CW and Koch practice. CW has the decoder's text, a send box and the keyer; presets fill the send line and never send. Sending needs control. The Koch trainer needs no radio. <!-- TX -->
- Pictures: tabs for SSTV and weather fax, the picture coming in and the gallery. <!-- TX -->

<!-- source: docs/app-dashboard.md § 4, pull requests 278, 279, 280, 282, 284, 292 -->

## Other pages

Each is built unless it says otherwise.

- Settings: Read settings shows the radio's own list, with the same refusals. Back up and Restore. The watt protection has no off in the app either.
- Update the radio, with a backup first ([chapter 2](02-install-update-back.md)). Works (seen on a radio, 6 and 7 Dec 2026).
- Channels: read the radio's channels, edit one, move one, export CSV and import one. Memories read and edit.
- Log: QSOs, ADIF, and POTA activation export, one file per park and UTC day.
- Spots and tune links: POTA and WWFF activators from their public lists. Nothing is fetched until you press Refresh. Tune sets the frequency and mode for receive and never keys. Spot me (POTA) shows what goes to the POTA service and sends it only when you press Send. SOTA is left out for now.
- Satellites: pass tracking with Doppler, from a list you open yourself.
- GPS: the radio's position and clock, when it has a GPS.
- Encryption keys: the radio's four key slots for Crypt. You enter a net name and a passphrase, make a key, and send it to a slot.
- SWR sweep: opens a sweep saved as CSV, or the made-up stand-in sweep, and draws SWR or return loss with the 2:1 band, the lowest point and the 2:1 and 1.5:1 bandwidths. Save sweeps in the browser, draw saved ones over each other and download CSV. It sends nothing to the radio. Reading a sweep from the radio is coming: the firmware side is in open pull requests #160 and #166. <!-- TX -->

Lists you open yourself (park activation spots and satellite data) go online only when you open them. Nothing else leaves your computer, except the daily firmware notice below.

A knob turn from the app moves by every step it carries. One case of a knob turn failed in a radio check, and control can end during a key press sent from the app.

After an update, the app can show one "did not answer HELLO" line before it connects: the restarted radio takes about 2.5 s to answer. While the radio is muted, the app shows the volume as 0.

Gap: which pages were checked on a real radio, beyond connecting, control, settings read and the update, is not in the sources.

<!-- source: web/README.md, web/index.html, docs/tester-guide.md, docs/public/release-notes-test11.md, README.md -->

## Tablet and phone

The page has a landscape frame and a portrait frame for a laptop, a desktop screen or a tablet, wider than 40 rem. The design checked both with a mouse and with touch emulated; a real tablet has not been tried. Under 40 rem the phone keeps its earlier layout, with a bottom bar of five tabs (Operate, Digital, Channels, Log, Radio), and none of the bar, the menu or the screen above. The phone is not part of the dashboard work yet.

<!-- source: docs/app-dashboard.md § 1 and § 9, web/nav.js, pull request 273 -->

## Other programs: the hub and rigctld

The desktop app owns the radio's USB link in a hub, and the page and other programs are its clients. It lends control to one holder at a time, passes PTT repeats through, and sends PTT off when the page or program that keyed the radio goes away or its repeats stop for 1 s. When the radio takes control back, everyone's control ends. The hub never keys the radio on its own. <!-- TX -->

The desktop app can also serve Hamlib's rigctld protocol on 127.0.0.1, so WSJT-X, JS8Call, fldigi and loggers use the radio through the app. It is off until you tick "Let other programs on this computer use the radio" in Settings › This app, Other programs (Hamlib), and it isn't in the web app (a browser page can't listen on a port). In the program, pick Hamlib's "NET rigctl" with the address 127.0.0.1:4532 (the port can be changed). Built, not seen on a radio; tested against Hamlib 4.7.2's `rigctl -m 2`.

- Reads (frequency, mode, meters) work while the app only listens. Tuning, mode changes and PTT need the app to have control.
- A program's PTT goes through the app's own PTT, so the radio's TX lock, TX range and every protection apply. A program's key-up ends when it unkeys, disconnects, or has sent nothing for the quiet time you set (2 min by default; fldigi sends nothing while it transmits, so set a time longer than its longest transmission, or Off). <!-- TX -->
- Not available: turning split on or off, changing VFO, the split mode, CWR and every other level and function.
- The server has no password, and any program or other user on the computer can tune and key the radio while it is on. Turn it off when no program needs it.

The program-by-program steps are in `docs/rigctld.md`.

<!-- source: docs/rigctld.md, docs/reports/app-hub.md, web/index.html, pull requests 220, 250 -->

## A notice when new firmware is out

Pull request #286, open, not in any build. When the app connects to a radio, at most once a day, it asks GitHub for our newest release and shows one line when that is newer than the release the radio reports, with a link to the update page and a button to hide it for that release. Nothing shows when you are offline or GitHub refuses. In Radio › Update, a tick box (on by default) and a choice of stable or testing set what is watched; unticked, GitHub isn't asked.

<!-- source: pull request 286, docs/reports/release-notice.md on its branch -->

## Going back to the stock firmware

Pull request #290, open, not in any build. Radio › Update has "Go back to the stock firmware", under the serial update. Back up first. Pick the maker's update file for this radio, a copy of sectors 1 to 9, or a whole 2 MB flash read. The app accepts only the maker's files it recognises, by size and SHA-256, for the connected model; another model's file, an unknown file and a file that reaches past sector 9 are refused. The list of recognised files is filled before release: until then every file is refused. The radio's own writer puts the file in sectors 1 to 9 with its usual checks (TX, battery, model, image); sectors 0, 10 to 15 and the serial EEPROM are never written. Then the radio restarts into the stock firmware, which doesn't answer the page, so the page closes the link. The app can't write to the stock firmware: the way back to OpenPMR is the USB stick ([chapter 2](02-install-update-back.md)).

<!-- source: pull request 290, web/dfu-ui.js on its branch -->

## Back up the stock radio

Since test.11, built (pull request #161): the page can read a radio still on the stock firmware, over its USB-C port, into a backup file. It reads the model, the region, 30 audio, receive and CW settings, and all 1000 channels (frequencies, modes, tones, the first 12 letters of each name and the DMR fields). It only reads. Before you start, turn SET › TX-EN off on the radio, and any setting that lets the serial port's RTS line key PTT: opening a port can raise RTS for a moment, and the page sets RTS low as soon as the port opens. Open a saved backup from the same section. Whether this has been tried on a stock radio is not known.

Writing a backup back to a stock radio is later: planned, not built.

<!-- source: web/index.html (stock-backup), web/README.md, git log 2396c404, 8d34aa73 -->

## Safety in the page

- The page lowers RTS as soon as the port opens, twice, because on Windows one call left it high until the port closed. It never raises it. Only PTT frames key the radio.
- While you hold transmit, the page repeats PTT every 250 ms from a background worker. If the repeats stop (a crashed tab, a pulled cable, a phone out of range), the radio unkeys within a second.
- Every key-up still passes the radio's own TX check. The page can't remove any of it. <!-- TX -->

<!-- source: web/README.md -->

## Coming

In open pull requests, not in any build:

- The app reconnecting by itself after a replug (pull request #95).
- A refused client too small for a receive-audio frame, and the audio pausing during a flash backup (#96).

<!-- source: pull requests #95, #96 -->

## The command line

`pmr171 fw update FW-NEW.bin` updates a radio from a computer without the app. It backs up first, then writes and checks, and it carries on where it stopped if the cable comes out. Works (seen on a radio, 6 and 7 Dec 2026).

<!-- source: README.md, docs/tester-guide.md -->
