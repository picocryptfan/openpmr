# The web app

One page that runs the radio from a laptop or phone: frequency, mode, filter and power, the meters, the spectrum and waterfall, and transmit while you hold a button. It talks to the radio over USB or Bluetooth with Web Serial, using the open protocol in [docs/protocol.md](../docs/protocol.md). Only a daily firmware check goes online, and it is on by default: when the app connects to a radio, at most once a day, it asks GitHub (api.github.com) for our newest release and shows one line when it's newer than what the radio runs. Turn it off under Radio › Update, in the Firmware to write box. Otherwise there is no build step and the page loads nothing from the internet, so it runs straight from disk, and later from the radio's own LAN page.

## Open it from disk
1. Get the `web` folder onto your computer: `index.html` and every `.js` file in it (Files, below), kept together.
2. Open `index.html` in desktop Chrome or Edge (version 89 or later) or desktop Firefox (151 or later): drag it into a window, or use File › Open File. The address bar shows `file:///` and the path.
3. Click **Try the demo** to run it against the demo radio, or **Connect radio** to pick the radio's serial port.

Tested in headless Chromium on Linux (`tools/web-smoke.js`). Edge and Firefox should work the same way but haven't been tried yet.

## The demo radio
The demo radio lives in the page (`demo.js`) and answers the way the protocol says the radio will, with made-up signals: a CW carrier, a voice signal and a few FT8-like tones every 25 kHz, new tones every 15 seconds. Nothing goes on the air.

1. Click **Try the demo**. The page starts listen-only: you can watch, but not tune or transmit.
2. Click **Ask for control** (or press **C**). A box labelled as the demo radio's screen asks whether to allow the page. On a real radio that question shows on the radio itself, for the person at the radio to answer.
3. Click **Allow**. Now tune with the arrow keys or the + and − buttons, click the spectrum to tune there, and change the mode, filter and power.
4. Hold **Hold to transmit** or the space bar. The demo shows 5.0 W forward power while keyed. Let go, switch tabs or click **Take control back** on the demo's screen, and transmit stops.

The demo refuses to transmit outside 1.8 to 54 MHz, 144 to 148 MHz and 420 to 450 MHz. Those ranges are made up for the demo; the real radio's limits come from its filters and PA.

## CW and the Koch trainer
The CW view shows the decoder's text as it arrives. Type in the box and press **Send**, or use a message button (CQ, Report, Locator, 73); set your callsign, grid, the next serial number and the speed under **CW settings**. Sending needs control, as transmit does. The page keeps the queue and hands the radio a word at a time, so **Clear queue** stops a long send after the word the radio has. The demo radio sends the text back as its decoder would, at the speed you set.

The Koch trainer needs no radio. Pick a lesson, press **Play lesson**, type what you hear and press **Grade**. At 90% the next lesson adds a character. Your settings and grades stay in this browser.

## FT8 and FT4

The FT8 panel shows when the radio decodes FT8 and FT4 (protocol 1.2, the FT8 cap). Pick FT8 or FT4 to start the radio's decoder, and set its slot clock from this device's clock, which should be right to within a second. Each slot's decodes (UTC, SNR, DT, audio offset, message) show at the end of the slot, newest at the top; CQ calls are in bold. The demo radio makes up a few decodes each slot, with callsigns like X1DEMO that no country issues.

With FT8 sending on the radio (cap bit 14) a send panel shows under the list. Save the station (callsign and grid; the radio reads it back), pick even or odd slots and the audio offset, then Call CQ, Answer on a CQ or call row, or Send once (standard and nonstandard messages only; free text can't be sent). Each send is one tap and the page never sends on its own. A line shows the run, the step, the watchdog's time left and why the last one stopped; the large Stop sending button stays in reach while the panel scrolls. A refusal shows the radio's reason, as "receive-only image" from firmware with no TX. The demo radio walks a made-up QSO with X7DEMO.

## JS8 (receive)

Shown when the radio has cap bit 17. Receive only for now: sending is a later job.

- **Decode** and **Clock offset**, then **Set**, send JS8_CTL: Off, Normal (15 s slots), Fast (10 s), Turbo (6 s) or Slow (30 s), and an offset of -5000 to 5000 ms added to the radio's JS8 slot clock (held until it restarts). Picking a submode turns FT8 and FT4 off. Both need control; the line below shows what the radio holds.
- **Messages to you**: the joined messages sent to the callsign saved on the radio (its FT8 STATION setting).
- **Messages**: every message joined from its frames (JS8_MSG), newest first, as FROM: TO TEXT; CQs in bold, a lost frame said so.
- **Heard**: the radio's activity, heartbeat and inbox tables (JS8_TABLE), with the time since each was heard. Asking for a table needs no control, and the page asks for one on connect, so a listen-only link gets the decodes too. **Read again** asks once more.
- **Frames**: each slot's frames as heard (JS8_LIST), 12 characters each, with dB, DT and Hz.

The demo radio has the cap: with a submode set it makes up one message a slot (a heartbeat, a CQ or a directed message) with callsigns X1DEMO to X6FAKE, which no country issues, and keeps the tables from them. The code is `js8.js` (the lists and session calls) and `js8-ui.js` (the panel); `test/js8.test.js` checks the payloads, the lists and the demo.

## NavTex, DSC and Hell

When the radio has the DECODER setting (config id 540), this view picks the decoder (off, NavTex, DSC HF, DSC VHF, Hell; it needs control) and lists what comes in, newest first: NavTex messages with their header and the characters lost, DSC calls by field (format, category, from, to, position, time), Hell as a strip of its columns. The demo radio sends a made-up record every 20 seconds once a decoder is on.

## NBEMS forms
The NBEMS forms section (`nbems.js`, `nbems-ui.js`) fills an ICS-213, a radiogram or a plain-text form in flmsg's file format and shows exactly what goes out: the form wrapped as flmsg and fldigi read it, with its 16-bit checksum, and its time on the air in PSK31, PSK63 and PSK125. Send gives it to the radio's PSK sender (TEXT_SEND target 3) a piece at a time as the queue has room; nothing goes out until you press Send, and Stop clears the rest. RTTY can't carry a form (no lower case or brackets). Wrapped forms found in any decoder's text show as the form, marked checksum good, bad or cut short, and Save file keeps flmsg's file. Not yet tried against flmsg itself.

## Update firmware (USB, not yet tried on the radio)
The Update firmware section writes our image over the USB cable through the chip's own updater (the STM32H7's ROM, DfuSe, USB id 0483:df11), with WebUSB: desktop Chrome or Edge, or Chrome on Android. The radio's update command arrives in a later image; until then only the SWD steps in `docs/device-runs.md` reach the updater.

1. **Pick the image file**: the page shows its size, the sectors it covers and the same checks as `tools/make-update.py`, and refuses an image that fails one.
2. **Connect to the updater**: the page uses only the alt setting named internal flash, and stops unless its layout reads 16 sectors of 128 KB.
3. **Back up the radio**: sectors 1 to 9 read back, kept in this browser and offered as a file. Save it.
4. Tick the box, then **Write and verify**: it erases only the sectors the image covers, writes all but the vector table, reads that back, writes the vector table last and reads it back. Only after a match does the radio restart.

It never erases or writes sector 0 (the bootloader), sectors 10 to 15 (settings and the radio's calibration) or the option bytes. If a step fails the page says what state the flash is in: write the backup file (it passes the same checks), or use the stock file on a USB stick (`docs/install.md`). The code is `dfu.js` (requests, guards, the write) and `dfu-ui.js` (the section); `test/dfu.test.js` runs it against a mock updater.

## Keys
| key | does |
|---|---|
| Space, held | transmit while held |
| ↑ ↓ | tune one step up or down |
| ← → | smaller or larger step |
| M, F | next mode, next filter width |
| G | type a frequency (7.074 is MHz, 7074 is kHz) |
| C | ask for control |
| Esc | stop transmitting |

## Spots and tune links
The Spots section lists POTA and WWFF activators from their public lists. Nothing is fetched until you press **Refresh**; **Every minute** then reads them once a minute while the page is in view. Filter by band, mode, source and age. **Tune** sets the spot's frequency and mode for receive, only once you have control, and never keys: CW to CW, SSB to LSB below 10 MHz (60 m and above to USB), AM and FM to themselves, FT8 and FT4 to DIG-U on the band's dial when the spot is within 3 kHz above it, RTTY to DIG-L, other data to DIG-U, an unknown mode to the frequency only. Transmit still passes the radio's TX range check. SOTA is left out for now (`docs/reports/spots.md`).

A link ending `#tune=<Hz>&mode=<m>` shows the frequency and mode and a **Tune** button; nothing changes until you press it. The frequency is a whole number of Hz from 100 kHz to 1 GHz; the mode is optional, one of the radio's modes or a spot mode. A bad value is refused and the reason shown. From POTACAT's idea (`docs/reports/potacat.md` § 4).

**Log** on a spot opens a new QSO with its call, frequency, mode and reference. Spots in the waterfall's span show as small call labels over it, filtered as the list is; a tap tunes as **Tune** does (receive only, with control, never PTT). **Spot me (POTA)** fills your call, park, frequency and mode, shows what goes to api.pota.app on **Check**, and sends it only on **Send**.

## Activations
Type your POTA parks (several at once), WWFF and SOTA references under the Log and press **Set for new QSOs**: each new QSO, typed or FT8, carries them as `MY_SIG`, `MY_SIG_INFO` and `MY_POTA_REF`, `MY_WWFF_REF`, `MY_SOTA_REF`; the other station's reference goes in `SIG`, `SIG_INFO` and `POTA_REF`, `WWFF_REF`, `SOTA_REF`. **Export POTA** saves one file per park and UTC day, named `call@park-yyyymmdd.adi`, and lists the QSOs in each, with a warning under 10 for the day.

## SWR sweep

Radio › SWR sweep shows a sweep's SWR or return loss across the band, marks the lowest point and the 2:1 band, and gives the 2:1 and 1.5:1 bandwidths. A point the radio could not read (forward power under 0.25 W) is left as a gap, never filled in. Save a sweep in this browser, tick saved ones to draw them over it and compare antennas, and download any of them as CSV (`frequency_hz,swr,return_loss_db`; an empty cell is a point not read). It opens CSV files with a frequency column that names its unit (Hz, kHz or MHz) and either an SWR column or forward and reflected power columns in watts. Reading a sweep from the radio comes later, with the link message for it: until then the page shows a made-up stand-in sweep, and it sends nothing to the radio. The code is `sweep.js` and `sweep-ui.js`; `test/sweep.test.js` checks the figures against the firmware's own test values (`firmware/test/test_sweepcalc.c`, from #160).

## What needs our firmware on the radio
**Connect radio** works only once the radio runs our firmware with the open protocol on its USB port (the `oproto-usb` job, not merged yet). With the stock firmware the radio shouldn't answer, and after a second the page says so. That case hasn't been tried, and how the stock firmware treats the RTS line hasn't been checked, so keep to the demo until our firmware is on the radio. Bluetooth comes after USB.

## Where it doesn't run yet
Safari, any browser on iPhone or iPad, and Firefox on Android have no Web Serial. The page says so and still offers the demo. Those browsers will reach the radio through the LAN page, served by the radio itself, which is planned and not built yet. See [docs/link-plan.md](../docs/link-plan.md) for the plan per platform.

## Safety
- The page lowers RTS the moment the port opens and never raises it, so opening the port can't key the radio. Only PTT frames key it.
- While you hold transmit, the page repeats PTT every 250 ms from a background worker. If the repeats stop (a crashed tab, a pulled cable, a phone out of range), the radio unkeys within a second.
- Every key-up still passes the radio's own TX check. The page can't remove any of it.

## Files
- `index.html`: the page.
- `oproto.js`: the protocol's codec: frames, payloads and the error and capability names, on the shared vectors.
- `link.js`: the session over a transport: HELLO, requests and their replies, PING, pushes as events.
- `demo.js`: the demo radio in the page, with made-up signals.
- `app.js`: the page's main code: connect, state, spectrum, PTT, memories, channels and CW.
- `memories.js`: memories: reading, editing, CSV in our columns and CHIRP's.
- `channels.js`: channels: range reads, edits in a working copy, bulk edits, sort, filter and the backup file.
- `settings.js`: the Settings and Panel views' logic: the radio's menu, steps and sets, search, backup, keys.
- `settings-ui.js`: the Settings and Front panel views on the page.
- `cw.js`: CW: macros, the Koch trainer's lessons and grading, the send queue.
- `ft8.js`: FT8 and FT4: the slot clock, the decode list, the station (read from the radio at connect) and sending.
- `ft8-ui.js`: the FT8 and FT4 panel.
- `decoders.js`: NavTex, DSC, Hell and APRS records, the APRS station list, grids and distances.
- `decoders-ui.js`: the decoders panel and the APRS station list; its grid comes from the radio's station.
- `gps.js`: the GPS summary, the position kept apart.
- `gps-ui.js`: the GPS section.
- `sweep.js`: the SWR sweep: SWR and return loss, the lowest point, the 2:1 and 1.5:1 bands (as `firmware/sweepcalc`), saved sweeps, CSV.
- `sweep-ui.js`: the SWR sweep view.
- `log.js`: the logbook: QSO records, ADIF 3.1 export and import, duplicates, park and summit references, POTA's files, FT8 and FT4 contacts followed to a QSO, the store in the browser (IndexedDB, or memory with a warning).
- `spots.js`: spots: the POTA and WWFF feeds in one shape, filters, what a tap tunes to, tune links, the POTA self-spot request, marker placement.
- `spots-ui.js`: the Spots section, Spot me, the waterfall's spot markers and the tune link notice.
- `dfu.js`: firmware updates through the chip's ROM updater: DFU and DfuSe requests, the guards, backup, write order and read-back.
- `dfu-ui.js`: the Update firmware section.
- `log-ui.js`: the Log section: the list, add and edit by hand, delete with a confirm step, ADIF files; FT8 and FT4 QSOs logged by themselves.

## Tests
- `node --test web/test/`: the codec on the shared vectors in `firmware/oproto/vectors.json` FT8's payloads from `firmware/oproto`, sending and the decoders (`send.test.js`), a whole session against the demo radio, and a CW session (send, clear, a preset, grading).
- `timeout 120 node tools/web-smoke.js OUTDIR`: opens the page in headless Chromium, runs the demo through it and saves screenshots in OUTDIR (`build/web-smoke` when none is given).

## Licence

The web app is under the GNU General Public License, version 3 (`LICENCE.md`), as the UHSDR fork is (the owner, 1 Dec 2026). Code taken from other GPL projects keeps its own notices.
