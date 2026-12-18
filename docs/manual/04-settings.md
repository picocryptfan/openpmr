# 4. Settings

## Open and use

1. Hold the knob or MENU for the Apps grid, then press 8, or turn to the Settings tile and press.
2. The first screen lists the groups: Display, Sound, Transmit, Receive, Modes, Scan, Position and time, Links, Radio, Crypt and hopping, System. Turn the knob to move, press ▶ or the knob to open one, or press its number (1 to 9).
3. Inside a group, turn the knob to pick a setting. Its help text shows under the list.
4. Press the knob (or ▶) to change it, turn to change the value, and press to keep it. Hold to put back the value from before. ◀ goes back to the groups.
5. Hold MENU to go back a level, out to the main screen.

A change takes effect as you turn. It is saved about 10 s after the last change, while the radio is receiving.

Amber settings are the ones that change what goes out: TX lock, TX range, region, TX timer, SWR trip and the like. They are refused while the radio is transmitting, and the help line says "Not while transmitting". VOX can still be turned off or down then. Change the others between transmissions.

<!-- source: docs/tester-guide.md, docs/settings-app.md §1 -->

## The same list in the app

Connect the cable in the app and open Settings, then Read settings. It shows the same groups, names and help texts, from the radio's own list, with the same refusals. Back up saves every setting to a file, and Restore puts it back, including files from older builds.

<!-- source: docs/tester-guide.md -->

## The groups

This section follows the settings design of 6 Dec 2026, written before the Settings app was built. A name, range or default may differ in your build. "Factory" means the radio's stored default, which the design doesn't list. Check the value on the radio.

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
| Key light; LED brightness | off, on; 0-5 | off; 5 |
| Signal in dBm | off, UHSDR's two dBm readouts | off |
| Spectrum speed, waterfall speed, waterfall colours | UHSDR's choices | factory |
| Scope smoothing; scope AGC rate | 1-20; 1-50 | factory |
| Waterfall contrast; waterfall step | 10-225; 1-5 | factory |
| TX carrier colour | 0-18 | grey 4 |
| S-meter attack; decay | 1-100 | 50; 5 |
| TX meter | SWR, audio, ALC | SWR |
| Knobs follow TX | off, on | on |

### 2 Sound

| Setting | Values | Default |
|---|---|---|
| Key beep; beep pitch | off, 1-20; Hz | 10 |
| Volume limit; handset volume | UHSDR's; 50-80 in 2 | 16; 64 |
| Line out level | UHSDR's | factory |
| RX bass, treble | -20 to 20 dB | 2, 0 |
| RX EQ 500 Hz, 1 kHz, 2 kHz | -20 to 20 dB | 0 |
| Bluetooth volume, mic, music | 0 up | factory |
| Broadcast FM: on, station, volume | off, on; 87.5-108.0 MHz in 100 kHz; 0-15 | off; 93.8 MHz; 6 |

The design says handset volume defaults to 73. The default changed to 64, and a store that held 73 loads 64 once.

### 3 Transmit

Every row here is amber: refused while transmitting. <!-- TX -->

| Setting | Values | Default |
|---|---|---|
| TX lock | off, on | off; test builds start with it on |
| TX range | filters, regional, wide open | filters |
| Region | not set, IARU 1, 2, 3, Canada, United States | not set |
| TX timer | off, 40-60 s | 60 s |
| Watt limit; HF limit; VHF/UHF limit | off, on; 1-50 W; 1-50 W from 100 MHz | on; 21 W; 6 W |
| Power meter scale | 50-5000 % | 100 |
| SWR trip | 2-10, never off | 3 |
| Tune power | UHSDR's levels, keep current | keep current |
| Mic gain; line in gain; mic or line | UHSDR's | factory |
| TX compressor | off, 1-10 | off |
| TX bass, treble; TX EQ 500 Hz, 1 kHz, 2 kHz | -20 to 5 dB; -20 to 20 dB | 4, 4; 0 |
| VOX; VOX level | off, on; 0-100 | off; 1 |
| Mic type | electret, dynamic | factory |
| TX audio filter | standard, soprano, tenor, bass | standard |
| SSB TX filter; AM TX filter | off, on | on |
| TX mutes line out | off, on | off |

The Power meter scale row is not in the design. It is test.11's. The PA key's Power panel has the same power and limit rows. Arming VOX is refused while transmitting. Turning it off or down never is. <!-- TX -->

### 4 Receive

| Setting | Values | Default |
|---|---|---|
| Tuning step | 1 Hz to 1 MHz, 7 steps (test.11 starts at 100 Hz and adds 50 Hz) | 100 Hz |
| AGC; AGC threshold; AGC hang, slope, decay times | UHSDR's | factory |
| NB level; NB time | UHSDR's | 0; factory |
| NR strength; NR type; LMS gain | UHSDR's; spectral, leaky LMS | factory; spectral |
| Notch width; notch speed | 10-600 Hz; 0-40 | factory |
| SSB edges; CW edges | 0-1000 and 1000-5000 Hz; 0-1500 and 200-2000 Hz | 300 and 2700; 500 and 1000 |
| Band pull; keep out-of-band frequency | off, on | factory |
| Receive filter model | 0-7, not set | the board's (6 on the PMR-171) |
| SAM lock range, step response, PLL bandwidth, fade leveler | UHSDR's ranges | factory |
| Dynamic tuning; smooth tuning | off, on | off; off |

### 5 Modes

| Setting | Values | Default |
|---|---|---|
| CW: speed, keyer, weight, pitch, sidetone level, paddles reversed, TX-to-RX delay | 5-48 wpm; iambic B, iambic A, straight, ultimatic; 50-150 %; 400-2000 Hz; 0-15; off, on; 0-500 ms | factory |
| CW: decoder, threshold, practice, break-in | off, on | factory; off |
| FM: squelch, deviation, TX tone, RX tone, tone burst | 0-20; 2.5, 5 kHz; off, 67.0-254.1 Hz; off, 1750, 2135 Hz | 12; factory; off |
| FreeDV: submode, squelch | UHSDR's | factory; off |
| FT8: decoding, TX watchdog, station (call and grid, text) | UHSDR's; text | factory; empty |
| Olivia: pair, centre | 16 pairs; 500-2500 Hz | factory |
| WeFax: lines a minute, IOC; text decoder | 60, 90, 120, 240; 576, 288 | 120; 576 |
| CW offset | TX, RX, shift | factory |
| CW beacon: on, mode, dot length | off, on; off, QRSS, DFCW; 1-120 s | off; off; 3 s |
| Koch trainer: on, lesson, speed, overall speed | off, on; 1-39; 5-60 wpm; none, 1-60 | off; 1; 20; none |
| LSB/USB auto | off, on, on with USB on 60m | factory |
| AM on Mode; CW on Mode; Digital on Mode; FM on Mode; SAM on Mode | off means the MODE key skips that mode | on, on, on, off, off |
| CW decoder: noise cut, spike cut, 3 Goertzel, tune helper, LED | off, on | on, off, off, on, on |

Sideband is your choice in every mode, digital modes too. USB is the default. The sideband you pick for each digital mode is lost at power-off.

### 6 Scan

Range (the band, two channels, the channel list), from and to (1-1000), what to do on a signal (three choices, the default is to wait until it drops), wait after (1-10 s, default 2 s), time on (1-30 s, default 5 s), stop level (S1-S15), priority channel (off, 1-1000). The default range is the band, channels 1 to 1000.

### 7 Position and time

| Setting | Values | Default |
|---|---|---|
| Clock | from GPS, from the laptop, set by hand | from GPS |
| Clock seconds | off, on | on |
| Daylight time (adds one hour to the clock shown) | off, on | off |
| Time zone (the clock shown only) | -12:00 to +14:00 in 15 min | UTC |
| Time (shown when set by hand) | hour, minute, second | |
| GPS; grid shown | off, on | factory |
| APRS beacon, SSID, path, symbol; KISS TNC | UHSDR's; off, on | factory |
| GPS sets the clock | off, on | on |

GPS, FT8, FT4, WSPR, JS8 and logs always keep UTC.

### 8 Links

USB audio (audio, SDR), RS-232 CAT (off, on at the stock baud; default on), PTT by the virtual RTS line (off by default; it goes through the same TX rules and protections), CAT in sandbox (off).

USB control: "Allow" by default on USB only. Bluetooth and other links still ask. "Ask on the radio" brings the question back.

### 9 Radio

Fan on at (30-70 °C, default 45) and fan follows temperature (default on). Tuner: on, auto, SWR matched (1.5-8.0, default 3.0), time, steps. Low voltage threshold. Tuner state, read only.

### 10 Crypt and hopping

Crypt on, key slot (1-4), receive, own id (1-255), target id (0-255). Hop on, set, start and end, step, first and last channel, rate (1 to 50 a second), pattern, hold. The keys themselves are in the Keys app. Hop sets from memories and TX hops are refused for now. Transmitting while hopping is refused. <!-- TX -->

### 11 System

Firmware update by USB, import channels, load channel sets (each an action with a confirm). About, with firmware, build, bootloader, CPU, flash and RF board. Calibration, read only: frequency, S-meter, voltmeter, per-band power and SWR trims. Frequency, dBm and voltmeter calibration values, frequency translation, ALC release, Model check, satellites, transverter factor (off, 1-10), IQ corrections, RTC calibration and CAT IQ frequency.

Model check says what the radio does when its saved model names another radio. A matching radio is never asked.

<!-- source: docs/settings-app.md §1, docs/tester-guide.md, docs/public/release-notes-test11.md, README.md -->

## Settings that are hidden or held

Some of UHSDR's and the stock's settings are left out on purpose. Each is listed with its reason in `development/hidden-settings.md`. The ones you'll notice:

| What | Why |
|---|---|
| The SWR trip's off position | A trip that can be turned off protects nothing. The lowest setting is 2. |
| PA bias, power sensor zero, coupling per band, low and high band bias reduce | Wrong values weaken a protection or raise the drive. The radio keeps whatever was saved or imported from your calibration. |
| Calibration editing | Wrong values spoil frequency, power readings or the drive. Shown read only in System. |
| The stock's TX IF | It is your radio's own value, read at start-up. Missing or out of range, every key-up that uses it is refused ("TX IF not known"). |
| UHSDR's five power levels (full, 5 W, 2 W, 1 W, 0.5 W) | Never measured on this radio. The power is a step from 1 to 25 instead. |
| A second TX-outside-the-bands switch | TX range and TX lock govern where the radio transmits. |
| Touchscreen, SI570, TCXO and the other parts this board doesn't have | Not on this board. |
| Frequency font | Removed. Our screen draws the frequency in one font. |
| CW threshold and 3 Goertzel | OpenPMR's own CW decoder sets its threshold from the noise. |
| Settings backup and restore, FT817 clone, EEPROM reset | Test aids or EEPROM writers. Our firmware never writes the serial EEPROM. The app's backup file does the job. |

In the next build: the PA temperature limit as a setting (pull request #48, merged after test.11: 40 to 70 °C, default 70).

<!-- source: development/hidden-settings.md, docs/settings-app.md §1, pull request #48 -->
