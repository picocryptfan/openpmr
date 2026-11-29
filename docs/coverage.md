# Coverage: what "done" means for this project

The owner's measure (29 Nov 2026): "This project will be 100% successful when all the ham radio protocols, features, and needs are fulfilled by this radio and a phone or laptop, without the need of any other software."

This table is the list that measures it: one row per protocol, mode, app or feature, from OpenX6X00 and the X6100 GUI ([x6200-research](reports/x6200-research.md), [x6200-deep-dive](reports/x6200-deep-dive.md)) and from the wider ham radio list. Written 29 Nov 2026 from web sources, some unchecked: the evidence column of the report says which.

Where it runs: `radio` = fits our hardware alone (STM32H743, about 1 MB RAM, 1.125 MB application flash, 320x240 screen, no touch); `radio + phone` = the radio supplies the listed link and the phone or computer runs the rest; `closed` = no public specification found (named, nothing more). Status: `stock` = the stock firmware has it; `UHSDR` = UHSDR's code has it, not yet running on this radio; `planned` = has a roadmap item; `not planned` = nothing yet. Sizes are not measured on our hardware: "radio" rows are judged from evidence of the code running on STM32F4/F7/H7, Teensy 4 or similar, in the report.

| area | item | where | radio supplies | phone or computer part | open base (licence) | roadmap | status |
|---|---|---|---|---|---|---|---|
| voice | SSB, AM, FM, NFM | radio | RX/TX chain | none | UHSDR (GPLv3) | 10-30 | stock; planned |
| voice | WFM, broadcast FM (RDA5807 chip) | radio | chip control | none | none needed (chip driver) | 10-19 | stock; planned |
| voice | SAM, noise reduction, notch, AGC | radio | DSP | none | UHSDR (GPLv3) | 10-19 | UHSDR; planned |
| voice | voice recorder, voice keyer, voice messages | radio + phone | audio on USB; storage on SPI flash is small | recording to phone or PC storage; long keyer clips | none found for MCU; a phone app is ours | 65 | not planned |
| voice | spoken frequency and menus (accessibility) | radio + phone | frequency, mode over CAT | speech from the phone's text-to-speech | RHVoice (LGPL-2.1+, runs on Linux, not MCU) | 67 | planned |
| CW | keyer, paddles, memories, macros | radio | keying input | none | UHSDR (GPLv3) | 36 | UHSDR; stock; planned |
| CW | CW decoder | radio | audio | none | UHSDR (GPLv3) | 36 | UHSDR; planned |
| CW | CW trainer (Koch) | radio + phone | key or keyboard input | trainer app, word lists | none needed (ours) | 63-69 | not planned |
| CW | typed CW from a keyboard, send queue | radio + phone | keyer input over CAT | keyboard and text box | none needed (ours) | 51-54 | not planned |
| CW | CW over the network (keying by a remote client) | radio + phone | keyer input over the link | the remote client, timing | none found on MCU | 55 | not planned |
| CW | QRSS beacon | radio | keyer, timed | none | none needed | 63-69 | not planned |
| weak signal | FT8 | radio | audio, time | phone or PC for logging and uploads | ft8_lib (MIT; check); Pocket FT8 on Teensy 4.1 | 58, 28 | planned |
| weak signal | FT4 | radio | audio, time | as FT8 | ft8_lib | 58 | not planned |
| weak signal | FST4, FST4W | radio + phone | audio, time | decode on phone or PC | ft8_lib fork by howard0su (check); WSJT-X (GPLv3) | 28 | not planned |
| weak signal | JT65, JT9, Q65, MSK144 | radio + phone | audio, time | WSJT-X or similar on PC | WSJT-X (GPLv3); mfsk-core (GPL-3.0-only, unproven on MCU) | 28 | not planned |
| weak signal | WSPR beacon and decode | radio | audio, time; GPS for time | upload to WSPRnet needs internet | wsprd (GPLv3); RP2040 beacon projects | 62 | planned |
| weak signal | FT2 (new mode) | closed | n/a | n/a | no public specification found | none | not planned |
| keyboard | RTTY | radio | audio | none | UHSDR (GPLv3) | 36 | UHSDR; planned |
| keyboard | PSK31 (BPSK), PSK63 | radio | audio | none | UHSDR (BPSK31 only; GPLv3) | 28 | UHSDR; planned |
| keyboard | Olivia, Contestia, MFSK, THOR, DominoEX | radio + phone | audio over USB | fldigi on PC; browser decoder | fldigi (GPLv3); no MCU port found | 28 | not planned |
| keyboard | Hellschreiber | radio + phone | audio over USB | fldigi | fldigi (GPLv3) | 28 | not planned |
| keyboard | JS8Call | radio + phone | audio, time | JS8Call on PC | JS8Call, js8core (GPLv3); no MCU port found | 59 | planned |
| keyboard | NBEMS forms (flmsg, flarq) | radio + phone | audio over USB | fldigi suite | fldigi suite (GPLv3, flmsg licence unchecked) | 28 | not planned |
| keyboard | NavTex, DSC receive | radio + phone | audio | decoder on the phone | decoder licence not stated | none | not planned |
| images | SSTV receive and send | radio + phone | audio | picture display, storage | PicoSSTV (RP2040, licence unchecked); libsstv | 66 | not planned |
| images | WeFax, weather fax | radio + phone | audio | picture storage, fax schedules | decoder licence not stated | none | not planned |
| digital voice | FreeDV 1600, 700D, 700E | radio | audio, codec on the MCU | none | codec2, FreeDV (LGPL-2.1); UHSDR | 57 | UHSDR; planned |
| digital voice | FreeDV RADE | radio + phone | audio, CAT | RADE decoder on PC, Pi 4 class (needs 1 MB weights and about 300 MMAC/s) | rade_c (BSD-2-Clause) | 57 | not planned |
| digital voice | M17 | radio + phone | RF in and out | codec2 vocoder on phone; or MMDVM firmware | M17-Project MMDVM (GPLv2); codec2 (LGPL-2.1) | none | not planned |
| digital voice | DMR | closed | stock stack is a vendor SDK | n/a | stock DMR stack closed; open path is MMDVM (GPLv2) and mbelib (ISC) | 71 | stock |
| digital voice | D-STAR, System Fusion, P25, NXDN | radio + phone | RF and audio | modem and vocoder on host or MMDVM board | MMDVM (GPLv2); vocoders have patent licensing, no more said | 71 | not planned |
| packet | AX.25, KISS TNC | radio | audio | none | pico_tnc, vp-digi (check licences) | 60 | not planned |
| packet | APRS on air, 1200 baud | radio | audio, GPS position | map, messages, APRS-IS gateway | Direwolf (GPLv2+), LibAPRS lineage | 60 | stock (internet only); planned |
| packet | IL2P, FX.25 | radio | audio | none | esp32-ax25-modem (IL2P); Direwolf | 60 | not planned |
| packet | Winlink (Pat, ARDOP) | radio + phone | audio over USB, CAT, PTT | Pat mail client, ardopcf modem on the host | Pat (MIT), ardopcf (MIT) | none | not planned |
| packet | Winlink VARA | closed | n/a | n/a | closed, no public specification; XARA (MIT) and Mercury (GPL-3.0+) are not on-air compatible | none | not planned |
| packet | Winlink Mercury, XARA | radio + phone | audio, CAT | modem on host | Mercury (GPL-3.0+), XARA (MIT) | none | not planned |
| packet | FreeDATA | radio + phone | audio, CAT | Python modem on the PC | FreeDATA (GPL-3.0), codec2 data modes | 61 | planned |
| packet | VarAC | closed | n/a | n/a | closed, rides on VARA | none | not planned |
| packet | file and email transfer over HF | radio + phone | audio, CAT | host program | Pat, FreeDATA, fldigi | 61 | not planned |
| satellites | pass prediction | radio + phone | GPS time and position; TLE needs internet | TLE download, sky plot | SGP4 library (SparkFun, MIT; check) | 63 | not planned |
| satellites | Doppler correction | radio | frequency control; time and position from GPS | TLE from phone | SGP4 library | 63 | planned |
| operating aids | logging, ADIF | radio + phone | QSO info | log book, import and export | Wavelog (licence unchecked); ADIF format is open | 65 | planned |
| operating aids | QSL services (LoTW, QRZ, eQSL, Club Log) | radio + phone | none | uploads need internet and accounts | service APIs | 65 | not planned |
| operating aids | DX cluster | radio + phone | frequency, mode | telnet to the cluster, spots on the waterfall | DXSpider (licence unchecked) | none | not planned |
| operating aids | Reverse Beacon Network, PSK Reporter, WSPRnet spots | radio + phone | none | network clients | PSK Reporter code in OpenX6X00 (GPLv3) | none | not planned |
| operating aids | contests and exchanges | radio + phone | CW messages, serial numbers | contest logger, dupe check | not searched | none | not planned |
| operating aids | band plans per region, TX limits | radio | tables keyed by model | none | IARU plans | 20-30 | stock; planned |
| operating aids | propagation, solar data, NCDXF beacons | radio + phone | none | internet data | N0NBH solar data (hamqsl) | none | not planned |
| operating aids | grid squares, distance and bearing | radio | GPS position | none | none needed | none | not planned |
| operating aids | time sync from GPS, time stations, FT8 | radio | GPS or phone time over the link | phone clock | none needed | 62 | stock; planned |
| operating aids | activations (SOTA, POTA, WWFF, others), self-spots | radio + phone | frequency, mode | reference lists, spotting, maps | programme lists (licences unchecked) | none | not planned |
| repeaters | CTCSS, DCS tones, offsets, DTMF | radio | BK4819 chip | none | none needed (chip features) | 10-19 | stock; planned |
| repeaters | repeater directory import | radio + phone | memories over CAT | directory download | Open Repeater (CC0); RepeaterBook restricts bulk use | 47 | not planned |
| repeaters | scanning (memory, band, priority) | radio | RX control | none | none needed | 47 | planned |
| station gear | antenna analyser, SWR sweep | radio + phone | VSWR scan, sweep data | plot, bandwidth and impedance views | NanoVNA-D (GPL), EU1KY analyser (STM32F7, licence unchecked) | 69 | stock (VSWR scan); planned |
| station gear | ATU control and tune | radio | tuner lines | none | none needed | 20-30 | stock; planned |
| station gear | rotator, amplifier keying, band decode | radio + phone | band data over CAT or pins | rotator program, amp control | Hamlib (LGPL) | 56 | not planned |
| station gear | transverters, offsets | radio | per-band shift tables | none | none needed | none | not planned |
| station gear | external keyboard, paddles (USB or Bluetooth) | radio | USB host or Bluetooth | none | none needed | 45 | not planned |
| remote | CAT and Hamlib, flrig | radio + phone | CAT over USB, Bluetooth, TCP | host programs | Hamlib (LGPL) | 56 | stock; planned |
| remote | spectrum and waterfall on a big screen | radio + phone | spectrum stream | drawing, tap to tune | PanCAT (DJ0MZ); ours | 51-54 | stock; planned |
| remote | browser panel from a web app | radio + phone | the protocol over serial, Bluetooth or LAN | browser web app | ours; OpenX6X00 panel (LGPL-2.1+) | 51-54 | not planned |
| remote | TCI server for SDR programs | radio + phone | audio and IQ over the link | a TCI bridge in the app | TCI protocol (open spec); AetherSDR | 51 | not planned |
| remote | remote station over the internet | radio + phone | LAN or USB link | self-hosted VPN on the host | Tailscale or WireGuard (host side) | 55 | not planned |
| remote | USB audio sound card | radio | UAC1 stereo 48 kHz | host digital-mode programs | stock | 28 | stock |
| remote | audio over Bluetooth | closed | module's audio path; no public specification found for the stock module | n/a | not found | 45 | stock |
| remote | Ethernet network remote | radio | TCP 8081, UDP 8000, LwIP | stock PC software | stock | 46 | stock; planned |
| security | encryption and frequency hopping | radio | stock features kept and improved | key entry on the phone | stock; open design to be written | none | stock |
| security | firmware update with rollback | radio + phone | flash write tested restore path | update file from the phone | OpenX6X00 signed updates (design only) | 49 | not planned |
| security | settings and channel backup | radio + phone | memories, settings over CAT | file storage | none needed | 49 | planned |
| display | themes, screensaver, languages | radio | 320x240 screen, SPI flash | none | none needed | 68 | not planned |
| display | on-screen keyboard (encoder driven) | radio | screen | none | none needed | 31-35 | not planned |
| internet apps | internet radio, weather, flights, Zello, SVXConnect, DMR over internet | radio + phone | audio over USB | the phone's internet and apps | SvxLink, radio-browser.info, Open-Meteo | none | not planned |
| internet apps | Birdie calibration, RX recorder, walkie screen | radio | RX data, storage | none | none needed | 36-50 | not planned |
