# 8. The companion apps

There is one app, and it comes two ways: opened in your browser from files on your own computer (the web app), or built into a window of its own (the desktop app). Both control and update the radio over its USB-C cable. Linux comes first.

| App | State |
|---|---|
| Desktop app on Linux (`.deb`, AppImage) | works: connecting, control and the update have been seen on a radio |
| Web app in Chrome, Chromium or Edge | built; tested against the demo radio |
| Desktop app on Windows (`-setup.exe`, `.msi`) | to try: not signed, so expect a warning, and not yet tried on Windows |
| Web app in Firefox 151 or later | may work, untested |
| Mac, Safari, iPhone, iPad, Android | later |

<!-- source: README.md, web/README.md, docs/deferred-features.md -->

## Start it

- Desktop app: install the `.deb` or the AppImage from the Releases page.
- Linux, from the web files: run `./start-linux.sh`. It needs `python3`.
- Windows, from the web files: double-click `start-windows.bat`. Not yet tried on Windows, so tell the project if it fails.
- Or open `index.html` from disk in desktop Chrome or Edge (version 89 or later), with the `.js` files beside it.

The scripts serve the app to your own computer only and open it in Chromium, Chrome or Edge.

<!-- source: web/README.md, app/src/main.rs -->

## Connect

Press Connect radio, with control. On USB, control is allowed with no question by default. Settings › Links › USB control, "Ask on the radio", brings the question back. Bluetooth and other links always ask on the radio before they can change anything or transmit. Connect radio works only on a radio running OpenPMR.

To try the app with no radio, press Try the demo. The demo radio answers with made-up signals, and nothing goes on the air.

<!-- source: docs/tester-guide.md, web/README.md -->

## The bar and Hold to transmit

On a laptop, desktop or tablet one bar runs across the top: Radio, FT8, JS8, Text, CW and Pictures; Menu; the link state and the time in UTC; and Hold to transmit at the right end. Radio is the way back from anywhere. <!-- TX -->

Hold to transmit is also the one stop. While anything sends, the button fills red and names it, as in "Sending FT8. Stop", and a click or Esc stops it. Space or Enter on it only stops, and never keys. The page shows "Stopped" only when the radio confirms; if it doesn't within 3 seconds, it says the stop was not confirmed. <!-- TX -->

- When something this page didn't start has the radio transmitting, the button says "Keyed elsewhere. Stop". It ends an A-CALL slot, an APRS packet, VOX and another program's text. It can't end the radio's own PTT, or a CW beacon the app didn't start: press PTT on the radio. What you start with the app's front-panel keys (FT8, FT4, JS8, WSPR and CW beacons, A-CALL, an SWR sweep) ends when the link to the app is lost; what you start by hand at the radio goes on. If the radio stays keyed, the page says "Still keyed: stop it at the radio". <!-- TX -->
- Stop and Esc also switch off the APRS beacon and JS8's automatic replies, and a Stop while VOX is on locks VOX. <!-- TX -->

<!-- source: web/README.md, web/txstop.js -->

## The Radio dashboard

The radio's screen, larger, with its keys around it.

- The status line has Mode, VFO, Filter, NR, NB, PA and the battery. Mode, VFO, Filter and PA open a small popup; NR and NB open the DSP section.
- Tune the frequency digit by digit: pick a digit, then use the wheel, a drag or the arrow keys. Typing a number opens the frequency box (7.074 is MHz, 7074 is kHz). A/B, A=B, Split, RIT and XIT are there too.
- The S-meter shows S units and dBm, and forward power and SWR while keyed. A click or tap on the spectrum tunes. <!-- TX -->
- The spectrum and waterfall: drag sideways to tune. Two fingers, the mouse wheel or the + and - keys zoom, from 48 kHz wide down to 3; 0 goes back to how it started. Tuning needs control, zooming doesn't. Over the USB cable the picture is fine enough to show a voice's separate harmonics. Over Bluetooth, with older firmware, on a device linked to a radio at home and while the radio transmits it is coarser. When a few thousandths of a second are lost on the way, the app fills them from what came before and after. <!-- TX -->
- Receive: Volume, RF gain, Squelch and Preamp (B holds RF gain to 48), then DSP and Scan. DSP has the radio's own DSP panel: NR with its type and strength, NB with its level and time, the notches with their frequency and width, and TONE. The radio runs no NR, notch or TONE in FM. If the radio's firmware is too old for a control, it is greyed out and a line says so. Changing anything needs control.
- Listen plays the radio's receive audio on your computer.
- Tune and Stop in the tuner section do what holding TUNE on the radio does, so Tune transmits unless a stored match fits. <!-- TX -->

### The front panel

The keys are drawn around the screen (under 40 rem it is its own view, Operate › Front panel). A key drawn dashed has no command on the link yet and says why. The number keys, MODE, BAND, RF, BW, AF, PA, MENU, the arrows and the knob act. Keys that open something only the radio's screen shows do so there. The app sends a short press only for keys 1 to 4 and PA, so A-CALL and TX lock aren't reachable from them. PTT here is the same as Hold to transmit. Turn the knob by dragging its ring or cap, with the wheel or with the arrow keys. <!-- TX -->

<!-- source: web/README.md, web/face.js, web/zoom.js, web/iq.js -->

## Menu and pages

Menu (or F9) opens twelve tiles, the first nine numbered: FT8 and FT4, JS8, Text modes, CW, Pictures, Spots, Satellites, Channels, Log, Settings, Radio and SWR sweep. Esc goes back.

| Page | What it does |
|---|---|
| FT8 and FT4 | Band activity, RX frequency and a Send box with Tx1 to Tx6, Auto sequence and Enable TX. A tap on a decode fills in the message and sends nothing. The page never sends on its own. <!-- TX --> |
| JS8 | Stations heard, traffic by group and #tag, inbox, a send box with heartbeat, CQ, SNR?, check-in and position lines, and Ask again for a lost frame. Automatic replies are off until you turn them on, and the radio sends none while the app has no control. <!-- TX --> |
| Text modes | RTTY, PSK, Olivia, Contestia, NBEMS forms, NavTex, DSC, Hell and APRS: the decoded text, a send line with macros (they only fill the line) and the APRS station list. <!-- TX --> |
| CW | The decoder's text, a send box and the keyer, and a Koch trainer that needs no radio. <!-- TX --> |
| Pictures | SSTV and weather fax, with a gallery kept in your browser <!-- TX --> |
| Spots and Satellites | POTA and WWFF activators (fetched when you press Refresh; Tune only receives; Spot me sends only when you press Send), and satellite passes with Doppler |
| Channels | Read, edit, move, import and export the radio's channels and memories, and add channels by region (below) |
| Log | QSOs, ADIF and POTA activation export |
| Settings | Every setting with its help, Back up and Restore, and This app (key list, other programs) |
| Radio | Connection, Update, GPS, SWR sweep and Encryption keys. [WSPR beacons](#wspr-beacons-from-the-app) have their own page. |

The keyboard: Space held transmits (not inside Dashboard); up and down tune one step; left and right change the step; M and F pick the next mode and filter; G types a frequency; C asks for control; `[` and `]` step through the dashboards; F1, F3 and F6 open Power, Filter and Mode. Keys don't act while a text box has focus. <!-- TX -->

On the SWR sweep page, **Sweep this band** sweeps the band the radio is on, and the curve is drawn point by point from edge to edge. The radio transmits for about 3 seconds, at the sweep's own power ([The SWR sweep's power](05-transmitting.md#the-swr-sweeps-power)). Press it again to stop; Esc, PTT at the radio and closing the page stop it too. If the radio can't sweep, its reason is shown. The app needs control of the radio, over the cable or Bluetooth: a paired device away from home can't start a sweep. With an older firmware the button is off. You can save a sweep, download it as CSV, open a CSV file, and draw saved sweeps over the one shown. <!-- TX -->

<!-- source: web/menu.js, web/nav.js, web/index.html, web/README.md -->

## Channels by region

1. On the Channels page press Read channels, then Channels by region.
2. Pick where you will use the radio. The radio's Region setting makes the first guess. You see that region's lists, then the ones used everywhere: CB, walkie-talkies, marine, weather and time, ham radio and aviation.
3. Tick a region, a type, a list or one channel. Lists for digital radios only, lists no longer in use and channels only one source gives start unticked. Find looks for a name or frequency.
4. Press Add to empty places, check the list, then Write to the radio (needs control). Your own channels are never written over, a channel you already have isn't added twice, and data channels such as marine 70 are set to be skipped in a scan.

The lists and their sources are in [world-channels.md](../world-channels.md). Tested in the demo, not on a radio.

<!-- source: web/README.md, docs/world-channels.md -->

## Channels from a file

Import on the Channels page reads a CSV saved by this app or by CHIRP into the table. Nothing goes to the radio until you write it. A row that says what the radio already holds isn't a change, so only the rows you edited are written.

The PMR-171 doesn't keep everything such a file can hold. A DCS code and a tuning step aren't written with a channel. Power is kept in watts up to 20 W or as a step, but not as another model's power level. After the import the page says what will be left out and for how many channels, and the list you check before writing says it beside each channel. Tested on a computer.

<!-- source: web/channels.js notKept, docs/protocol.md CHAN_INFO -->

## Your other devices

The desktop app can share its radio with your other devices, on the same network or a private network of your own. The other device runs the same app.

1. Open Settings › This app › My other devices and tick "Let my other devices use this radio". It is off until you do.
2. Pair at home, with both devices on the same Wi-Fi or cable network. Press "Add a device". On the other device, open Connection, My radio at home, type the address shown at home and the 8 digits, give it a name and press Pair. The code works once, for 5 minutes, and dies after three wrong tries. Somebody else on the network can use up those tries, so a code can die though you typed it right: show a new one.
3. A new device can listen: frequency, meters, waterfall, received text, channels and the sound. Tick "May tune" to let it change the frequency, mode, filter, volume and squelch.

Pairing works on the home network only, and no setting changes that. A device that comes over a VPN or a private network between your devices, from another network behind your router, or from the internet is refused, even with the right code, and the code stays good. The device says why. Where only the computer at home can tell, the app there says that one asked. It also says when connections by no device of yours hold the places for new ones; those that come from outside your home network share a few places of their own, so pairing at home still works beside them. If very many come at once, a new device may be turned away: press Pair again.

One way in from outside looks like home: a VPN that ends in your router, or a box or a program on another computer at home that passes a line on, when what comes through has an address of your home network. The code is the only guard there. Press "Add a device" only when you are about to pair, and "Put the code away" if you don't.

Two devices on one phone's hotspot count as together, but the one that makes the hotspot can't be one of the two. A computer that reaches its network through a virtual switch or a network bridge, as computers with virtual machines do, is refused too: use a plain Wi-Fi or cable connection for the pairing. When the computer at home has none, its app says so in place of the address and the code.

Once paired, the device can connect over your private network too. If the computer at home has another address there, type the radio's name and the new address under My radio at home on the device, leave the code empty and press Pair.

From then on, Connect on the other device offers the radio by that name. What isn't available from there says so: it works at the computer that has the radio. A line that breaks is tried again by itself, and so is one that ended because the app at home was closed or its computer restarted. One that a person ended at home isn't: the switch turned off, "Cut them off", or Remove.

Play, under "Listen in the app", plays what the radio at home hears. The sound is made small for the line. After a line that broke has come back, press Play again. It is up to a second late, more on a bad line than on a good one. "Sound" there has Normal and Better: Better loses less of weak signals and uses about 11 MB more an hour. FT8 decoded by a program on the other device misses some of the weakest stations, so for those read the radio's own decodes, which come over as text. No sound goes the other way: there is no microphone in this.

Stop works from every paired device, also one that only listens: it ends what the radio is sending, whoever started it. The app at home shows which device did and when, on every page, until you press Close. A PTT key somebody holds down on the radio itself may be out of its reach.

No device can start a transmission, tune the antenna, change any other setting, write channels, or restart, update or back up the radio. <!-- TX -->

A device that may tune can't while the radio at home is sending, during a firmware update, while a program is connected under Other programs, or while one of these is on: CW beacon, APRS beacon, KISS TNC, VOX, PTT by USB RTS. Both ends say which it is. A voice keyer loop or an automatic call that was running before you turned the switch on shows only at its next key-up; the device loses control then. <!-- TX -->

While the switch is on, the computer answers on every network it joins, a café's too. Only the devices you paired get in. They receive all the text the radio does, messages sent to you included.

While a device is connected, every page of the app says who. Turn the knob or change something on the radio itself, or press Ask for control in the app, and control is yours again. The device gets none for 5 seconds after a change on the radio, 60 seconds after a transmission started at the computer, and 125 seconds after one the radio made itself, by its PTT key, the voice keyer or an automatic call. The device shows how long is left. If nobody has changed anything at the computer for a minute, a device that may tune can take control. "Cut them off" ends every connection, and those devices stay out until you press "Let back in". Remove forgets a device for good. If you ever restore the app's files on this computer from a backup, look at the list of devices afterwards: one that you removed or cut off since the backup may be back on it.

### From another network, without a server

This part isn't in the app yet. It is written and switched off, and this section says how it will work once it is on, on Linux first. Windows is planned and has never been tried. <!-- far::FAR -->

The app at home gets a tick for each device, "May connect from away". It is off until you set it, and only a device paired with a version that has this at both ends can have it. The device hears of its tick from the computer at home: at once when it is connected, otherwise the next time it connects on the home network, so let it do that before you leave. From then on Connect on that device looks for the radio on the network it is on, and after 1.5 seconds from away as well. That takes about a minute at the most. The computer at home has to be on and awake, with the app open and sharing on.

- Whoever has a device with that tick, or a copy of its app's folder, can listen and tune from anywhere until you press Remove. If a device is lost or stolen, press Remove beside it at once: its way in ends there and then. While one is connected, its row says "Connected now, from away."
- No device can transmit from away, just as at home. <!-- TX -->
- The two find each other through BitTorrent's public lookup network. Strangers' computers there see the internet addresses of your computer and of your device, when each is there, and that it is OpenPMR that asks. They can't read what the two say, and they can't get in.
- The network you are on, at work, in a hotel or on a phone, sees that you use that lookup network and may block it. Then the device says that the lookup network did not answer, and it asks less often after about five tries.
- "Stay reachable from away" is 24 hours until you choose 6 hours, 7 days or Always. The time ends by this computer's clock, sleep included. "Always" has no end by itself: it lasts until you change it, over restarts too.
- On a phone network the computer at home may send up to 3,500 small packets to that network's address, to find the way in.
- Each search uses about 0.2 MB of mobile data. A device that finds nobody rests between its searches, five minutes in the end, and begins again at once on another network.

Both ends keep the last 50 tries in the file `remote-far-tries.txt`, in the app's own folder: when, how far each got, and how it ended. It holds no address, key or name, but the times show when you used it. Read it before you send it to somebody. Remove at home and Forget on the device delete it there.

After you restore the app's files from a backup, look at the list of devices: one that you removed since may be back, with its way in from away.

<!-- source: docs/reports/remote-link.md, docs/reports/remote-sound.md, docs/reports/far-road.md -->

## Inside Dashboard

The app's page can run inside Dashboard. It connects by itself. What it shows depends on where the radio is.

- **The radio on this computer's cable:** you can do nearly everything the app does. Change the radio's settings, change and write channels, set the power, RF gain, noise reduction, AGC, split, RIT and XIT, scan, start FT8 and JS8 decoding, set the clock and your own call and grid, receive pictures, and follow satellites. You can save and open files too: see below. The front panel is a picture there: the pale keys are pressed at the radio.
- **The radio at home, from somewhere else:** you can listen, tune, set volume and squelch, and read FT8.

With the radio on this computer's cable you can transmit there too: Hold to transmit, FT8, JS8, text, CW, pictures, WSPR and TUNE work as in the app. A message or a tune goes on when you open another page of Dashboard's; a held key ends. All of it ends at Stop, when the page closes, and when Dashboard closes or hangs. With the radio at home you can't transmit, and Hold to transmit shows only as a Stop while the radio sends. <!-- TX -->

Hold the key with a finger or the left mouse button. Inside Dashboard the keyboard starts no sending: the space bar doesn't transmit, and Enter in a send box or on a key sends nothing. Tap the key instead. In the app's own window they work. <!-- TX -->

**TX lock** has a key at the foot of every page; on a phone's width inside Dashboard it stands beside Hold to transmit. To turn the lock off, tap it, read the question, and tap again within 3 seconds. A quick double tap counts as one. Turning it on first stops what is being sent. The app's own window has the same key. <!-- TX -->

**Update**, with the radio on this computer's cable, writes the radio's firmware from the page. It backs up the radio first, then you tap Write. Leave the radio on until it says it's done: it goes on if you close the page or Dashboard, and carries on by itself when the cable is back. Pick the firmware with "Use another file": this page can't reach GitHub, and this too needs a Dashboard newer than its beta 8. The page refuses a firmware for another model, and it writes nothing while the radio sends or when its supply is too low. The page shows Update only for a radio whose firmware can be updated over the cable.

Encryption keys don't work there. Use the app for those.

**Files, with the radio on this computer's cable.** The same keys as in the app save and open the same files:

- Channels: Export CSV, Export for CHIRP, Import CSV, Import repeater list, Back up and Restore. Once you have read the settings too, Back up puts them in the same file.
- Settings: Back up and Restore.
- Log: Export ADIF, Import ADIF, Export POTA and Export Cabrillo.
- Pictures, SWR sweep and Satellites: save a picture, save and open a sweep, open a file of orbits.

Dashboard asks where a saved file goes. This needs a Dashboard newer than its beta 8. With an older one these keys are hidden, and a line says so.

A restore shows what it will change and waits for your tap. If the connection is lost, channel changes you haven't written are gone, and a line says how many.

VOX, the CW and APRS beacons, the KISS TNC and PTT by USB RTS are settings of the radio: they stay on when you close the page or Dashboard. Dashboard's Stop turns the APRS beacon off if something is being sent, as Stop on the page does. Between two beacons it leaves the setting on: Dashboard also says stop before the computer sleeps. To end the beacon then, turn it off in Settings. <!-- TX -->

With split, XIT or a repeater's shift on, Hold to talk on Dashboard's own Radio page sends where the radio sends, not on the frequency shown. A note names both. <!-- TX -->

## Other programs: the hub and rigctld

The desktop app owns the radio's USB link and shares it. It lends control to one holder at a time, and sends PTT off when whatever keyed the radio goes away. <!-- TX -->

It can also serve Hamlib's rigctld on 127.0.0.1, so WSJT-X, JS8Call, fldigi and loggers use the radio through the app. It is off until you tick "Let other programs on this computer use the radio" in Settings › This app. In the program pick Hamlib's "NET rigctl" with 127.0.0.1:4532. The radio's TX lock, TX range and protections apply. A program's key-up ends when it unkeys, disconnects, or has sent nothing for the quiet time you set (2 minutes by default; set a longer one for fldigi, which sends nothing while it transmits). The server has no password, so turn it off when nothing needs it. Built, not seen on a radio. The steps for each program are in [rigctld.md](../rigctld.md). <!-- TX -->

<!-- source: docs/rigctld.md, web/README.md -->

To write your own software, the radio's own protocol is in [protocol.md](../protocol.md). Programs written for the stock CAT commands use the same USB serial port; a few values they set, such as calibration, last only until the radio is switched off ([chapter 4](04-settings.md#8-links)).

## Update, back to stock, and the stock backup

Radio › Update writes OpenPMR to the radio, backing it up first ([chapter 2](02-install-update-back.md)), and can put Guohetec's stock firmware back ([chapter 2](02-install-update-back.md#going-back-to-stock)). The app asks in its own page before anything risky: Cancel has the focus and Esc is No.

The app tells you when there is newer firmware: when it connects, at most once a day, it asks GitHub for our newest release. This is on by default. Turn it off, or choose stable or testing, in Radio › Update. Nothing else leaves your computer, except the spot and satellite lists you open yourself and firmware you download from GitHub.

Radio › Connection can also read a radio still on the stock firmware into a backup file: model, region, settings and all 1000 channels. It only reads. Before you start, turn SET › TX-EN off on the radio, and any setting that lets the serial port's RTS line key PTT. Writing a backup back to a stock radio is planned, not built.

<!-- source: web/fwnotice.js, web/fwlib.js, web/index.html, web/README.md -->

## WSPR beacons from the app

The WSPR page is under Digital on a phone, and a tile in the menu on a wider screen. The radio sends the beacon; the app sets it up and shows what it does ([chapter 7](07-modes-and-apps.md#wspr-beacons) says what ends one). <!-- TX -->

1. Pick a band. The radio goes to WSPR on that band's frequency.
2. Press Set clock, unless the radio takes its time from GPS.
3. Save your call sign and grid, if the radio doesn't have them.
4. Pick the power (0.2 to 5 W), how often (one slot in 2, 3, 5 or 10) and for how long (1 to 24 hours).
5. Press Start beacons, or Send one. The app asks once, with the most power, frequency and time, and the radio starts when you press the button that says so.

The box at the top says whether it is waiting, sending or off, and why, with the last beacon's watts and SWR. Stop, the red button or Esc ends it at once. A beacon the app started also ends when the app closes, loses the link or gives up control, and it is never started again by itself. Tested against the demo radio, not on a radio. <!-- TX -->

## Safety in the page

While you hold transmit the app repeats PTT every quarter second, so if it crashes, the cable is pulled or a phone goes out of range, the radio unkeys within a second. The page lowers the serial port's RTS line as soon as the port opens and never raises it. Every key-up still passes the radio's own checks: the app can't remove any of them. <!-- TX -->

<!-- source: web/README.md -->

## Reports and the command line

If the radio crashed or restarted by itself, connect before you turn it off and press Radio › Connection › Save a report for the developers. You get a small text file to attach to a bug report, and nothing is sent. It has the firmware's name, the model, why it restarted, the last crash and transmission, temperatures, supply and settings-memory use. It has no calibration, call sign, position or keys.

Without the app, the `pmr171` command does the same from a terminal:

- `pmr171 fw update FW-NEW.bin` backs up, writes and checks, and carries on where it stopped.
- `pmr171 restart` saves the settings and restarts the radio. It refuses while the radio transmits or tunes.
- `pmr171 diag` prints what the report holds. `pmr171 diag --full` adds your radio's calibration and transmit frequency: don't post that one in public.

<!-- source: docs/protocol.md, pmr171/pmr171/cli.py -->
