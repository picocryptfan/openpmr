# 4. Settings

## Open and use

1. Press MENU or hold the knob for the Apps grid, then press 8, or turn to the Settings tile and press.
2. The first screen lists the groups: Display, Sound, Transmit, Receive, Modes, Scan, Position and time, Links, Radio, Crypt and hopping, System, A-CALL, Broadcast FM (13 groups). Turn the knob to move, press ▶ or the knob to open one, or press its number (1 to 9 for the first nine).
3. Inside a group, turn the knob to pick a setting. Its help text shows under the list.
4. Press the knob (or ▶) to change it, turn to change the value, and press to keep it. Hold to put back the value from before. ◀ goes back to the groups.
5. Hold MENU to go back a level, out to the main screen.

A change takes effect as you turn. It is saved about 10 s after the last change, while the radio is receiving.

A change is saved 10 seconds after you make it, while receiving. If you turn the radio off with its supply, as in a truck, wait 15 seconds after your last change.

From test.14, settings, key slots and channels share one store in flash sectors 12-13, kept in two copies that take turns. Sectors 14 and 15 and the serial EEPROM are never written. [Chapter 9](09-troubleshooting.md) has what the store's warnings mean.

Once in many hundreds of changes the radio has to make room for more. It does that as it starts: the start takes a second or two longer and shows "Tidying the settings: leave it on". If the supply is cut then, the next start finishes the job and no setting is lost. "Settings not tidied: tried again at the next start" means the settings memory gave an error: your settings are in use, but a change you make now may not be kept, so turn the radio off with the power key and on again.

A radio left on for weeks may have to make room while in use. It waits until you have left the keys, the knob and the PTT alone for 30 seconds, and never does it during FT8, JS8, WSPR or another digital mode, a tune or a sweep. Then it shows "Saving settings", and the keys and the screen stop for a few seconds. A key or PTT you press in that time does nothing, even if you hold it: let go and press again. If 10 minutes pass without such a moment, it shows "Settings page full: turn the radio off with the power key and on" once. The power key saves your changes first; cutting the supply loses them. A program that keeps reading the radio over CAT, such as a logger, holds it off for an hour at most, or a day in DIGI, counted from the first change that found no room.

If the radio can't save, it tries again every minute and, after five tries, shows "Settings are not being saved" once. If the screen was dark, it shows it again at your next key. Turn it off with the power key, which saves too. If it then shows "Settings were not saved", the changes are lost: check your settings at the next start.

Amber settings are the ones that change what goes out: TX lock, TX range, region, TX timer, SWR trip and the like. They are refused while the radio is transmitting, and the help line says "Not while transmitting". VOX can still be turned off or down then. Change the others between transmissions.

<!-- source: docs/tester-guide.md, docs/settings-app.md §1 -->

## The same list in the app

Connect the cable in the app and open Settings, then Read settings. It shows the same groups, names and help texts, from the radio's own list, with the same refusals. Back up saves every setting to a file, and Restore puts it back, including files from older builds. Restore lists each change first, with the value that will be set, and changes a TX setting only when you tick it. "Tick the other TX settings too" ticks them together, except the ones that let the radio transmit by itself or when a program asks, such as VOX, the beacons, KISS TNC and USB control: tick those one by one. Turning Crypt off or changing its key slot needs its own tick too, and without it stays as it is on the radio. A line whose words don't match its value is refused. A setting that an older build numbered otherwise (Tune power to test.12, Linked view and Tuning step to test.10) is left out and named when its number means something else now: set it by hand.

<!-- source: docs/tester-guide.md -->

## The groups

This section follows the settings design of 6 Dec 2026, with the rows that changed since then brought up to the Settings table in `firmware/settings/settings.c` (20 Dec 2026). The other rows were not checked line by line, so a name, range or default may differ in your build. "Factory" means the radio's stored default, which the design doesn't list. Check the value on the radio.

Gap: the design lists ranges and defaults, not the final help text. Where a row below says "factory", the sources for this draft give no number.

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

Most rows here are amber: refused while transmitting. VOX, the TX compressor and the TX bass, treble and EQ rows are not. <!-- TX -->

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
| Power meter scale | 50-5000 % | 100 |
| 10 m and 6 m TX ([what it's for](05-transmitting.md#tx-range-and-region)) | off, on | off |
| SWR trip | 2-10, never off | 3 |
| Tune power | steps 30 down to 1 (26-30 show red), shown as about the watts each gives on this band ("~3W"), or as TX power | as TX power |
| Mic gain; line in gain; TX audio from | 2-99; 3-31; mic, line in left, line in right, USB audio, USB I/Q | 15; 12; mic |
| TX compressor | off, 1-10 | off |
| TX bass, treble; TX EQ 500 Hz, 1 kHz, 2 kHz | -20 to 5 dB; -20 to 20 dB | 4, 4; 0 |
| VOX; VOX level ([how to set it](05-transmitting.md#set-the-vox-level)) | off, on; 0 (off) to 100 % | off; 10 |
| Mic type | electret, dynamic | electret |
| TX audio filter | standard, soprano, tenor, bass | standard |
| SSB TX filter; AM TX filter | off, on | on |
| TX mutes line out | off, on | off |

The Power meter scale and PA temp limit rows are not in the design. Power meter scale is test.11's. Watt protection (one row, always on) and PA temp limit are new in test.13 (pull requests #61 and #48). The PA key's Power panel has the Power step, Watt protection, TX range and Tune power rows. The Transmit page also holds the power table's rows: Power table band (0 to 16, the drive's band index) and Power table point (1 to 6) pick one of a band's six measured points, and Point step (0 to 25, empty: the point isn't used) and Point watts (the forward power an outside meter read at that step on FM) show or set it. Arming VOX is refused while transmitting. Turning it off or down never is. <!-- TX -->

After an update to a build with pull request #318, each 10 m point (Power table band 9) saved before it is marked once to be measured again, and its help line says so: those readings came from FM's direct path, which 10 m no longer uses. Watts mode doesn't use a marked point, so 10 m keys at the power step until the point is saved again. <!-- TX -->

### 4 Receive

| Setting | Values | Default |
|---|---|---|
| Tuning step | 1 Hz, 10 Hz, 50 Hz, 100 Hz, 1 kHz, 10 kHz, 100 kHz, 1 MHz (8 steps; test.11 starts at 100 Hz and adds 50 Hz) | 100 Hz |
| RF gain; preamp | 0-100 in 2, or 0-48 with preamp B; A, B | 54; A |
| AGC; AGC hang; AGC slope | very long, long, slow, medium, fast, off; off, on; 0-200 | slow; off; 70 |
| AGC decay (very long, long, slow, medium, fast); AGC hang decay | 100-5000 ms in 10 | 4000, 2000, 500, 250, 50 ms; 500 ms |
| AGC threshold | -20 to 120 dB | 5 dB |
| NB level; NB time | 0-15; 0-1000 ms in 10 | 0; 0 |
| NR strength; NR type; LMS gain | 1-200 in 5; spectral, leaky LMS; 1-1000 | 160; spectral; 50 |
| Notch width; notch speed | 10-600 Hz; 0-40 | 80 Hz; 10 |
| SSB edges; CW edges | 0-1000 and 1000-5000 Hz; 0-1500 and 200-2000 Hz | 300 and 2700; 500 and 1000 |
| Band pull; keep out-of-band frequency | off, on | off; factory |
| Receive filter model | 0-7, not set | the board's (6 on the PMR-171) |
| SAM lock range; step response; PLL bandwidth; fade leveler | 50-8000 Hz in 10; 1-100; 15-1000 Hz in 5; off, on | 2500 Hz; 65; 250 Hz; on |
| Dynamic tuning; smooth tuning | off, on | off; off |

Preamp is the RF and IF panel's Preamp A/B: the panel, the app and CAT 0x17 set the same value, and it is kept over a power-off with RF gain. In this firmware all B does is keep RF gain at 48 or less. Back on A, RF gain stays where B left it until you turn it up. State: the row is built, not tried on a radio.

### 5 Modes

| Setting | Values | Default |
|---|---|---|
| CW: speed, keyer, weight, pitch, sidetone level, paddles reversed, TX-to-RX delay | 5-48 wpm; iambic B, iambic A, straight, ultimatic; 50-150 %; 400-2000 Hz; 0 (off) to 15; off, on; 0-500 ms in 10 | 20 wpm; iambic B; 100 %; 750 Hz; 5; off; 80 ms |
| CW: decoder, practice | off, on | on; off |
| CW: decoder threshold; decoder block | 1000-50000 in 500; 8-128 | 32000; 88 |
| CW: break-in | shown, not a choice: semi | semi |
| FM: squelch, deviation, TX tone, RX tone, tone burst | 0-20; 2.5, 5 kHz; off, 67.0-254.1 Hz; off, 1750, 2135 Hz | 12; factory; off |
| FreeDV: submode, squelch | 1600, 700D; off, on | factory; off |
| FT8 TX watchdog; FT8 station (call and grid, text) | 1-30 min; text | 6 min; none |
| JS8 INFO text (what INFO sends from the JS8 screen) | text, 30 characters | the radio's model and OPENPMR |
| All JS8 speeds (from test.17: hear Normal, Fast, Turbo and Slow at once; sending stays on the speed you picked) | off, on | on |
| Olivia: pair, centre | 16 pairs; 500-2500 Hz | factory; 1500 Hz |
| WeFax: lines a minute, IOC | 60, 90, 120, 240; 576, 288 | 120; 576 |
| CW offset | TX, RX, shift | TX |
| CW beacon: on, mode, dot length | off, on; off, QRSS, DFCW; 1-120 s | off; off; 3 s |
| Koch trainer: on, lesson, speed, overall speed | off, on; 1-39; 5-60 wpm; none, 1-60 | off; 1; 20; none |
| LSB/USB auto | off, on, on with USB on 60m | on with USB on 60m |
| CW on Mode; Digital on Mode | off leaves that mode out of the MODE key's list (Digital: DIGI, RTTY, PSK31 and FreeDV), except the mode in use. A channel stored in that mode still comes back in it, and USB CAT and the app can still set it. AM and FM are always in the list; picking AM, FM or CW, or recalling a channel in one, turns Freq. translation on if it was off | on, on |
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

GPS, FT8, FT4, WSPR, JS8 and logs always keep UTC.

### 8 Links

USB to the PC (receive audio, the default, or I/Q for SDR), RS-232 CAT (off, stock baud, 4800, 9600, 19200, 38400, 57600 or 115200; the default is the stock baud), PTT by USB RTS (off by default; it goes through the same TX rules and protections), USB control. CAT in sandbox (off by default: on, frequency changes by CAT don't switch bands or change the frequencies set by hand).

USB control: "Allow" by default on USB only. Bluetooth and other links still ask. "Ask on the radio" brings the question back.

A TX power calibration set from a computer over CAT (the stock commands 0x55 to 0x64, TX power table 0x56) lasts only until the radio is powered off. The stock firmware saves it; OpenPMR does not, so a program can't change your saved power calibration. Set it in the power menu to keep it. The same goes for the dBm, voltmeter and frequency calibrations (0x61 to 0x63).

An FT-817 program with USB control can change settings, but not a calibration (voltmeter, low voltage, dBm, clock, IQ), the RX filter model, Model check, the FT8 TX watchdog, or anything on the Transmit, Links and A-CALL pages. The radio refuses the write, and the screen says so the first time after power-on. Set these on the radio.

### 9 Radio

Fan on at (30-70 °C, default 45) and fan follows temperature (default on). Antenna tuner (off by default; a short TUNE press turns it on or off), Auto tune at SWR (off, or SWR 1.5 to 8.0; 2.0 by default from test.13), Tuner accepts SWR (1.5 to 8.0), Tuner search (the stock's, which stops at the first match, or a longer one that goes on towards 1.2), Tuner time limit (2 to 40 s), Tuner readings, and Tuner state (read only). Low voltage cutoff (off by default: on, the radio turns itself off when the supply falls below the next row's voltage) and Low voltage at (3.0 to 15.6 V, the voltage the cutoff acts at). Until Low voltage cutoff is on, nothing here protects the battery. From test.13, an auto tune starts only from a reading of at least 0.25 W forward, so a pause in SSB doesn't start one (pull request #135). Auto tune at SWR is 2.0 by default, so a short TUNE press that turns the tuner on also arms auto tune, as on the stock firmware; a transmission keyed by CAT, the app, a digital mode, the computer's audio, a text sender or the beacon never starts one (#233).

### 10 Crypt and hopping

Crypt on, key slot (1-4), receive, own id (1-255), target id (0-255). Hop on, set, start and end, step, first and last channel, rate (1 to 50 a second), pattern, hold. The keys themselves are in the Keys app. Hop sets from memories and TX hops are refused for now. Transmitting while hopping is refused. <!-- TX -->

### 11 System

Firmware update by USB is a row with a confirm. The rows below are the ones the Settings table holds.

Firmware update by USB, import channels, clear channel sets (each an action with a confirm). Clear channel sets takes out the channels that versions up to test.15 put in 801 to 1000. A channel you changed stays: its name, frequency, mode, tone, skip, power or TX row. One exception: a built-in channel you copied to the very place in 801 to 1000 where the old set had it is the same as the old one, so it is cleared too. If the priority channel or an end of a scan between two channels was among them, the last line says so ("Cleared 137, priority one too"): scans then run without a priority channel until you pick another. The first press says how many ("Clears 137 channels, yours stay: press again"), the second clears them. About, with firmware, build, bootloader, CPU, flash and RF board. Calibration, read only: frequency, S-meter, voltmeter, per-band power and SWR trims. Frequency, dBm and voltmeter calibration values, frequency translation, ALC release, Model check, satellites, transverter factor (off, 1-10), IQ corrections, RTC calibration and CAT IQ frequency.

CAT IQ frequency is a System row: in digital I/Q mode, CAT reports the frequency shown when on (the default) and the centre frequency when off.

Model check says what the radio does when its saved model names another radio. A matching radio is never asked.

### 12 A-CALL

A-CALL mode (CW, RTTY, PSK31 or Feld Hell; the radio must be in that mode), A-CALL count (1 to 99), A-CALL delay (1 to 60 s), and eight slots, each with an on switch and a text of up to 32 characters. The slots start empty. Sending is TX and goes through every TX rule and protection. <!-- TX -->

### 13 Broadcast FM

Broadcast FM (off at power-up; PTT or any TX turns it off first), FM station (87.5 to 108.0 MHz in 100 kHz, default 93.8), FM volume (0 to 15, default 6). This is the RADIO app's receiver. State: built, not seen on a radio.

State of the Settings app: works in part. It was seen on a radio with its help text and Handset volume 64 (10 Dec 2026), and some screens still have drawing faults (README). The rows added since are built, not seen. The dBm display, Clock seconds, Daylight time and the tuning step starting at 100 Hz are built, not yet seen on a radio.

<!-- source: docs/settings-app.md §1, docs/tester-guide.md, docs/public/release-notes-test11.md, README.md -->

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

New in test.13: the PA temperature limit is a setting, Settings › Transmit › PA temp limit (pull request #48: 40 to 70 °C, default 70), and the Freq. calibration row is hidden until it works (#188).

<!-- source: development/hidden-settings.md, docs/settings-app.md §1, firmware/settings/settings.c, CHANGELOG.md, pull requests #48, #61, #135, #188 -->
