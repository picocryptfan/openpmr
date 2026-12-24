# App design: the web app, and native apps for what a page can't do

Written 3 Dec 2026 (app-design), for roadmap 52-54. The owner's goal: "i want to be able to completely control the radio and settings 100% from either a phone or laptop's extension application", and done means every need met by the radio and a phone or laptop, "without the need of any other software". Builds on the [link plan](link-plan.md) and the [protocol](protocol.md).

How sure: **K** known (this repository's docs, the coordinator's caniuse check of 29 Nov 2026, our own tests, or a check made this session); **M** from memory as of mid-2026, not checked this session (no web search): confirm before building; **G** a guess. Coverage rows are numbered by their place in the table in `docs/coverage.md` at 14282ed (77 rows; row 1 is SSB, AM, FM, NFM).

The rule over every choice here (the owner, 5 Dec 2026): "Make it seamless for the user. Always." No commands, no driver installs, no settings to find: the app and its start scripts do any setup themselves (a password window at most), and the best method is the default.

## 1. What a page can do, by platform

| | Chrome, Edge on Linux, Windows, macOS | Firefox desktop | Safari, macOS | Chrome, Android | Firefox, Android | iPhone, iPad, any browser |
|---|---|---|---|---|---|---|
| USB serial (Web Serial) | yes, 89+ (K; tested in headless Chromium on Linux) | 151+ (K) | no (K) | wired from 148, sources disagree (K, check) | no (K) | no (K) |
| USB serial by WebUSB | Linux, macOS yes; on Windows the system's serial driver holds the port (M) | no (M) | no (M) | yes: Android binds no driver to CDC-ACM, so a fallback if wired Web Serial is missing (M) | no (M) | no (M) |
| USB audio in (receive audio, the radio's UAC1) | yes, chosen by device (M; untested by us, K) | yes (M) | yes (M) | yes, Android routes a plugged USB card as the input (M); the page's device choice may be ignored (G) | likely (G) | unreliable, WebKit bug 211192 (K) |
| USB audio out (TX audio, `setSinkId`) | yes (M) | 116+ (M) | no `setSinkId`, the system output only (M) | no `setSinkId`, but Android sends all output to a plugged USB card (M) | as Chrome (G) | not usable (K, as above) |
| Bluetooth classic SPP | Web Serial over SPP, 117+ (K) | only if the system shows SPP as a serial port (K, check) | no (K) | Web Serial over RFCOMM, 138+ (K) | no (K) | no; even a native iOS app needs Apple's MFi programme for classic SPP (M) |
| Bluetooth LE (Web Bluetooth) | Windows, macOS yes; Linux partial or behind a flag (M) | no (M) | no (M) | yes (M) | no (M) | no (M) |
| LAN page, `http://` and the radio's address | yes (K) | yes (K) | yes (K) | yes (K) | yes (K) | yes (K) |
| Secure-context features on that `http://` page | off (M, firm) | off (M) | off (M) | off (M) | off (M) | off (M) |
| Running hidden or with the screen off | a hidden tab woken once a minute after 5 min, a tab playing sound spared (M); a sleeping laptop stops everything | throttled likewise (G) | throttled likewise (G) | frozen within minutes of screen off or another app (M) | frozen likewise (G) | suspended within seconds (M) |
| Screen kept on (Wake Lock, secure context only) | 84+ (M) | 126+ (M) | 16.4+ (M) | 84+ (M) | 126+ (M) | 16.4+, never on the LAN page (M) |
| Files | open by chooser, save by download, save in place (File System Access) (M) | chooser and download (M) | chooser and download (M) | chooser and download; save in place to check (G) | chooser and download (M) | chooser, download to Files (M) |
| Raw TCP and UDP | no (K); Direct Sockets only for installed Isolated Web Apps (M) | no (K) | no (K) | no (K) | no (K) | no (K) |
| HTTP to other sites | only where the site sends CORS headers (K: the web's rule; each site to check) | same | same | same | same | same |
| Notifications | yes on `file://` or https (M) | yes (M) | yes (M) | yes, through a service worker (M) | yes (M) | only for a page added to the home screen, 16.4+ (M) |
| The device's location | from Wi-Fi, coarse (M) | same (M) | same (M) | the phone's GPS (M) | GPS (M) | GPS on https only, so not on the LAN page (M) |
| Speech (row 5) | yes, also on `http://` (M) | yes (M) | yes (M) | yes (M) | yes (M) | yes (M) |

- The `http://` LAN page is no secure context, so every browser turns these off there: the microphone, location, Wake Lock, notifications, service workers (no offline copy from the radio), AudioWorklet and shared memory for WebAssembly threads (M, firm). The page still shows everything, plays the radio's audio by Web Audio and sends controls and key events; it can't take the phone's microphone for TX voice over the LAN, or the phone's location. Fixes: https on the radio with a certificate the browser warns about once (TLS on the MCU, RAM to check), or our app, whose page is a secure context (§3). The USB routes (`file://` or an https copy) keep them all; `file://` waits on the owner's test in the link plan.
- A page keeps no link with a phone's screen off: the radio closes a session 5 s after the last frame ([protocol](protocol.md) §2). The radio's own work (FT8, APRS, JS8, the WSPR beacon) goes on without it; only what the phone itself must do meanwhile needs the app.
- Whether the radio's add-on Bluetooth module offers LE is unknown ([hardware reference](hardware-reference.md): the module's part isn't identified), so nothing here relies on LE.

## 2. What only a native app gives

| row | item | why a page can't | what our app does |
|---|---|---|---|
| 33 | APRS on air: the APRS-IS gateway | APRS-IS is a TCP login (port 14580, M) | an iGate both ways with the user's passcode; TX only with control, inside the TX range |
| 44 | QSL services | LoTW takes uploads signed with the user's certificate (TQSL's format, M); QRZ, eQSL and Club Log may refuse a page (CORS, check) | signs and uploads; keys and certificates in the system keystore |
| 45 | DX cluster | telnet | a telnet client; spots to the web app's list and waterfall (roadmap 86) |
| 46 | RBN, PSK Reporter, WSPRnet | RBN is telnet; PSK Reporter takes reports by UDP | telnet and UDP (or the radio on the LAN, the row's other route) |
| 65 | remote station over the internet | no tunnel, no connection in, no screen-off running | WireGuard in the app (roadmap 55), Opus audio, a foreground service |
| 74 | internet apps: linked repeaters | SvxLink-style links are TCP and UDP | a reflector client between the network and the radio's audio |
| 64 | TCI for SDR programs (compatibility) | a page can't listen on a port | a TCI server in the app, later; not on the route to done |
| none | the phone as microphone or GPS over the LAN | no secure context on `http://` | the app's page is a secure context and reaches the radio through native code |

- CORS fallback: rows 16 (WSPRnet upload), 41 (TLEs), 49 (solar data), 52 (POTA, WWFF; SOTA left out), 54 (Open Repeater) and reading spots in 46 run in the page where the site allows it, and through the app's fetch where it doesn't.
- Row 35 (Winlink) needs the app only for the internet route to Winlink's servers, which is telnet (M); its radio route is a page's. Row 28 names iOS by our app: it waits, since iOS uses the LAN page (roadmap 52).
- A page alone is enough for every other `radio + web app` row, on a Web Serial browser or the LAN page: 5, 10, 14, 15, 20, 23, 26, 28, 35, 37, 38, 40, 43, 47, 58 (Web Serial, desktop), 62, 63, 68, 71, and 41, 49, 52, 54 where CORS allows. Built so far: 63 (untested on the radio); 54 and 71 are in progress. The status column is the record.

## 3. The toolkit

| | Tauri 2 | Capacitor | our own WebView shells | Kotlin (Compose) | Qt 6 | Flutter |
|---|---|---|---|---|---|---|
| reuse of `web/` and its tests | all of it; `node --test web/test/` unchanged | all | all | none of the page; the codec rewritten, held to `firmware/oproto/vectors.json` | plain JS logic in QJSEngine (M), UI rewritten; no Qt WebEngine on Android (M) | none: Dart, or a WebView plugin |
| USB serial, Android | no WebView has Web Serial or WebUSB (M): a Kotlin plugin on usb-serial-for-android (MIT, M) | same; community plugins of unknown quality (G) | same, ours | direct | Qt Serial Port has no Android (M): JNI | `usb_serial` plugin (M) |
| USB audio, Android | WebView `getUserMedia` with a permission hook (M), USB choice unsure (G); else Kotlin `AudioRecord` feeding the page | same | same | `AudioRecord` with a preferred device (M) | Qt Multimedia (M) | plugins (G) |
| Bluetooth classic, Android | a Kotlin plugin, RFCOMM socket (M) | same | same | direct | Qt Bluetooth does RFCOMM (M) | thin plugins (G) |
| raw sockets, tunnel | Rust on both systems; boringtun (BSD-3-Clause, M) | plugins; WireGuard by a VpnService (M) | Kotlin on Android, another language on Linux | `java.net`; wireguard-android (Apache-2.0, M) | `QTcpSocket`, `QUdpSocket` (M) | `dart:io` (M) |
| background service | a foreground service in a Kotlin plugin; the link's logic in Rust, since a hidden WebView's timers stop (G) | same, the logic in Kotlin | same | direct (M) | QtAndroidService, awkward (M) | a plugin (M) |
| size | Linux a few MB on the system's WebKitGTK (M); APK 10-20 MB (G) | APK 3-6 MB (G) | the smallest (G) | APK 3-8 MB (G) | 25-40 MB per ABI (M) | 8-15 MB per ABI (G) |
| build on this machine | cargo, rustc, java, adb and `~/Android/Sdk` present (K); NDK unchecked | Node present (K); Gradle by its wrapper | Gradle and a Linux toolkit | Gradle by its wrapper | `qmake6` present (K); Android kit unchecked | no Flutter SDK (K) |
| licence with GPLv3 | MIT or Apache-2.0 (M) | MIT (M) | Apache-2.0; WebKitGTK LGPL (M) | Apache-2.0 (M) | LGPLv3 or GPLv3 (M) | BSD-3-Clause (M) |
| one codebase, Linux and Android | yes, since 2.0 (Oct 2024, M) | no Linux target (M) | two shells | JVM desktop by Compose Multiplatform (M) | yes | yes |

**Recommendation: Tauri 2**, one app for Linux and Android around `web/` as it is.
- It keeps the owner's code rule (link plan): the logic stays in `web/`'s plain JS files and their node tests. The app adds a transport class beside `SerialTransport` in `web/link.js` and one fetch, telnet and UDP bridge, so a feature such as the cluster is written once in `web/` and also runs in a browser wherever the web allows it.
- Its Rust core does on both systems what a page can't: sockets, the WireGuard tunnel, HTTP without CORS, certificate signing, serial on Linux. Kotlin plugins only for what Android keeps to itself: USB host serial, Bluetooth RFCOMM, the foreground service, the USB sound card's routing.
- The app's page is served from the app's own origin, a secure context (Tauri's https scheme option on Android, M), so on Android it gets the microphone, GPS, Wake Lock and AudioWorklet the LAN page lacks.
- Licences fit GPLv3, and nothing needs Google Play Services. Rust and an Android SDK folder are already on this machine (K).
- What would change it: Tauri's Android side proving too thin, or its bridge not carrying the LAN's 250 KB/s of audio and spectrum (job 1 measures it): then our own two WebView shells around the same `web/`. The owner preferring no Rust: Kotlin with Compose Multiplatform. Qt only if Bluetooth classic proves the hard part. Wired Web Serial in Android Chrome leaves the choice as it is but shrinks the Android app to the network rows.

## 4. The first native release

Jobs in order, each small, medium or large, with what the radio's firmware or protocol must add.

1. **app-shell** (medium): a Tauri 2 app loading `web/` unchanged; a native transport in `web/link.js`; Rust serial on Linux and the LAN link; a Rust test on `firmware/oproto/vectors.json`; the bridge's throughput measured against 250 KB/s. Radio: nothing.
2. **android-links** (medium): Kotlin plugins for USB host serial and Bluetooth RFCOMM; the radio's accept prompt on each connect stays (link plan's code rule). Radio: nothing.
3. **background-link** (medium): the session's PING and the streams the app needs with the screen off move from page JS to Rust; an Android foreground service; a screen-off test on a phone. Radio: nothing.
4. **net-bridge** (small): fetch without CORS, telnet lines and UDP sends as one plain JS module in `web/`, native in the app and CORS-limited `fetch` in a browser. Closes the CORS fallback for rows 16, 41, 49, 52 and 54. Radio: nothing.
5. **cluster-rbn** (small on roadmap 86's spot list, medium without it): rows 45 and 46, PSK Reporter reports sent by the app. Radio: nothing.
6. **aprs-is** (small to medium): row 33's iGate. Radio: packet send over the link, if `PACKET` is receive-only today (check protocol §3).
7. **qsl** (medium; large with LoTW): row 44: QRZ, eQSL and Club Log uploads from the log read over the link (capability bit 7); LoTW signing (format to confirm); keys in Android's keystore and Linux's Secret Service. Radio: nothing.
8. **linked-repeaters** (large): row 74's reflector client (TCP and UDP, codec to confirm), audio by the USB sound card or the LAN audio (bit 8), keyed by the protocol's PTT under control and every protection of §6. Radio: a TX time limit for link-keyed TX if §6 lacks one (check).
9. **tunnel** (large): row 65: WireGuard in the app to the home end, Opus, pairing. Radio: the pairing token, certificate pin, paired list and revoke (protocol §2.4, roadmap 55), and the home end (the radio dialling out, or a Pi), which roadmap 55 still has open.

Jobs 1 to 7 make a first release that closes rows 33, 44, 45 and 46, with one firmware check (job 6); jobs 8 and 9 close rows 74 and 65 once roadmap 55's questions are answered.
