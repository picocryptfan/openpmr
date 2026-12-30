# 4. Settings

## Open and use

1. Press MENU or hold the knob for the Apps grid, then press 8, or turn to the Settings tile and press.
2. The first screen lists the groups: Display, Sound, Transmit, Receive, Modes, Scan, Position and time, Links, Radio, Crypt and hopping, System, A-CALL, Broadcast FM (13 groups). Turn the knob to move, press ▶ or the knob to open one, or press its number (1 to 9 for the first nine).
3. Inside a group, turn the knob to pick a setting. Its help text shows under the list.
4. Press the knob (or ▶) to change it, turn to change the value, and press to keep it. Hold to put back the value from before. ◀ goes back to the groups.
5. Hold MENU to go back a level, out to the main screen.

A change takes effect as you turn. It is saved about 10 seconds later, while the radio is receiving. If you turn the radio off by cutting its supply, as in a truck, wait 15 seconds after your last change. The power key saves first.

The amber settings are the ones that change what goes out: TX lock, TX range, region, TX timer, SWR trip and the like. They are refused while the radio is transmitting ("Not while transmitting"), except that VOX can always be turned off or down.

A few messages about the saved settings:

- "Tidying the settings: leave it on" at start-up: the radio is making room. It takes a second or two. If power is cut, the next start finishes and nothing is lost.
- "Saving settings": the same, on a radio left on for weeks, after 30 seconds without a key, knob or PTT. The keys stop for a few seconds, so let go and press again.
- "Settings page full: turn the radio off with the power key and on": do that.
- "Settings are not being saved": the radio couldn't save after five tries. Turn it off with the power key. If it then says "Settings were not saved", the changes are lost.
- "Settings not tidied: tried again at the next start": your settings are in use, but a change may not be kept. Turn it off with the power key and on.

<!-- source: docs/tester-guide.md, docs/settings-app.md §1 -->

## The same list in the app

Connect the cable in the app and open Settings, then Read settings. It shows the same groups, names and help, from the radio's own list, with the same refusals. Back up saves every setting to a file, and Restore puts it back, including files from older builds. Restore lists each change first and changes a TX setting only when you tick it. Settings that let the radio transmit by itself or when a program asks (VOX, the beacons, KISS TNC, USB control) need their own tick, and so does turning Crypt off or changing its key slot. A setting that an older build numbered differently is left out and named, so set it by hand.

<!-- source: docs/tester-guide.md -->

## The groups

Names, ranges and defaults below are from the firmware. Where a default says "factory", the radio's stored value decides: read it on your radio.

### 1 Display

| Setting | Values | Default |
|---|---|---|
| Brightness | 0-5 | 5 |
| Screen sleep | off, 10-150 s in 10 s | off |
| Meter (the VFO line's right) | S units, dBm, supply volts | S units |
| Key labels | hide after 5 s, always on | hide |
| Linked view | never, when linked | never |
| Screen layout | 1/3, 2/5, 1/2, waterfall only, spectrum only | 2/5 |
| Apps shown | all, used ones first | all |
| Key light; LED brightness | off, on; 0-5 | on; 5 |
| Signal in dBm | off, dBm, dBm/Hz | off |
| Spectrum speed; waterfall speed; waterfall colours | 0 (off) to 30; 0 (off) to 30; grey, hot and cold, rainbow, blue, grey inverted | 5; 10; grey |
| Scope smoothing; scope AGC rate | 1-20; 1-50 | 4; 25 |
| Waterfall contrast; waterfall step | 10-225 in 5; 1-5 | 120; 2 |
| TX carrier colour | 0-18 | grey 4 |
| S-meter attack; decay | 1-100 | 50; 5 |
| TX meter | SWR, audio, ALC | SWR |
| Knobs follow TX | off, on | on |

### 2 Sound

| Setting | Values | Default |
|---|---|---|
| Key beep; beep pitch | off, 1-20; 200-3000 Hz in 25 | 10; 1000 Hz |
| Volume limit; handset volume | 8-30; 50-80 in 2 | 30; 64 |
| Line out level | 1-80 | 73 |
| RX bass, treble | -20 to 20 dB | 2, 0 |
| RX EQ 500 Hz, 1 kHz, 2 kHz | -20 to 20 dB | 0 |
| Bluetooth volume, mic, music | 0-15 | 5, 5, 15 |
| Broadcast FM: on, station, volume | moved to the Broadcast FM group (section 13) | |

The design says handset volume defaults to 73. The default changed to 64, and a store that held 73 loads 64 once.

### 3 Transmit

Most rows here are amber. VOX, the TX compressor and the TX bass, treble and EQ rows are not. <!-- TX -->

| Setting | Values | Default |
|---|---|---|
| TX lock | off, on | off; test builds start with it on |
| TX range | filters, regional, wide open | filters |
| Region | not set, IARU 1, 2, 3, Canada, United States | not set |
| TX timer | 40-60 s, off, 2, 3, 5 or 10 min | 60 s |
| Power set by | Watts, Steps: what the knob and the screens use ([the words](05-transmitting.md)) | Watts |
| Power in watts | steps, or 0.5 W and up by 0.5 W; the same power as the PA key's Power panel | 5W |
| 100 % means 20 W | off, on: a program's power percent as watts, 0.2 W each, or as steps | off |
| Watt protection | 1-50 W, one limit for every band, always on; VHF and UHF stop at 6 W at most | 20 W |
| PA temp limit | 40-70 °C | 70 |
| PA throttle from | 40-65 °C, off | 50 |
| Power meter scale | 50-5000 % | 100 |
| 10 m and 6 m TX ([what it's for](05-transmitting.md#tx-range-and-region)) | off, on | off |
| SWR trip | 2-10, never off | 3 |
| Tune power | steps 30 down to 1 (26-30 show red), shown as about the watts each gives on this band ("~3W"), or as TX power | as TX power |
| Mic gain; line in gain; TX audio from | 2-99; 3-31; mic, line in left, line in right, USB audio, USB I/Q | 15; 12; mic |
| TX compressor | off, 1-10 | 2 |
| TX bass, treble; TX EQ 500 Hz, 1 kHz, 2 kHz | -20 to 5 dB; -20 to 20 dB | 4, 4; 0 |
| VOX; VOX level ([how to set it](05-transmitting.md#vox)) | off, on; 0 (off) to 100 % | off; 10 |
| Mic type | electret, dynamic | electret |
| TX audio filter | standard, soprano, tenor, bass | standard |
| SSB TX filter; AM TX filter | off, on | on |
| TX mutes line out | off, on | off |

The PA key's Power panel has the power, Watt protection, TX range and Tune power rows. The Transmit page also holds the power table: Power table band picks a band, Power table point (1 to 6) a point, Point step (0 to 25, empty: unused) and Point watts hold what an outside meter read at that step, and Save point keeps it. A point saved before narrow FM on 10 m changed, or on 80 m while that band had a drive limit, is marked to be measured again, and the radio doesn't use it until you save it again. <!-- TX -->

### 4 Receive

| Setting | Values | Default |
|---|---|---|
| Tuning step | 1 Hz, 10 Hz, 50 Hz, 100 Hz, 1 kHz, 10 kHz, 100 kHz, 1 MHz (8 steps; test.11 starts at 100 Hz and adds 50 Hz) | 100 Hz |
| RF gain; preamp | 0-100 in 2, or 0-48 with preamp B; A, B | 54; A |
| AGC; AGC hang; AGC slope | very long, long, slow, medium, fast, off; off, on; 0-200 | slow; off; 70 |
| AGC decay (very long, long, slow, medium, fast); AGC hang decay | 100-5000 ms in 10 | 4000, 2000, 500, 250, 50 ms; 500 ms |
| AGC threshold | -20 to 120 dB | 5 dB |
| NB; DSP mode | off, on; off, NR, auto notch, NR and auto notch, manual notch, TONE | off; off |
| NB level; NB time | 0-15; 0-1000 ms in 10 | 0; 0 |
| NR strength; NR type; LMS gain | 1-200 in 5; spectral, leaky LMS; 1-1000 | 160; spectral; 50 |
| Notch frequency; notch width; notch speed | 200-5000 Hz; 10-600 Hz; 0-40 | 800 Hz; 80 Hz; 10 |
| SSB edges; CW edges | 0-1000 and 1000-5000 Hz; 0-1500 and 200-2000 Hz | 300 and 2700; 500 and 1000 |
| Band pull; keep out-of-band frequency | off, on | off; factory |
| Channel levels ([what it does](03-keys-and-screens.md#levels-saved-with-a-channel)) | off, on | off |
| Receive filter model | 0-7, not set | the board's (6 on the PMR-171) |
| SAM lock range; step response; PLL bandwidth; fade leveler | 50-8000 Hz in 10; 1-100; 15-1000 Hz in 5; off, on | 2500 Hz; 65; 250 Hz; on |
| Dynamic tuning; smooth tuning | off, on | off; off |

Preamp B only keeps RF gain at 48 or less. Back on A, RF gain stays where B left it until you turn it up.

### 5 Modes

| Setting | Values | Default |
|---|---|---|
| CW: speed, keyer, weight, pitch, sidetone level, paddles reversed, TX-to-RX delay | 5-48 wpm; iambic B, iambic A, straight, ultimatic, bug; 50-150 %; 400-2000 Hz; 0 (off) to 15; off, on; 0-2000 ms in 40 | 20 wpm; iambic B; 100 %; 750 Hz; 5; off; 320 ms |
| Squelch, not FM: quiets the speaker in SSB, CW, AM and the data modes | off, 1-20 (3 to 22 dB over the noise) | off |
| CW: decoder, practice | off, on | on; off |
| CW: decoder threshold; decoder block | 1000-50000 in 500; 8-128 | 32000; 88 |
| CW: break-in | shown, not a choice: semi | semi |
| FM: squelch, deviation, TX tone, RX tone, tone burst | 0-20; 2.5, 5 kHz; off, 67.0-254.1 Hz; off, 1750, 2135 Hz | 12; factory; off |
| Tone burst length (the stock's L-Time) | 500-3000 ms in 10 ms | 1000 ms |
| FT8 TX watchdog; FT8 station (call and grid, text) | 1-30 min; text | 6 min; none |
| JS8 INFO text (what INFO sends from the JS8 screen) | text, 30 characters | the radio's model and OPENPMR |
| All JS8 speeds (hear Normal, Fast, Turbo and Slow at once; sending stays on the speed you picked) | off, on | on |
| Olivia: pair, centre | 16 pairs; 500-2500 Hz | factory; 1500 Hz |
| WeFax: lines a minute, IOC | 60, 90, 120, 240; 576, 288 | 120; 576 |
| CW offset | TX, RX, shift | TX |
| CW beacon: on, mode, dot length | off, on; off, QRSS, DFCW; 1-120 s | off; off; 3 s |
| Koch trainer: on, lesson, speed, overall speed | off, on; 1-39; 5-60 wpm; none, 1-60 | off; 1; 20; none |
| LSB/USB auto | off, on, on with USB on 60m | on with USB on 60m |
| CW on Mode; Digital on Mode | off leaves that mode out of the MODE key's list (Digital: DIGI, RTTY and PSK31), except the mode in use. A channel stored in that mode still comes back in it, and USB CAT and the app can still set it. AM and FM are always in the list; picking AM, FM or CW, or recalling a channel in one, turns Freq. translation on if it was off | on, on |
| CW decoder: noise cut, spike cut, 3 Goertzel, tune helper, LED | off, on | on, off, off, on, on |

Sideband is your choice in every mode, digital modes too. Each mode starts on the recommended side for the band, and the side you pick for a digital mode is kept, through power-off too ([chapter 7](07-modes-and-apps.md)).

### 6 Scan

Range (the band, two channels, the channel list), from and to (1-1000), what to do on a signal (three choices, the default is to wait until it drops), wait after (1-10 s, default 2 s), time on (1-30 s, default 5 s), stop level (S1-S15), priority channel (off, 1-1000). The default range is the band, channels 1 to 1000. A scan started on a built-in channel goes through its list instead ([chapter 3](03-keys-and-screens.md)).

### 7 Position and time

| Setting | Values | Default |
|---|---|---|
| Clock | from GPS, from the laptop, set by hand | from GPS |
| Clock seconds | off, on | on |
| Daylight time (adds one hour to the clock shown) | off, on | off |
| Time zone (the clock shown only) | -12:00 to +14:00 in 15 min | UTC |
| Time (shown when set by hand) | hour, minute, second | |
| GPS; grid from GPS | off, on | on; on |
| APRS beacon, SSID, path, symbol; KISS TNC | off or 1-60 min; 0-15; none, WIDE1-1, WIDE1-1,WIDE2-1; car, house, walker, bicycle, truck, boat; off, on | off; 9; WIDE1-1; car; off |
| GPS sets the clock | off, on | on |
| GPS to computer | off, on | off |

GPS, FT8, FT4, WSPR, JS8 and logs always keep UTC.

The radio finds out by itself which GPS part it has, and there is nothing to set. It listens for the plain GPS receiver first. If nothing comes for 5 seconds, it looks for the other part the stock knows, a cellular module with a GPS receiver in it, and tries a few times before it stops looking. From that module OpenPMR takes position and time only. It needs no SIM card, and the radio never tells it to call, send a message or open a data connection, so the stock's APRS over the cell network is not in OpenPMR. The module has not been tried on a radio yet.

GPS to computer is the stock's GPS_TRANS: with a GPS module in the radio, each sentence it sends (GGA, RMC and VTG, about once a second) goes on to the port that last sent the radio CAT commands: USB, RS-232 or Bluetooth, and USB before any has. A mapping or clock program can read it there. No sentence is sent within 2 seconds of a CAT command, so none comes between a program's request and its answer. A program that asks more often than that gets no sentences on that port. Nothing is sent while the OpenPMR app has the port, or with KISS TNC on (RS-232 still gets them). Not tried on a radio yet.

### 8 Links

USB to the PC (receive audio, the default, or I/Q for SDR), RS-232 CAT (off, stock baud, 4800, 9600, 19200, 38400, 57600 or 115200; the default is the stock baud), PTT by USB RTS (off by default; it goes through the same TX rules and protections), USB control. CAT in sandbox (off by default: on, frequency changes by CAT don't switch bands or change the frequencies set by hand).

USB control: "Allow" by default on USB only. Bluetooth and other links still ask. "Ask on the radio" brings the question back.

A TX power, dBm, voltmeter or frequency calibration that a computer sends by the stock CAT commands lasts only until the radio is switched off, so a program can't change your saved calibration.

A program using the FT-817 commands, with USB control, can change settings, but not a calibration, the RX filter model, Model check, the FT8 TX watchdog, or anything on the Transmit, Links and A-CALL pages. Set those on the radio.

### 9 Radio

Fan on at (30-70 °C, default 45) and Fan follows temp (on). Antenna tuner (off by default; a short TUNE press turns it on or off), Auto tune at SWR (off, or 1.5 to 8.0; 2.0 by default), Tuner accepts SWR (1.5 to 8.0), Hold TUNE (Radio's tuner, the default, or Outside tuner), Outside tuner W (the most its carrier may use: 1, 2.5, 5 or 7 W; 7 by default), Tuner search (stock stops at the first match; long goes on towards 1.2), Tuner time limit (2 to 40 s), Tuner readings, Tuner state (read only) and Clear tuner memory. Low voltage cutoff (off by default: on, the radio turns itself off when the supply falls below Low voltage at, 3.0 to 15.6 V). Until it is on, nothing here protects the battery. [Chapter 5](05-transmitting.md#the-radios-own-tuner) says how the tuner behaves. <!-- TX -->

### 10 Crypt and hopping

Crypt on, key slot (1-4), receive, own id (1-255), target id (0-255). Hop on, set, start and end, step, first and last channel, rate (1 to 50 a second), pattern, hold. The keys themselves are in the Keys app. Transmitting while hopping is refused for now. <!-- TX -->

To hop through your stored channels as the stock does: Hop set "stored channels", Hop first channel and Hop last channel, and Hop pattern "in order", which needs no key. The radio then goes from the first to the last and starts again, by the clock, so that radios with the same channels, rate and time are on the same one. With as many channels as hops a second (10 and 10), the first channel comes at each whole second, as on the stock. Pattern "keyed" works with stored channels too.

- Only the channels' receive frequencies are used. The mode stays the one you are in.
- All of them must be on one band, as the stock's manual advises: the filter relays never switch while hopping. Otherwise Hop stays off and says which channel it is ("channel 9 needs other filters"). An empty channel in the run is refused the same way.
- It needs the time, from the GPS, the app or a sync burst. Until it has it, the radio waits on one channel: in order with no key, the first.
- A channel changed while it hops counts from the next time Hop is turned on.

Built and tested on a computer, not yet tried on a radio or with a stock radio.

### 11 System

Firmware update by USB, import channels and clear channel sets (each an action with a confirm); About, with firmware, build, bootloader, CPU, flash and RF board; calibration, read only; frequency translation, ALC release, Model check, satellite tracking, transverter factor (off, 1-10), IQ corrections, RTC calibration, CAT IQ frequency and Reset store. Clear channel sets takes out the channels that older versions put in 801 to 1000. A channel you changed stays. The first press says how many, the second clears them.

CAT IQ frequency is a System row: in digital I/Q mode, CAT reports the frequency shown when on (the default) and the centre frequency when off.

Model check says what the radio does when its saved model names another radio. A matching radio is never asked.

### 12 A-CALL

A-CALL mode (CW, RTTY, PSK31 or Feld Hell; the radio must be in that mode), A-CALL count (1 to 99), A-CALL delay (1 to 60 s), and eight slots, each with an on switch and a text of up to 32 characters. The slots start empty. Sending is TX and goes through every TX rule and protection. <!-- TX -->

### 13 Broadcast FM

Broadcast FM (off at power-up; PTT or any TX turns it off first), FM station (87.5 to 108.0 MHz in 100 kHz, default 93.8), FM volume (0 to 15, default 6). This is the RADIO app's receiver.

A program can work this receiver by the stock's CAT commands: 0x02 with 0 (or 0x03) opens it, 0x02 with 1 (or 0x04) seeks up, 0x02 with 2 seeks down, and 0x07 with 1 closes it. A seek is answered when it ends, with command 0x02 and the frequency in 10 kHz units (two bytes, high byte first). A seek that finds nothing goes back to the station it started from. Over Bluetooth, the radio asks you first, as for any command that changes something.

<!-- source: docs/settings-app.md §1, docs/tester-guide.md, docs/public/release-notes-test11.md, README.md -->

## Coming from the stock SET menu

| Stock item | In OpenPMR's Settings |
|---|---|
| KEY-LED; LED_BRIGHTNESS | Display › Key light; LED brightness |
| BACKLIGHT; AUTO-SLEEP | Display › Brightness; Screen sleep |
| KEY-VOLUME | Sound › Key beep |
| OUT-BAND-EN | Nothing to switch on: the dial leaves the bands unless Receive › Band pull is on |
| Factory Reset (on some versions; it resets nothing) | Receive › Channel levels |
| TX-EN | Transmit › TX lock, which works the other way round (on stops transmit). <!-- TX --> |
| VSWR-THRESHOLD | Transmit › SWR trip, 2 to 10, never off. <!-- TX --> |
| VSWR-TUNER | Radio › Auto tune at SWR (when a tune starts) and Tuner accepts SWR (what counts as matched). <!-- TX --> |
| TOT-TIMER | Transmit › TX timer. <!-- TX --> |
| VOX_EN, VOX_THRESHOLD | Transmit › VOX, VOX level. <!-- TX --> |
| FAN-EN-TEMP, FAN-AUTO | Radio › Fan on at, Fan follows temp |
| HOUR, MINUTE, SECOND | Position and time › Time, with Clock set by hand |
| DBM_EN | Display › Signal in dBm |
| EX_SQL (squelch in every mode) | Modes › Squelch, not FM |
| GPS_TRANS (passes GPS data to the computer) | Position and time › GPS to computer |
| FW-VERSION; ABOUT | The ABOUT tile |
| ABOUT › CALLSIGN | Modes › FT8 station |

<!-- source: docs/stock-firmware.md §3, docs/settings-app.md §1, development/hidden-settings.md -->

## Settings that are hidden or held

Some of UHSDR's and the stock's settings are left out on purpose. Each is listed with its reason in `development/hidden-settings.md`. The ones you'll notice:

| What | Why |
|---|---|
| The SWR trip's off position | A trip that can be turned off protects nothing. The lowest setting is 2. |
| PA bias, power sensor zero, coupling per band, low and high band bias reduce | Wrong values weaken a protection or raise the drive. The radio keeps whatever was saved or imported from your calibration, and reads the coupling from the calibration chip at every start. |
| Calibration editing | Wrong values spoil frequency, power readings or the drive. Shown read only in System. |
| The stock's TX IF | It is your radio's own value, read at start-up. Missing or out of range, every key-up that uses it is refused ("TX IF not known"). |
| UHSDR's five power levels (full, 5 W, 2 W, 1 W, 0.5 W) | Never measured on this radio. The power is a step from 1 to 30 instead. |
| Watt limit on or off, and the VHF/UHF watt limit | Removed. The watt protection is always on, as the SWR trip is, with one limit for every band. |
| The PA key panel's Range and Drive rows | Removed. Nothing on the radio read them. The panel's row is the real power step, 1 to 30. |
| FT817 clone, TX audio via USB | Test aids or EEPROM writers. The link, CAT and the app's backup do the job. |
| Touchscreen, SI570, TCXO and the other parts this board doesn't have | Not on this board. |
| Frequency font | Removed. Our screen draws the frequency in one font. |
| CW threshold, 3 Goertzel, Digital decoding, Text decoder | On no page: the row's model mask is 0 (`ST_M_NONE` in `firmware/settings/settings.c`), kept only for its store id. For the first two, OpenPMR's own CW decoder sets its threshold from the noise. |
| Settings backup and restore, FT817 clone, EEPROM reset | Test aids or EEPROM writers. Our firmware never writes the serial EEPROM. The app's backup file does the job. |

<!-- source: development/hidden-settings.md, docs/settings-app.md §1, firmware/settings/settings.c, CHANGELOG.md, pull requests #48, #61, #135, #188 -->

## Squelch outside FM

Settings › Modes › **Squelch, not FM** quiets the speaker and the headphones until something stands out of the band's noise. It learns the noise by itself, so one setting does on a quiet band and a noisy one: start at 6, turn it down if weak stations are cut, up if noise opens it. After a change of band, mode or filter it listens for half a second first. It stays open for most of a second after the last word. When the noise gets louder it closes again within about three seconds; a steady carrier keeps it open. A signal that sounds like noise itself, as some wide data modes do, is taken for noise: turn the squelch off for those.

Only the speaker and the headphones go quiet. The decoders, the app and the sound sent to a computer over USB hear everything. FM has a squelch of its own, **FM squelch**.

**Squelch** on the RF and IF panel, the app's Squelch and a CAT program's squelch command set the one of the mode you are in, so FM keeps its own. While the squelch is shut, FM's or this one, the top line shows **SQL** in amber where the AGC word is. On a full line it is after the power, or where the filter's width is.

## Your own corrections

Settings › System has four, each on top of the values the factory measured for your radio. Those are never written, and **factory** (0) puts them back.

- **RX frequency**, in tenths of a ppm. Tune a station whose frequency you know, a time signal for example, on the highest band you can hear one. Take the frequency shown at zero beat, less the true one, in Hz, and divide by the true one in MHz: that is the ppm. 15 MHz shown as 15.000030 is 30 / 15 = 2 ppm, so set 20.
- **TX frequency**, the same for transmit, measured on another radio or a counter you trust: the frequency set less the one measured. It moves in steps of 10 Hz. Receive and transmit are made by different parts, so each has its own.
- **Supply reading**, in steps of about 0.1 %. Set it until the voltage shown matches a good meter at the radio's power plug. The low voltage cut-off and the transmit protection go by the corrected reading, so it moves 3 % at most.
- **S-meter correction**, in dB. S9 is -73 dBm on HF.

Power and SWR have no correction here.
