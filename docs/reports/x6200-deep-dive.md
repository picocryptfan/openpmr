# x6200-deep-dive: every protocol and app, the screen, and where each runs

Branch `x6200-deep-dive`, brief `docs/briefs/x6200-deep-dive.md`, 29 Nov 2026. Web research and a read-only look at `uhsdr/`; no device, no code cloned or copied. Builds on [x6200-research](x6200-research.md). Web text came through a fetch tool's summary: items marked (check) are to verify before building on them. The full list is `docs/coverage.md` (75 rows).

## 1. Inventory: OpenX6X00 and the X6100 GUI
- Sources: [OpenX6X00 README](https://github.com/Guru-RF/OpenX6X00), [site](https://openx6x00.org/), [GUI repo](https://github.com/gdyuldin/x6100_gui). The last 53,000 characters of the site page were not read.
- It is a Linux image on a card (Buildroot, LVGL 8.3 GUI in C, Python web configurator) on the radio's application processor, with Wi-Fi, USB Ethernet, GPS, a 800x480 screen, SD storage and a baseband board doing the RF. Almost every app is an existing open program wrapped in the GUI, not new code. Our MCU cannot run any of those programs as they are.
- Digital modes: FT8, FT4 (ft8_lib), FT2 (licence not stated), JS8 (js8core, GPL-3), WSPR (wsprd, GPL-3), PSK31/63, Olivia, Contestia, RTTY, JTTY, SSTV, WeFax, NavTex (decoders, licences mostly not stated), RADE (BSD).
- Winlink: Pat (MIT), ardopcf (MIT), Mercury (GPL-3.0+), XARA (MIT, VARA-compatible); a mail app on the radio. CPU: Mercury 39% of the X6100 while listening.
- CW: decoder, keyboard keying, queue and macros, trainer, paddles, QRSS.
- Logging and spots: DX cluster, RBN, PSK Reporter, Wavelog, QRZ, WSJT-X UDP out, eleven activation programmes (Field Ops) with offline lists and GPS.
- Voice and internet: Zello, SVXConnect, simplex repeater, DMR listen (mbelib, ISC), internet radio, weather, flights, HF air band, CB.
- Radio features: Birdie Cal, SWR scan, scanner, recorder, memories, band plans, TX shift, transverters, voice messages, themes, speech (RHVoice).
- Remote: browser panel and screen mirror, TCI 2.0 (WebSocket), Tailscale, web configurator, SSH, signed updates with rollback.
- Not found: the licence of most decoders, the pixel layout of the apps, FT2's specification.

## 2. The screen
- OpenX6X00's screen is 800x480 (manual), so its layout is not a 320x240 model: a status bar (VFO, mode, AGC, preamp, icons), S-meter, two knob-label lines, a bar of five soft buttons in pages, and a waterfall filling the rest; the buttons hide after 3, 5 or 10 s so the waterfall grows ([manual](https://raw.githubusercontent.com/Guru-RF/OpenX6X00/main/docs/MANUAL.md)). An APP grid of tiles is picked with the multi-function knob. Decoder text sits over the waterfall or full screen. Pixel sizes: not found.
- Others (searched; details from summaries): UHSDR shows decoded CW, RTTY and PSK as a running text line ([wiki](https://github.com/df8oe/UHSDR/wiki/Digimodes)). Malahit DSP4s: 480x320 touch; S-meter and frequency on top, spectrum then waterfall, a bottom row of RADIO, AUDIO, VISUAL, NR, MODE, BAND; "pan percent" splits spectrum and waterfall ([DSP2 notes](https://manuals.plus/m/af0451b41c16ae7aa52cb5ba21e56e306dfe9d7141d33ea864f79a3f624d3f03)). QMX: 2x16 character LCD, one menu tree shared with a terminal, meters drawn in character cells ([manual](https://qrp-labs.com/images/qmx/manuals/operation_1_02_002.pdf)). KX2 and KX3: tap and hold on every key, menu entries stand in for knobs on the smaller radio ([KX2 manual](https://ftp.elecraft.com/KX2/Manuals%20Downloads/KX2%20owner's%20man%20B2.pdf)). The FT-817 and FT-818: not searched.
- Ideas for 320x240, no touch (ours):
  1. Fixed top strip (frequency, mode, S-meter, TX/RX, clock, link icons), 24 px; bottom label row of four keys, hides after 5 s; spectrum 60 px over waterfall, the rest text.
  2. Split slider: a key held with the encoder moves the spectrum/waterfall boundary (Malahit's pan percent).
  3. Decoder view: waterfall shrinks to 40 px, below it 8 lines of decoded text (CW, RTTY, PSK, FT8 list); encoder scrolls, a key marks a line to reply or log.
  4. FT8 view: left a list of decoded calls (sorted by distance or new), right the QSO state; encoder picks a call, one key replies.
  5. App launcher: a 4x3 icon grid, the encoder picks, a press opens, long press goes back; hide unused apps.
  6. Tune by encoder with acceleration; a marker on the waterfall moves with it; a key snaps to the nearest decoded signal.
  7. Text entry by encoder (letter wheel) for callsigns and messages, and a phone keyboard when linked.
  8. Link screen: shows USB, Bluetooth and LAN state, and the code to pair the phone.
  9. SWR sweep: the plot at full width with the minimum marked and bandwidth in numbers.
  10. Screensaver or low-power dim: big clock and frequency only.

## 4. Where each runs (from coverage.md)
- Counts: radio 30, radio + phone 40, closed 5 (VARA, VarAC, FT2, DMR stack as stock, Bluetooth audio path). Radio-alone items follow evidence of the code on STM32F7, Teensy 4 or RP2040; none is measured on our H743.
- Evidence on microcontrollers: ft8_lib decodes FT8 in about 200 KB RAM and is used by Pocket FT8 on Teensy 4.1 and an STM32F746 board ([ft8_lib](https://github.com/kgoba/ft8_lib), [Pocket FT8](https://github.com/DD4WH/Pocket_FT8), [DX-FT8](https://github.com/WB2CBA/DX-FT8-FT8-MULTIBAND-TABLET-TRANSCEIVER/blob/main/README.md)). UHSDR supports FreeDV, RTTY, PSK and CW; 700D needs an F7 or H7 ([UHSDR discussion](https://github.com/df8oe/UHSDR/discussions/1890)). Codec2 runs on an STM32F4 ([codec2](https://github.com/drowe67/codec2)). RADE needs a Pi 4 class CPU, about 1 MB weights and 300 MMAC/s ([FreeDV](https://freedv.org/radio-autoencoder/)). SSTV decode on an RP2040 ([PicoSSTV](https://github.com/dawsonjon/PicoSSTV)); AX.25 on RP2040 and ESP32 ([esp32-ax25-modem](https://github.com/luisesn/esp32-ax25-modem)); SGP4 on Arduino ([SparkFun SGP4](https://github.com/sparkfun/SparkFun_SGP4_Arduino_Library)); antenna analysers on STM32F7 and H7 ([EU1KY H745](https://github.com/EU1KY/eu1ky_aa_v3_h745)). Not found on a microcontroller: JS8, Q65, MSK144, JT65, Olivia, MFSK, Hellschreiber, Winlink modems, FreeDATA. A Rust WSJT-family library aims at embedded but is unproven ([mfsk-core](https://crates.io/crates/mfsk-core)).
- The phone or computer brings: internet (spots, uploads, TLEs, directories), a big screen and keyboard, storage, GPS where the radio has none, and the CPU for RADE, Winlink modems, FreeDATA, JS8. The radio supplies USB audio, CAT, PTT, spectrum and time.

## 5. The web app, per platform
- Web Serial: Chrome and Edge on desktop; Chrome Android over Bluetooth RFCOMM since 138 and wired USB from 148 (sources disagree) ([Chrome blog](https://developer.chrome.com/blog/serial-over-bluetooth)); Firefox: desktop 151 and later, not on Android (corrected by the coordinator from [caniuse](https://caniuse.com/web-serial), 29 Nov 2026; the job's summary said Nightly only); iOS: none.
- WebUSB: Chrome, Edge, Chrome Android; none in Firefox and Safari or on iOS ([WebKit opposes](https://web-platform-dx.github.io/web-features-explorer/features/webusb/)). Web Bluetooth: BLE only, Chrome and Edge; iOS only through the Bluefy browser (BLE; Web Serial not in the public app) ([sources](https://pnnsoft.com/blog/detail/bluefy-the-web-ble-browser-for-ios)).
- Web Audio with the radio's USB sound card: works on desktop and Android Chrome; on iOS Safari USB input is unreliable (WebKit bug [211192](https://bugs.webkit.org/show_bug.cgi?id=211192)). Not tested by us.
- WebSocket over the LAN: an https page may open ws:// to a private IP, `.local` name or localhost only after Chrome's local-network permission (Chrome 142 and later; WebSockets 147) ([Chrome guide](https://developer.chrome.com/docs/modern-web-guidance/guides/security/local-network-access)); Firefox and Safari block it as mixed content. So a radio-served page over plain http on the LAN is the simple route.
- Where the page comes from: served by the radio over the LAN (works everywhere with a browser, no Web Serial); a cached offline web app (installable, needs one visit over https); the radio as a USB drive holding it. `file://`: MDN lists it as a secure context ([MDN](https://developer.mozilla.org/en-US/docs/Web/Security/Defenses/Secure_Contexts)), one tutorial says Web Serial is blocked there; nobody tested `requestPort()`. Not found: a test needs a short try in Chrome (item for the owner's machine, no radio needed).
- Only a native app: iOS for serial and Bluetooth, Classic Bluetooth on desktop, background audio, mDNS discovery, a TCI bridge, the Python and C modems.

## Ten items to build first, and why
1. USB spectrum push stream plus a web app on it (51, 53): one link every platform but iOS has.
2. FT8 and FT4 on the radio with ft8_lib (58): proven on Teensy 4.1 and STM32F7, fits the screen ideas.
3. CW decoder, macros and keyer memories (36): UHSDR has it, cheap.
4. USB audio, CAT and PTT checked with WSJT-X, JS8Call, fldigi, Pat, FreeDATA (28, 56, 61): covers the weak-signal, keyboard and Winlink rows with no radio code.
5. FreeDV 1600 and 700D (57): UHSDR has it; the H7 is the target it names.
6. Band plans, memories, scanner (47): table work.
7. APRS 1200 baud and a KISS TNC (60): small code on other MCUs, plus phone map.
8. Logbook with ADIF, PSK Reporter and Wavelog through the phone (65): the phone's internet.
9. SWR sweep plot and bandwidth (69): stock has the sweep.
10. Satellite Doppler from GPS (63): SGP4 fits an MCU; GPS fitted is unconfirmed.

## Roadmap changes the coordinator could make
- 28: split into "audio, CAT, PTT test against each program", one per program, as they are the test of the owner's measure.
- 51: add TCI and an HTTP/WebSocket service in the radio's LAN stack; add the browser permission notes above.
- 53/54: web app first, then native for iOS gaps (as in x6200-research); add the `file://` and USB-drive test.
- 57: say RADE is a phone or computer part, 1600/700D the radio's.
- New: scanner and directory import (47) gets Open Repeater (CC0); RepeaterBook not for bulk use.
- New items for rows with none: M17 and MMDVM modes, DX cluster and spots, contest exchanges, activation lists, NBEMS, QSL uploads.
- 71: DMR stays stock; D-STAR, Fusion, P25, NXDN and M17 join it as one item.
