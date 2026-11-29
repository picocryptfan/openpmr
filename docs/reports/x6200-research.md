# x6200-research: the X6200's open firmware, and the big screen on a phone or PC

Branch `x6200-research`, brief `docs/briefs/x6200-research.md`, 29 Nov 2026. Web research only, no code cloned or copied, no device. Web pages are summaries from a fetch tool: details to verify before we build on them are marked (check).

## 1. The open firmware
- OpenX6X00 ([site](https://openx6x00.org/), [repo](https://github.com/Guru-RF/OpenX6X00)) for the X6100 and X6200. Maintained by RF.Guru (ON6URE named). Releases about weekly (v0.3.9 on 6 Nov 2026, v0.3.13 later): very active.
- Lineage: a fork of the last open release (v0.127) of IU1WXY's X6100 firmware, which went closed from v0.128. That line builds on the R1CBU GUI ([gdyuldin/x6100_gui](https://github.com/gdyuldin/x6100_gui), LGPL-2.1+, 1,400+ commits) and Aether Radio's open X6100/X6200 control libraries and buildroots. Decoders credited to 1KO125.
- Licence: GUI LGPL-2.1+; JS8, WSPR and others GPL-3, so the image is GPLv3.
- Build: the radio has two halves. Xiegu's baseband firmware (DSP, RF, power, keyer) stays as is. A Linux image (Buildroot, an LVGL 8.3 GUI in C, a Python web configurator) runs on the radio's application processor and talks to the baseband over a link. We have no equivalent: ours is one MCU image.
- Install: write an image to a microSD card, boot from it. Stock stays in internal memory, so going back is removing the card. Updates in the radio are signature-checked and roll back on their own after failed starts. A good model for our update story (items 48-50): never leave the owner without a way back.
- The older IU1WXY line ([X6100 Link](https://x6100-link.it/), [fork](https://github.com/DF8MH/X6100-IU1WXY)) has a paid Android app, wfview access and a receive-only browser page.

## 2. Features worth borrowing, best fit first
1. Tap-to-tune on the spectrum and waterfall (MCU: touch is not ours; the phone or PC does it). Fits the app side.
2. Band plans per IARU region and per-band TX shift (MCU: tables keyed by model and band, as ours already are).
3. Memories and channels, memory scanner, receive-only scan (MCU: ties to roadmap 47).
4. RX recorder to storage (MCU: needs USB stick or flash room; the PC side can record from USB audio instead).
5. SWR scan view (MCU: we have the stock VSWR scan; draw a plot in the app).
6. Birdie calibration (MCU: a small table; cheap).
7. Themes, screensaver, main-knob acceleration (MCU: small; acceleration is cheap and users like it).
8. A choice between icon menus and text menus (MCU: our screen is small, keep text, fewer levels).
9. CW decoder, keyer with message queue and `{CALL}` macros, trainer (MCU: UHSDR has a CW decoder; macros and queue fit; trainer belongs to the app).
10. Digital modes: FT8, FT4, JS8, WSPR, PSK31/63, RTTY, Olivia, SSTV, WeFax, Winlink (MCU: FT8 and WSPR are tight on an H743 but FT8 has run on STM32F7 and H7 boards; the rest belongs on the phone or PC through USB audio, as roadmap 0.7 says).
11. DX cluster spots on the waterfall, PSK Reporter, Wavelog upload, logging (PC or phone side; the radio has no internet).
12. Band-stack and "go back to previous version" actions (MCU: band stacking is not on their feature page; ours is a small table).
Not worth copying: a 3D band scope (cost in CPU on a small panel).

## 3. How X6100 and X6200 users get the big screen
- Browser, over Wi-Fi or a USB Ethernet adapter: `/panel` (spectrum, waterfall, tap-to-tune, controls, S-meter, spots, browser audio and mic) and `/remote` (mirror of the radio's screen with its keys and knobs). Up to four browsers; a six-digit pairing code; one controller at a time. The pages talk to a WebSocket on the radio ([OpenX6X00 page](https://github.com/Guru-RF/OpenX6X00)).
- TCI v2.0 server (WebSocket, port 50001), carrying VFO, mode, meters, PTT, RX and TX audio; clients can be listen-only and the radio asks on screen before a network client transmits. Since v0.3.13 also over Bluetooth ([site](https://openx6x00.org/)). TCI spec: [ExpertSDR3/TCI](https://github.com/ExpertSDR3/TCI), summaries [pe5jw](https://github.com/pe5jw/tci-protocol-overview), [ON7OFF](https://pure-editions.com/on7off/TCI-Remote/TCI_Protocol_Reference.html). Text commands plus binary frames: IQ float32 (96-192 kHz), audio 48 kHz stereo float32 or int16. The base protocol has no standard FFT frame, so clients compute the spectrum from IQ (check).
- wfview: the stock X6100 (OS 1.1.7+) and the IU1WXY firmware appear to wfview as an Icom IC-705 over the network, port 50001 (X6100 Link page above). wfview's own rates: about 30 spectrum lines a second over network, 5-10 over USB ([wfview](https://wfview.org/wfview-user-manual/supported-radios-and-features/)).
- rigctld exists on the radio (mentioned only as a service never to expose over Tailscale Funnel). Tailscale on the radio gives remote use over the internet with no open router ports, self-hosted.
- Custom app: the paid Android X6100 Link app (VFO, spectrum, waterfall, audio over Wi-Fi).
- What users praise: not found in the sources read (the site has video links only).

## 4. Our options by link
Rates (our arithmetic): a 512-point frame at 8 bits is 512 bytes plus a small header, about 520 bytes. At 10 frames/s that is 5.2 KB/s (42 kbps); at 25 it is 13 KB/s (104 kbps). 16-bit audio at 48 kHz mono is 96 KB/s (768 kbps); stereo 192 KB/s.
| Link | What we have | Capacity | 512 pts at 10-25/s | + audio |
|---|---|---|---|---|
| USB-C | CDC-ACM plus UAC1, 48 kHz 16-bit stereo each way, full speed (hardware-reference) | 12 Mbps | easy | audio already works as a sound card |
| Bluetooth Classic SPP | stock module on USART1 at 115200 (stock-firmware.md); also does BLE and audio | link to the MCU is 115200 baud, about 11 KB/s | 10/s fits (5.2 KB/s), 25/s does not (13 KB/s) unless we send 256 points, delta or a faster baud (check what the module allows) | no: audio uses the module's own audio path, not the UART |
| BLE (GATT) | same module | phone-side 200-1000 kbps in practice ([sources](https://punchthrough.com/ble-throughput-part-4/)), but the 115200 UART is the limit | as above | no |
| Ethernet | PHY and LwIP; stock uses TCP 8081 and UDP 8000 (hardware-reference) | 10/100 Mbps | easy | easy (UDP) |
Existing pieces: PanCAT ([DJ0MZ](https://dj0mz.darc.de/)) is a Chromium web app over Web Serial reading the stock spectrum frame (and CAT); it works today with our CAT per `hamlib-check.md`. Hamlib 4.7 PMR-171 driver (model 40001) and Q900 (40002) cover control only. wfview does not know our radios; getting in means copying the Icom IC-705 network protocol: large work. TCI needs a host with a WebSocket server (the radio has LwIP, but a WebSocket server on the MCU is real work); for USB the app can be a TCI server on the PC that bridges USB to TCI clients.
Browser support (current, [Web Serial](https://caniuse.com/web-serial), [WebUSB](https://caniuse.com/webusb), [Web Bluetooth](https://caniuse.com/web-bluetooth)): Web Serial in Chrome and Edge 89+ on desktop, Firefox 151+ desktop, Chrome Android (USB serial from Chrome 148, Bluetooth RFCOMM from 138, [Chrome blog](https://developer.chrome.com/blog/serial-over-bluetooth)); none on iOS Safari. WebUSB in Chrome, Edge, Chrome Android; none in Firefox or iOS. Web Bluetooth (BLE only, not Classic): Chrome, Edge, Chrome Android; none in Firefox or iOS. Web Serial over Bluetooth SPP on desktop since Chrome 117, so a Classic SPP link can reach a browser without an app. An iPhone or iPad cannot use any of these in a browser: it needs a native app or the network.

## 5. Recommendation
- One protocol, layered: keep the stock CAT (PMR-171 frames, with spectrum 0x39) for PanCAT, Hamlib and the stock PC software; add one open framed protocol (roadmap 51) that carries control, a spectrum stream (push, with a rate and a point count the client sets) and audio only where the link has the room. Same bytes on USB CDC, Bluetooth SPP and a TCP port. Audio stays USB audio class on USB, and a UDP stream on the network; none over Bluetooth.
- Radio side: the protocol, a streaming spectrum frame (8-bit points, 256 or 512, frame number), the Ethernet TCP/UDP service, and a host-owned AT-command setup for the module (needs a baud change test, item 45).
- Phone or PC side: a web app first (Web Serial, Chromium, Chrome Android: covers PC, Chromebook and Android with no store and no install; PanCAT proves it), then native Linux and Android apps (items 53, 54) where the browser falls short: iOS, background audio, Bluetooth LE, mDNS discovery. A TCI bridge in the native app gives SDR programs a way in; wfview is not worth the IC-705 emulation.
- Order: 1) stream spectrum on USB with a push mode and `hamlib-check` against it (items 17, 33, 51); 2) a web app on that protocol (new item, before 53); 3) Ethernet service (46) with the same protocol; 4) Bluetooth module setup, baud and SPP (45); 5) native apps (52-54), a TCI bridge and Tailscale-style remote (55; a self-hosted option, no cloud); 6) Hamlib already covers 56 for control.
- Trade-offs: a web app is the quickest and cheapest to maintain but excludes iOS and cannot do Classic Bluetooth on every phone; native apps cover more but cost a second and third codebase. Bluetooth is the weak link because of the 115200 UART, not the radio of the module. Ethernet needs a cable or adapter in the field, which a portable operator will not always have; USB-C is the one link that has everything today.

## Roadmap changes the coordinator could make
- 51: define the spectrum as a push stream with client-set rate and points; say which links carry audio.
- New, before 53: a web app on Web Serial over USB-C and Bluetooth SPP (extends PanCAT's idea; works on Chrome Android).
- 45: add a baud-rate test of the module UART and a throughput check; decide SPP against BLE from it.
- 46: UDP spectrum and audio, and a TCI server only if wanted; a WebSocket server is the cost.
- 52: weigh web app plus thin native shells against two native codebases; keep iOS in the list as network-only.
- 55: say "Tailscale or WireGuard on the host side", never on the MCU.
- 49 and update story: copy OpenX6X00's rollback on failed boot (our update is flash, so a tested restore path first).
- 47, 6: scanning and Birdie calibration have a precedent in OpenX6X00.
