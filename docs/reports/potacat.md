# potacat: POTACAT against our phone and laptop plan

Branch `potacat`, brief `docs/briefs/potacat.md`, 1 Dec 2026. A design review, docs only. Theirs: the GitHub repository at its head of 1 Dec 2026 (pushed 14:21 UTC, release v1.14.9 of 29 Nov), its README, user guide, `docs/echocat-protocol.md`, `NOTICE` and `lib/ft2/` headers, and the two web pages. Nothing was run; their Windows Hamlib DLL was fetched only to read its strings, then deleted. Ours: `docs/link-plan.md`, `docs/protocol.md` §1-2 and §5-7, `docs/coverage.md`, `docs/roadmap.md` 51-56 and 75, `docs/reports/hamlib-check.md`, `docs/reports/web-log.md`.

## 1. What POTACAT is
- A desktop hub (Windows, macOS, Linux, a headless Pi; an Electron app, by its preload and renderer files) that runs on a computer next to the radio. It is the station: CAT, audio, the modes and the log all run there, and every other device is a client of it.
- Radio control: native FlexRadio, Icom over USB or the network, Elecraft K4, TCI (Thetis, Zeus), Kenwood FA/MD over serial or TCP, its bundled Hamlib `rigctld` (4.7.2 in the Windows build, the distro's on Linux) or a `rigctld` on the network (flrig). About 250 radios through Hamlib.
- Audio: the computer's sound devices (the radio's USB sound card or an interface). The modes run on the PC: FT8, FT4 and FT2 (its JTCAT engine), JS8, SSTV, PSK31, FreeDV receive (RADE too), WSPR, Winlink (bundled Pat; ARDOP, packet, the user's own VARA), APRS with an iGate, Mercury, and a CW keyer that takes MIDI paddles.
- Spots: POTA, SOTA, GMA, WWFF, LLOTA, DX cluster, RBN, PSKReporter, WSJT-X and a DXpedition list in one table and a map, filtered by band, mode, licence class and worked; one click tunes frequency, mode and CW offset. A `potacat://` link on a web page tunes too and never keys. Spots are drawn on SmartSDR and TCI panadapters, and on its own band scope for radios that send one.
- ECHOCAT Web (free): a page the desktop serves over https (port 7300, its own certificate). Control is JSON over a WebSocket; audio to and from the phone is WebRTC; PTT is hold-to-talk, with a server time-out and an emergency stop.
- ECHOCAT app: iOS and Android, $9.99 once, a closed program that speaks the same documented protocol.
- Laptop: the desktop app itself, or a second copy paired to the shack PC as a client.
- Sign-in: on a fresh install, LAN, Tailscale and local clients get full control with no token, unless the operator sets one. From the internet: a token, a paired device or a Cloud sign-in. Pairing is a QR on the desktop holding an https link with a token and the certificate's fingerprint after the `#`; a paired device's token lasts 180 days and renews with use.
- POTACAT Cloud (optional, $5 a month or $50 a year): an encrypted relay through Cloudflare's tunnel for homes behind carrier NAT or Starlink, a callsign hostname, log backup, and guest passes (Share My Rig) with a licence class, a power cap, an expiry and revoke.
- Licence: GPL-3.0-or-later as a whole (it builds in the JS8 modem from JS8Call-improved); files of their own also carry Apache-2.0 from the author. "POTACAT" and "ECHOCAT" are trademarks. Very active: 7 795 files, releases most weeks.

## 2. Side by side
| area | ours (plan; "built" = on the host, untested on the radio) | theirs (shipping) |
|---|---|---|
| running besides the radio | nothing: a browser talks to the radio | a PC or Pi at the radio running POTACAT, always on for remote |
| setup | USB cable and Chrome, or an Ethernet cable and the radio's address; accept on the radio | install, pick rig, port, baud and sound device; scan a QR for the phone |
| phone | web app: Android Chrome over USB or Bluetooth, any phone on the LAN page; iPhone LAN only until an app of ours | ECHOCAT Web or the app, always through the shack PC |
| laptop | the same web app on USB, Bluetooth or LAN; a Linux app for what a page can't do | the desktop app, or a second copy as a client |
| audio path, latency | USB sound card read by the page; LAN: raw 48 kHz 16-bit PCM in the WebSocket, 96 KB/s each way; none on Bluetooth; not measured | PC sound devices, WebRTC to the phone (compressed, jitter buffer); no figure stated |
| remote over the internet | planned (55): WireGuard in our app, pairing; Tailscale on a home Pi meanwhile | works: LAN, Tailscale, or the paid relay for carrier NAT |
| sign-in, security | listen-only until the operator accepts on the radio, per connection; one controller; plain http on the LAN | LAN and tailnet trusted by default; tokens, pinned https, 180-day devices, guest passes |
| TX safety | in the radio: TX check, 1 s PTT keep-alive, SWR trip, TX range, the operator takes control back | in the PC: a time limit on each TX, SWR guard where the radio reports it, emergency stop |
| spots | not planned (coverage: cluster, RBN, activations) | ten sources, table, map, filters, one-click tune, panadapter markers |
| logging, uploads | built: web app log (IndexedDB, ADIF 3.1, FT8 auto-log); LoTW, QRZ, Club Log need our app (65) | ADIF, live forwarding to about ten loggers, LoTW, Club Log, QRZ, award tracking |
| digital modes | on the radio: FT8, FT4, APRS built; CW keyer and decoder, RTTY; JS8, SSTV planned; RADE and PSK-family in the browser planned; FT2 counted closed | on the PC: FT8, FT4, FT2, JS8, SSTV, PSK31, FreeDV RX, WSPR, Winlink, APRS, Mercury, CW; RTTY not listed |
| memories, settings | every menu setting, key, the front panel, channels and backup over our protocol (built) | presets for power, RF and AF gain; only what the radio's CAT allows |
| spectrum | push stream, 512 points to 30 a second, every link | band scope for radios that send one; not ours through Hamlib |
| offline | radio alone runs the modes; web app over USB or the LAN page with no internet | CAT, modes and log offline on the PC; spots need the internet |
| cost to the user | free; an Ethernet cable or adapter for the LAN | free desktop and page; app $9.99; relay $5 a month; a PC |
| radios | PMR-171, then TBR-119 and Q900 | about 250 |

## 3. Where each is better, against the owner's measure
Ours:
1. No other software: the radio is the server, and a phone or laptop needs only a browser. POTACAT is itself the other software, on a PC that has to sit at the radio, which a park activator would carry into the field.
2. Complete control: every setting, menu, key, memory and the spectrum, as the owner asked. Through CAT, POTACAT reaches frequency, mode, PTT and a few levels.
3. TX safety lives in the radio and holds whatever the client does: a crashed tab or a pulled cable unkeys within 1 s. Theirs stops when the PC is working; a hung PC is left to the radio's own timer.
4. Consent at the radio before anyone can key it. Their fresh install lets any device on the home network or tailnet key with no prompt.
5. The modes run on the radio with no phone at all (FT8, APRS, CW; JS8 planned), and nothing costs money or needs an account.

Theirs:
1. It ships and is in use, with weekly releases; nearly all of ours is built on the host and not yet run on the radio.
2. Remote over the internet works today, carrier NAT included, and its WebRTC audio suits a cell link. Our 55 is a plan: its WireGuard route needs a home end the internet can reach, which carrier NAT and Starlink prevent, and our raw PCM is 768 kbit/s each way.
3. The hunt-and-log loop: spots, one-click tune, activation logging and uploads. Our coverage leaves spots "not planned" though they are a daily need; for a portable QRP radio, POTA may be a big share of use (a guess).
4. iPhone anywhere, over https, through their page or app; ours needs a LAN cable and a router, or an iOS app we haven't planned.
5. Easier lasting sign-in: a QR pairing, devices that stay paired, guest passes with power caps and expiry. Ours asks at the radio on each connection; the owner's pairing mode (55) is not designed yet.

## 4. What to take
| idea | where | size | doc to change |
|---|---|---|---|
| Spots: POTA, SOTA, WWFF from their public APIs (CORS to check: it decides page, radio or our app); cluster and RBN by telnet from the radio on the LAN or our app; filters; tap to tune; markers on the waterfall | web app first, radio markers later | medium each | `coverage.md` rows DX cluster, RBN, activations; a roadmap 0.6 item |
| Activation logging: park reference, several parks at once, POTA export, self-spot | web app (`web/log.js`) | small to medium | `coverage.md` activations, logging; roadmap 65 |
| QR on the radio's screen: its LAN address now, a pairing token and certificate pin later | radio and web app | small, then medium | `link-plan.md` "Where the web app comes from" 1; `protocol.md` §2.4; roadmap 55 |
| Name carrier NAT in 55: an outbound link from home (Tailscale on a Pi, or the radio dialling out to a relay the owner runs); no paid relay of ours | radio and our app | large | roadmap 55; `coverage.md` remote station row |
| Compressed audio (Opus) for the internet; raw PCM stays on the LAN | our app, or the radio if its CPU allows (check) | medium | `link-plan.md` "One open protocol"; roadmap 55 |
| Guest or limited control: a power cap and an expiry per session, inside the TX range | radio (`firmware/opctl`) | small to medium | `protocol.md` §2; roadmap 55 |
| Tune links: the web app reads `#tune=<Hz>&mode=<m>`, shows it, never keys | web app | small | `web/README.md` |
| FT2: their encoder and decoder (C on ft8_lib, 4-GFSK near 41.7 baud, 105 symbols, a WASM build) | radio, beside FT8 (RAM to check; on-air decodes to check) | small to medium | `coverage.md` FT2 row; roadmap 58 |

Can POTACAT drive our radio as it stands: for CAT, yes, through its Hamlib route. The Windows build's Hamlib is 4.7.2 with the guohetec backend (model 40001, seen in the DLL's strings), the version `hamlib-check` passed 33 rows against on the host: frequency, mode, PTT and VFO work; split never reaches the radio; RTTY, PKTLSB and PSK have no table entry and leave the radio in USB. On Linux it needs a distro Hamlib of 4.7 or later. Its Kenwood route can't work: our CAT isn't Kenwood. Audio needs our USB sound card (roadmap 28, not built), so FT8 or remote SSB through POTACAT waits on that, and none of it has run on the radio. Our spectrum, settings and memories stay out of its reach unless someone writes a POTACAT driver for `protocol.md` (medium; their code, their call). Whether `rigctld` lowers RTS after opening is still open (`protocol.md` §6.5).

Licence: their code is GPL-3.0-or-later, so it can go into our GPLv3 fork with its notices kept. Files with their Apache-2.0 header can also be taken under Apache-2.0. The `lib/ft2/` files carry no such header in their first lines, so take them as GPL. Our repository and web app state no licence today, so GPL code placed in the web app makes the web app GPL. ECHOCAT mobile is closed, so from it we take ideas only; the two names are not ours to use. Their user guide's last line still says MIT; their LICENSE file and README say GPLv3.

## Docs made out of date
- `coverage.md` FT2 row: "no public specification found" no longer holds; there is an open GPL implementation (on-air compatibility not checked).

## Next
- The owner decides which of §4 go into the plan; nothing in our plan docs was changed.
