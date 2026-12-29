# Digital modes and decoders: every mode, by use (27 Dec 2026)

A study only: nothing here is being built yet. 84 lines: 38 belong on the radio and in the app, 39 in the app only, 2 on the radio only by its DMR module, 5 in neither.
- New decoders for the radio: about 62 KB of flash (estimates), against about 190 KB free, more once FreeDV leaves the radio.
- Use, 1 to 5: 5 is 5,000 stations a day or 5% of logged contacts; 4 is 1,000 stations a day or 1,000 reports in 2 h; 3 is seen daily; 2 is a few a day or a weekly net; 1 is next to none. "~" marks a judgement with no count behind it.
- Counts: PSK Reporter (2 h, 27 Dec 2026), Club Log (20 to 27 Dec 2026, 944,909 contacts), WSPR Live (24 h). One quiet week: contest weekends, pictures and FM talk are undercounted. "Since February" is Ham Stats, which has collected PSK Reporter by mode since 10 Feb 2026. PSK Reporter took in about 12.5 billion reports in the last year (1.43 million an hour), and splits by mode only for the last two hours.
- Receive: "should fit" means the signal is inside the 48 kHz the receiver takes and needs a decoder. How well the radio hears outside the amateur bands is not measured. SSB, AM and FM voice are left out: the radio has them.

## Amateur: contacts and chat

| Mode | Use | Who and how many | Receive | Send | Where | Now | Size |
|---|---|---|---|---|---|---|---|
| FT8 (15 s) | 5 | 71.2% of logged contacts (678,540 in a week); 3.5 million reports in 2 h; 6.68 billion reports since February; HF to UHF, 50 Hz | Reads it now: read on the air | Sends now | Radio and app | have |  |
| CW (Morse) (reads 5 to 50 WPM) | 5 | 14.5% of logged contacts (138,044); 31,024 reports in 2 h; 35.3 million since February; HF to UHF | Reads it now: read on the air | Sends now | Radio and app | have |  |
| FT4 (7.5 s) | 5 | 5.7% of logged contacts (54,478); 104,401 reports in 2 h; 183.1 million since February; HF, VHF | Reads it now: read on the air | Sends now | Radio and app | have |  |
| JS8 (Slow, Normal, Fast, Turbo) | 4 | 15,619 reports in 2 h; 23.5 million since February; HF | Reads it now: read on the air | Sends now | Radio and app | have |  |
| VARA HF, VarAC (closed program) | 4 | 3,907 reports in 2 h; 259 logged contacts; VarAC 12.2 million reports since February; HF, up to 2.3 kHz | Closed: only its maker's Windows program can read it | Closed: the maker's program on a computer beside the radio, through USB sound (not tried) | Neither | closed |  |
| FT2 (2.5 s signals, FT4 at twice the rate) | 3 | 919 logged contacts; 409 reports in 2 h; 5.8 million since February; HF | Should fit: written for the radio, screen and sending too, on an open pull request (#5): needs bringing up to date and a check | Likely | Radio and app | part | small, 5 KB |
| RTTY 45.45 baud, 170 Hz (the amateur standard) | 3 | 298 logged contacts and 139 reports in 2 h, in a week with no big contest; 651,160 reports since February; HF | Reads it now: not read on the air yet: still trying | Sends now | Radio and app | have |  |
| PSK31 (31 baud) | 3 | 209 logged PSK contacts; 102 reports in 2 h; HF, 60 Hz | Reads it now: read on the air | Sends now | Radio and app | have |  |
| Olivia, Contestia (8 pairs, 4/125 to 64/2000) | 2 | 37 reports in 2 h; HF | Reads it now: 8/250 read on the air | Sends now | Radio and app | have |  |
| MFSK4 to MFSK128 (MFSK16 is the used one) | 2 | MFSK16: 124 logged contacts; HF | Should fit | Likely | App only | missing | medium |
| JTTY | 2 | 73 logged contacts; 45 reports in 2 h; HF | Test first: its specification is not read yet | Test first | App only | missing | not known |
| JS8 Ultra (the fifth JS8 speed) | ~2 | counted with JS8; how much uses Ultra is not known; HF | Should fit: decoder written, on a computer only | Likely | Radio and app | missing | small, 1 KB |
| RTTY, other speeds and shifts (50, 75, 100 baud and up; 85, 200, 425, 450, 850 Hz) | ~2 | includes the German weather service: 50 baud, 450 Hz on 10,100.8 kHz, listed as round the clock; HF | Should fit: 50 baud and the shifts are in the code with no control to pick them; other speeds to add | Likely | Radio and app | part | small, 0.5 KB |
| PSK63, PSK125 | ~2 | counted with PSK31; HF | Should fit: in the code, no control to pick them | Likely | Radio and app | part | small, 0.5 KB |
| Feld Hell (122.5 baud, 17.5 columns a second) | ~2 | no reports; a club runs weekly nets; HF | Reads it now: never read on the air | Sends now | Radio and app | have, on hold |  |
| FSK Hell-105, then 245 (same columns, frequency shifted) | ~2 | what the club's North American nets use; HF | Should fit | Likely | Radio and app | missing | medium, 4 KB |
| PSK63F, 250, 500, 1000 | 1 | none in either count; HF | Should fit | Likely | Radio and app | missing | small, 2 KB |
| Olivia, Contestia, other pairs (fldigi's longer list) | 1 | none in either count; HF | Should fit | Likely | Radio and app | missing | small, 0.2 KB |
| Other Hells (Slow, X5, X9, Hell 80, PSK Hell, Duplo, C/MT, S/MT, GL) | 1 | none in either count; HF | Should fit | Likely | App only | missing | medium |
| QPSK, 8PSK, PSKR, multi-carrier PSK (31 to 1200 baud) | 1 | 1 report in 2 h; HF | Should fit | Likely | App only | missing | medium |
| DominoEX, THOR (4 to 100) | 1 | DominoEX 2 reports in 2 h; THOR none; HF | Should fit | Likely | App only | missing | medium |
| MT63, Throb, ThrobX (MT63 500, 1000, 2000) | 1 | none in either count; HF | Should fit | Likely | App only | missing | medium |
| FSQ, IFKP | 1 | FSQ 4 reports in 2 h; HF | Should fit | Likely | App only | missing | medium |
| fldigi OFDM, ROS | 1 | ROS 1 report in 2 h; HF | Test first: ROS: specification not read | Test first | App only | missing | large |
| Old modes (CLOVER, G-TOR, Q15X25, CHIP64, PAX, RTTYM, DominoF, Coherent CW, PSK2K, PSK-AM, ALE-400) | 1 | none in either count; HF | Test first: each needs its specification found | Test first | App only | missing | medium |

## Amateur: weak signals and beacons

| Mode | Use | Who and how many | Receive | Send | Where | Now | Size |
|---|---|---|---|---|---|---|---|
| WSPR (2 minutes) | 5 | 5,150 senders and 2,014 receivers in 24 h; 304.8 million PSK Reporter reports since February; HF, 6 Hz | Reads it now: read on the air | Sends now | Radio and app | have |  |
| FST4W (2 to 30 minutes) | 3 | 391 reports in 2 h; mostly 2200 and 630 m | Should fit | Likely | App only | missing | medium |
| MSK144 (bursts under a second) | 3 | 213 logged contacts; 57 reports in 2 h; 6 m, 2 m, off meteor trails | Should fit | After V/UHF works: needs sideband above 30 MHz | App only | missing | medium |
| Q65 (15 s to 5 minutes) | 3 | 211 logged contacts; 12 reports in 2 h; 6 m and up, moonbounce | Should fit | After V/UHF works: needs sideband above 30 MHz, and far more power for the moon | App only | missing | medium |
| JT65 | 2 | 54 logged contacts; 30 reports in 2 h; 96,535 since February; HF, moonbounce | Should fit | Likely | App only | missing | medium |
| PI4 | 2 | 31 reports in 2 h; VHF beacons | Should fit | After V/UHF works: a beacon's mode | App only | missing | medium |
| OHFD, Opera (OHFD 30, 60, 120) | 2 | OHFD 40, Opera 19 reports in 2 h; HF | Test first: specifications not read | Test first | App only | missing | not known |
| JT9, JT4, FST4 | 1 | JT9 4, FST4 2 reports in 2 h; HF, microwave | Should fit | Likely | App only | missing | medium |
| Older WSJT modes (FSK441, JT6M, ISCAT, JTMS) | 1 | none in either count; 6 m, 2 m | Should fit | After V/UHF works | App only | missing | medium |
| QRSS, DFCW (dots of 1 to 120 s) | ~1 | no count found; HF | Should fit: a slow waterfall you read by eye | Sends now: slow CW beacon | App only | part | medium |

## Amateur: pictures

| Mode | Use | Who and how many | Receive | Send | Where | Now | Size |
|---|---|---|---|---|---|---|---|
| SSTV: Martin 1, Scottie 1, Robot 36, PD120 | 3 | 316 logged contacts; HF, 2 m | Reads it now: Scottie 1 read on the air | Sends now: the picture comes from the app | Radio and app | have |  |
| SSTV, the other formats (Scottie 2, DX; Martin 2; Robot 72; PD50 to 290; Wraase; Pasokon) | ~2 | in the same count; HF, 2 m | Should fit: PD290 needs a wider picture line | Likely | Radio and app | missing | small, 1 KB |
| KG-STV, EasyPal digital pictures | 1 | none in either count; HF | Test first: EasyPal's specification not read | Test first | App only | missing | large |

## Amateur: data, mail and position

| Mode | Use | Who and how many | Receive | Send | Where | Now | Size |
|---|---|---|---|---|---|---|---|
| APRS (1200 baud on FM) | 5 | 57,763 stations a day on its internet side; radio carries 20.7% of the packets; 2 m, 144.390 MHz here | Reads it now: not tried on the air: needs a VHF antenna | After V/UHF works | Radio and app | have |  |
| LoRa APRS, Meshtastic | 5 | 8,800 or more LoRa APRS stations; 125 kHz wide or more | Can't: wider than our 48 kHz receiver | Can't | Neither | can't |  |
| Packet 1200 (AX.25, KISS) | 4 | 1,556 logged contacts; 28 reports in 2 h; 2 m, 70 cm | Reads it now | After V/UHF works | Radio and app | have |  |
| Winlink (mail; rides on ARDOP, VARA, PACTOR, packet) | ~4 | over 100,000 messages a month; HF, VHF | Should fit: by ARDOP or packet | Likely | App only | missing | large |
| Packet 300 | ~2 | no count found; HF | Should fit: modem written, not connected | Likely | Radio and app | part | small, 0.5 KB |
| IL2P, FX.25 (error correction for packet) | ~2 | no count found; with packet | Should fit: FX.25 is written for the radio on open pull requests (#182, #183); IL2P on a computer only | After V/UHF works: HF sooner | Radio and app | part | medium, 8 KB |
| Packet 9600 (G3RUH) | ~2 | no count found; 2 m, 70 cm, satellites | Should fit: 25 kHz fits our 48 kHz receiver | After V/UHF works: the FM chip won't take it: needs the main transmit path above 30 MHz | Radio and app | missing | medium, 5 KB |
| ARDOP | ~2 | 8% of one busy mail gateway's connections, early 2024; HF | Should fit | Likely | App only | missing | large |
| PACTOR 1 to 4 | ~2 | 5% of the same gateway's connections; HF | Closed: upper levels closed; the maker's own modem | Closed | Neither | closed |  |
| FreeDATA, Mercury, our own file mode | ~1 | no count found; HF | Should fit: ours is written, on a computer only | Likely | App only | part | large |
| Robust Packet | ~1 | 0 connections in an old Winlink count; HF | Test first: specification not read | Test first | App only | missing | not known |

## Digital voice

| Mode | Use | Who and how many | Receive | Send | Where | Now | Size |
|---|---|---|---|---|---|---|---|
| DMR | 5 | 320,264 IDs issued; 2 m, 70 cm | Test first: the radio's own DMR module: bench work open | Test first: by the module, after V/UHF transmit | Radio, by its DMR module | part | large |
| D-STAR | ~4 | 380 logged contacts; about 100,000 users by one estimate; 2 m, 70 cm | Test first: voice coder is proprietary: position and text could be read, voice not | Not likely: voice coder | App only | missing | large |
| System Fusion (C4FM) | ~4 | 58 logged contacts; estimates from 80,000 to 200,000 users; 2 m, 70 cm | Test first: voice coder is proprietary | Not likely: voice coder | App only | missing | large |
| FreeDV (RADE) (V1, V2) | 3 | 577 reports in 2 h; 78 stations on its live page when we looked; 375,213 reports since February; HF, 0.8 to 2.1 kHz | Should fit: too heavy for the radio's processor as far as we know | Likely | App only | leaving the radio | large |
| P25, NXDN | ~3 | estimates: P25 15,000 to 40,000, NXDN 5,000 to 15,000 users; 2 m, 70 cm | Test first: voice coder is proprietary | Not likely: voice coder | App only | missing | large |
| M17 (open voice) | ~2 | more than 170 reflectors; no user count found; 2 m, 70 cm | Should fit | After V/UHF works: needs the main transmit path above 30 MHz | App only | missing | large |
| dPMR | ~1 | no count found; UHF | Test first: the DMR module does it too | Test first | Radio, by its DMR module | missing | large |

## Marine

| Mode | Use | Who and how many | Receive | Where | Now | Size |
|---|---|---|---|---|---|---|
| AIS (ship positions) (9600 bit/s) | ~5 | about 400,000 devices heard in a year; the law covers about 100,000 ships; 161.975 and 162.025 MHz, 25 kHz | Should fit: fits our receiver, one channel at a time; prove it with a recording first | Radio and app | missing | medium, 6 KB |
| NAVTEX, SITOR-B (100 baud) | ~4 | 181 stations, 236 services; 518, 490, 4,209.5 kHz | Reads it now: read on the air | Radio and app | have | small, 0.5 KB |
| DSC (distress and calling) (100 baud HF, 1200 baud VHF) | ~4 | every large ship's distress set; no count found; 2,187.5 kHz and up; channel 70 | Reads it now: HF read on the air; VHF needs an antenna | Radio and app | have, receive | small, 2 KB |
| WeFax (weather charts) (60 to 240 lines a minute) | ~3 | coast stations worldwide; no count found; HF | Reads it now: read on the air | Radio and app | have, receive | medium |
| Inmarsat-C (speed not checked) | ~3 | no count found; near 1.5 GHz | Test first: inside the dial; needs a satellite antenna, and how well we hear up there isn't measured | App only | missing | large |
| ATIS (1200 baud) | ~2 | boats on inland waterways; no count found; marine VHF | Should fit: our DSC decoder is close | Radio and app | missing | medium, 2 KB |
| SITOR-A, NBDP (ship telex) (100 baud) | ~1 | no count found; HF | Should fit: on the NAVTEX decoder | Radio and app | missing | medium, 2 KB |
| NAVDAT (NAVTEX's successor) (15 to 25 kbit/s) | ~1 | trials only, as far as we found; 500 kHz and 4,226 kHz, 10 kHz wide | Should fit | App only | missing | large |

## Air

| Mode | Use | Who and how many | Receive | Where | Now | Size |
|---|---|---|---|---|---|---|
| ADS-B (aircraft positions) (1 Mbit/s) | ~5 | most airliners; 1,090 and 978 MHz, about 2 MHz wide | Can't: forty times wider than our receiver | Neither | can't |  |
| ACARS (2400 bit/s on AM) | ~4 | 315 of 912 stations on one listening network; 129 to 137 MHz | Should fit | Radio and app | missing | medium, 4 KB |
| VDL mode 2 (31.5 kbit/s) | ~4 | 354 of the same 912 stations; 136 MHz area, 25 kHz | Should fit: fits, but a big decoder | App only | missing | large |
| HFDL (aircraft on HF) (300 to 1800 bit/s) | ~3 | 53 to 72 listening stations; 15 or 16 ground stations; HF, 2.4 kHz | Should fit | App only | missing | large |
| SELCAL (tones that call one aircraft) | ~3 | airliners over oceans; no count found; HF and VHF AM | Should fit | Radio and app | missing | medium, 2 KB |
| Beacon names: NDB, VOR, ILS (Morse on AM) | ~2 | no count found; 190 to 535 kHz, 108 to 118 MHz | Should fit: the Morse decoder exists | Radio and app | missing | small, 1 KB |
| Distress beacons, 406 MHz (400 bit/s, half-second bursts) | ~2 | about 2.5 million registered; heard only in an emergency or a test; 406 MHz | Should fit | Radio and app | missing | medium, 3 KB |

## Weather and alerts

| Mode | Use | Who and how many | Receive | Where | Now | Size |
|---|---|---|---|---|---|---|
| Weather balloons (RS41 and others) (4800 baud) | 4 | about 610 balloons a day heard by 1,450 receivers (February 2024); 400 to 406 MHz | Should fit | App only | missing | medium |
| SAME (weather-radio alerts) (520.83 bit/s) | ~3 | every US and Canadian weather-radio station; no count found; 162.400 to 162.550 MHz | Should fit | Radio and app | missing | medium, 3 KB |
| Weather satellites: APT, LRPT | 2 | APT ended 19 August 2025; two Meteor satellites send LRPT; 137 MHz, about 150 kHz wide | Can't: LRPT is three times wider than our receiver | Neither | can't |  |

## Paging, tones, time and utility

| Mode | Use | Who and how many | Receive | Where | Now | Size |
|---|---|---|---|---|---|---|
| DTMF, DCS, five-tone, MDC1200 | ~4 | on most FM handhelds; no count found; FM | Should fit: CTCSS is in the panel; DCS is stored, not sent or checked | Radio and app | part | medium, 2 KB |
| RDS (station names on FM radio) (1187.5 bit/s) | ~4 | most FM stations; 88 to 108 MHz | Test first: whether the radio's own FM chip can hand it over isn't checked | Radio and app | missing | small, 1 KB |
| POCSAG (pagers) (512, 1200, 2400 bit/s) | ~3 | hospitals, fire halls, an amateur network; no count found; VHF, UHF | Should fit | Radio and app | missing | medium, 4 KB |
| ALE (automatic link setup), 2G (125 baud, 8 tones) | ~3 | government, military and some amateurs; no count found; HF, 2 kHz | Should fit | App only | missing | medium |
| FLEX (pagers) | ~2 | no count found; UHF, 900 MHz | Test first: specification not read | App only | missing | medium |
| Time signals (WWV) (1 bit/s) | ~2 | sets the clock with no GPS; CHU closed 22 June 2026; 2.5 to 20 MHz | Should fit: the long-wave ones are below our 100 kHz | Radio and app | missing | medium, 2 KB |
| Military modems: STANAG 4285, MIL-188-110, ALE 3G | ~2 | no count found; HF, 2.75 kHz | Should fit: the signal, rarely the content | App only | missing | large |
| DRM (digital shortwave radio) | ~2 | about ten broadcasters; HF, 4.5 to 20 kHz | Should fit | App only | missing | large |
| Trunked radio: TETRA, MPT 1327 | ~2 | no count found; VHF, UHF | Test first: not studied; much of it is scrambled, as far as we know | App only | missing | large |

## Satellites

| Mode | Use | Who and how many | Receive | Where | Now | Size |
|---|---|---|---|---|---|---|
| Amateur satellite telemetry (1200 and 9600 baud, several kinds) | ~2 | no count found; 2 m, 70 cm | Should fit: ISS packet and pictures already work by APRS and SSTV | App only | missing | medium |

## What to include, when building starts

- Put on the radio first, about 25 KB together: RTTY's other speeds, PSK63 and PSK125, the other SSTV formats, HF packet: settings on decoders we have; DTMF and DCS: ordinary FM repeaters use them; AIS receive: ships near you, with no computer; SAME weather alerts: the radio can sound an alarm by itself; FT2: the most used mode we don't have that is open; WWV clock: sets the time for FT8 with no GPS or internet; ACARS: the one busy air mode that is small enough.
- On the radio later, if room and interest hold: SELCAL and pagers; IL2P, FX.25 and packet 9600; FSK Hell-105; Beacon names, ATIS, ship telex, 406 MHz; RDS, if the radio's FM chip can give it.
- In the app, in this order: RADE voice; Winlink mail by ARDOP and packet; JT65, Q65, MSK144, FST4W and MFSK16; HF aircraft data, VDL mode 2 and weather balloons; ALE and M17; The rarely used modes last, to make the set complete.
- Leave alone: VARA and PACTOR: closed; ADS-B, LoRa and weather satellites: too wide for this receiver; Military and trunked systems: mostly scrambled, as far as we know.

## Hell

Our Hell reads and sends Feld Hell only. Nothing has been read on the air, and no Hell signal showed on PSK Reporter in 24 hours, so the way to hear one is a club net.
The club's North American nets run in FSK Hell-105, not Feld Hell: Wednesday 8:00 pm Eastern on 10.1425 MHz, Thursday 9:00 pm on 7.0695 MHz, Friday 9:45 pm on 3.585 MHz. Europe has nets on Saturday and Sunday.
So a useful Hell decoder needs these, in this order: Feld Hell (have), FSK Hell-105, FSK Hell-245. Those three cover the nets and the common calls we found. The others can live in the app.
It also needs each row printed twice, a tuning mark, a slant control, typing and stored messages. How much of that our Hell screen has isn't checked.

| Variant | Columns a second | Signal | Where |
|---|---|---|---|
| Feld Hell | 17.5 | on and off | have |
| Slow Hell | 2.19 | on and off | app |
| Feld X5 | 87.5 | on and off | app |
| Feld X9 | 157.5 | on and off | app |
| FSK Hell-105 | 17.5 | shifted, 55 Hz | radio, first |
| FSK Hell-245 | 17.5 | shifted, 122.5 Hz | radio, second |
| Hell 80 | 35 | shifted, 300 Hz | app |
| PSK Hell, Duplo, C/MT, S/MT | varies | phase or several tones | app |

## Could the DMR chip run RADE?

Not as far as we can find. A development kit does exist: the SCT3258 HDK, sold by CML. Its manual lists a board, a cable and control software for the maker's own firmware. It lists no compiler or code library for the chip's processor.
Speed is the bigger problem. The chip's clock tops out at 110.592 MHz. RADE V1 needs about 332 million multiply-adds a second to receive, so the chip would have to do three on every tick with nothing else to do. How many it can do isn't published.
The radio's main processor runs at 480 MHz and has the rest of the radio to run, so it looks tight too, but nobody has measured it. Timing RADE on a development board with the same processor family would settle that, with no radio needed.
The one thing left to ask CML or Sicomm is whether they let a customer load their own code.

## Not known yet

- How well the radio hears the marine, air and pager bands; whether the DMR module reads DMR (bench work open).
- Specifications not read: JTTY, ROS, Opera, OHFD, EasyPal, Robust Packet, FLEX.
- User counts for the marine, air and pager modes: none good were found.

## Sources

- [PSK Reporter statistics, 27 Dec 2026 21:10 UTC](https://pskreporter.info/cgi-bin/pskstats.pl)
- [Club Log report, 20 to 27 Dec 2026 (944,909 contacts)](https://clublog.org/dxreport.html)
- [WSPR Live, 24 h to 27 Dec 2026 21:11 UTC](https://wspr.live/)
- [APRS Live](https://aprslive.com/overview)
- [LoRa-APRS.org](https://lora-aprs.org/)
- [Pi-Star's copy of the RadioID list](https://www.pistar.uk/dmr_regcheck.php)
- [Digital voice estimates: MichiganOne](https://michiganonedmrtech.net/yaesu-system-fusion-ysf-vs-dmr-vs-nxdn-vs-p25-amateur-radio-focus-late-2025/)
- [Digital voice estimates: HB9V](https://hb9v.ch/en/dmr-hotspot-radioamateur-guide/)
- [M17, Wikipedia](https://en.wikipedia.org/wiki/M17_(amateur_radio))
- [Winlink, Wikipedia](https://en.wikipedia.org/wiki/Winlink)
- [One mail gateway's connections, Jan to Mar 2024](https://groups.io/g/K7UNI/topics)
- [AIS device count (a boating company's blog)](https://deckee.com/blog/recreational-vs-commercial-vessel-tracking)
- [AIS, Wikipedia](https://en.wikipedia.org/wiki/Automatic_identification_system)
- [AIS powers](https://vesselflag.com/ais-class-b-vs-class-a/)
- [NAVTEX stations](https://navtex.online/navtex)
- [NAVDAT, France to the IHO](https://iho.int/uploads/user/Inter-Regional%20Coordination/WWNWS/WWNWS14/WWNWS14-%20WWMIWS3_3-3_NAVDAT_France.pdf)
- [Airframes listening network](https://coverage.airframes.io/)
- [HFDL, Wikipedia](https://en.wikipedia.org/wiki/High_Frequency_Data_Link)
- [406 MHz beacon specification](https://www.cospas-sarsat.int/images/stories/SystemDocs/Current/T001-MAR-25-2022.pdf)
- [Beacon numbers (a beacon maker)](https://oceansignal.com/news/cospas-sarsat-and-beacon-registration-the-complete-guide/)
- [SondeHub, February 2024](https://github.com/projecthorus/sondehub-infra/wiki)
- [APT, Wikipedia](https://en.wikipedia.org/wiki/Automatic_picture_transmission)
- [Meteor satellites, December 2026](https://johnsonfrancis.org/techworld/weather-satellite-noaa-apt-meteor-m-lrpt-reception/)
- [CHU's closing](https://www.radioworld.com/news-and-business/headlines/canadas-chu-shortwave-time-station-to-be-silenced)
- [German weather service schedule](https://www.dwd.de/DE/derdwd/it/_functions/Teasergroup/sendeplan_rtty.pdf?__blob=publicationFile&v=2)
- [SAME, Wikipedia](https://en.wikipedia.org/wiki/Specific_Area_Message_Encoding)
- [Signal Identification Wiki (used to check nothing common was left out)](https://www.sigidwiki.com/wiki/Database)
- [Feld Hell Club nets](https://sites.google.com/site/feldhellclub/Home/nets)
- [Hell frequencies](https://www.hellschreiber.com/hellschreiber-frequencies.htm)
- [Hellschreiber, Wikipedia](https://en.wikipedia.org/wiki/Hellschreiber)
- [fldigi's Hell source, feld.cxx](https://github.com/w1hkj/fldigi)
- [PSK Reporter, totals by day, week and year](https://pskreporter.info/stats)
- [PSK Reporter reports by mode, collected since February 2026 (Ham Stats)](https://ham-stats.com/sources/pskr/)
- [SCT3258TD product brief (CML)](https://vyvoj.hw.cz/files/sct3258td_product_brief.pdf)
- [SCT3258 datasheet](https://cdn.hackaday.io/files/1642237026116832/SCT3258_datasheet_v2_0.pdf)
- [RADE V1 paper](https://arxiv.org/abs/2505.06671)
