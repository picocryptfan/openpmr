# The app as its own program: Linux, Windows and Android, without Chrome

Written 5 Dec 2026 (nativeapp-1). The owner (5 Dec 2026) liked the app's own window, which stayed open when Chrome closed, and asked for it to "start without chrome on Linux and windows", "Make it seamless for the user. Always.", and "we default to the best method always". Builds on [app design](app-design.md) §3 and §4, which chose Tauri 2 for Linux and Android; this adds Windows, checks the web views' gaps and supersedes its job 1.

How sure: **K** looked up this session (the page is named in §5) or read in our code; **M** from memory as of mid-2026, confirm before building; **G** a guess.

## 1. What the app needs from its shell (from `web/` at c6e872f7)

- **USB serial.** `link.js` `SerialTransport`: `navigator.serial.requestPort`, `open` at 115200, `setSignals` with DTR on and RTS off at once (the RTS rule, [protocol](protocol.md) §6.5), a read loop that reports `lost` on unplug; `app.js:124` finds the last port again by its USB ids through `getPorts`. A transport is `open()`, `write(bytes)`, `close()`, calling `onData(bytes)` and `onClose(why)` (`link.js:1`), so a native one slots in beside it.
- **Bluetooth classic SPP.** The same transport today: Chrome shows SPP as a serial port on a laptop (117+, app design §1). Windows makes paired SPP devices COM ports (M); Linux needs `rfcomm bind` as root for a port, or an RFCOMM socket (M); Android has no port, only an RFCOMM socket (M).
- **WebUSB** for the DFU updater (`dfu-ui.js`, `dfu-flow.js`). It goes once the update moves onto the serial link ([serial update](serial-update.md) §5), so the shell doesn't carry it; until then DFU stays a browser route.
- **The radio's USB audio in and out.** Not in `web/` yet (no `getUserMedia` or `setSinkId`); needed for FreeDV RADE (coverage row 42: "audio by Web Audio over USB audio") and the phone's microphone for TX over the LAN. Web Audio playback is used now (CW trainer, `app.js:737`).
- **Files.** Seven modules save by a blob link with `download`, in eight places (the log twice, contest, SSTV, WEFAX, NBEMS, DFU backups, `app.js`); `fetch` in `sat-ui.js` (TLEs) and `dfu-ui.js`.
- **Storage that lasts.** `localStorage` in nine modules; IndexedDB in `log-ui.js`, `sstv-ui.js` and `dfu-ui.js`, which holds the firmware backups. Web storage belongs to an origin: if the app's origin changes, or the system clears app data, it is gone.
- **Location** (`sat-ui.js`, `navigator.geolocation`). **Notifications**: none yet; spot and message alerts will want them. **A worker from a blob URL** (`app.js:337`, the keep-alive ticks): the shell's content policy must allow it.
- **Start-up without a terminal**: today `python3 -m http.server` and a browser `--app` window (`tools/tester/start-*.sh|ps1`). **Updates of the app itself**: none today. **Sockets and HTTP without CORS** for app design §2's rows (33, 44, 45, 46, 65, 74).

## 2. The choices, scored

| need | Tauri 2, Linux (WebKitGTK) | Tauri 2, Windows (WebView2) | Tauri 2, Android (WebView) | Electron, Linux and Windows | Chromium app window, as now | Capacitor, Android |
|---|---|---|---|---|---|---|
| USB serial | no Web Serial: WebKit opposes it (K); serial plugin (K) | Web Serial unconfirmed (K: Microsoft's list neither lists nor excludes it); serial plugin (K) | no Web Serial (M); plugin's USB host drivers incl. CDC-ACM (K) | Web Serial, our code as is, port picked in `select-serial-port` (K) | Web Serial (K) | community plugins on usb-serial-for-android (K), quality unknown (G) |
| Bluetooth SPP | RFCOMM socket in Rust (M); the plugin has only BLE (K) | COM port, the serial path (M) | a Kotlin RFCOMM plugin (M) | Web Serial over SPP if Electron keeps Chrome's Bluetooth ports (G) | yes, 117+ (K) | `@e-is/capacitor-bluetooth-serial` 8.0.0 (K) |
| USB audio in and out | `getUserMedia` needs a WebKit setting and GStreamer (M); no `setSinkId` (G) | both (M) | `getUserMedia` by a permission hook, device choice ignored (G) | both (M) | both (M) | as Tauri Android |
| files | download handler in the shell (M) | Edge's downloads (M) | blob downloads ignored (M) | dialogs from Node (M) | yes (K) | native save |
| storage | origin `tauri://localhost` (M) | `https://tauri.localhost` with the https option (M) | same; cleared with app data (M) | custom protocol origin (M) | a profile folder the script makes (K) | yes |
| location | GeoClue (M) | Windows location (M) | permission hook or plugin (M) | Chromium's, provider unknown (G) | the browser's | plugin |
| sockets, HTTP without CORS | Rust (M) | Rust | Rust | Node (M) | none | plugins (M) |
| notifications | plugin (M) | plugin; push unavailable (K) | plugin (M) | yes (M) | yes (M) | plugin |
| start-up | menu entry from the package | Start menu | launcher | yes | python3 and a browser | launcher |
| self-update | updater, AppImage only (M) | updater (M) | none: new APK by download (M) | electron-updater (M) | none | none: as Tauri |
| download | .deb 4-8 MB, AppImage 70-100 MB (M) | 3-6 MB plus WebView2 if missing (M) | 15-30 MB (G) | 80-120 MB per system (M) | none, needs Chrome or Edge | 5-10 MB (G) |

- **Tauri 2.** One project for all three. No platform's web view gives it Web Serial for sure, so the serial link, Bluetooth and the radio's audio go through native code everywhere; the rest of `web/` uses only DOM, canvas, Web Audio, storage and workers, which all three have (M). WebView2 updates itself and comes with Windows 11, and Tauri's installer adds it on older Windows (K). Risks: WebKitGTK's canvas speed for the waterfall and blank windows on some GPUs (M, a known setting the app can set itself); Tauri 2 needs `webkit2gtk-4.1` (Ubuntu 22.04, Debian 12 and later, M).
- **Electron.** The surest on the desktop: Chromium's Web Serial (with `serial-port-added` and `-removed` and a device permission handler, K), audio and files as in Chrome, `web/` unchanged. Against it: no Android, so a second shell and a second native layer (Node beside Rust or Kotlin) for every socket feature; 80-120 MB per download; and its Chromium's security fixes ship only when we ship.
- **A Chromium app window.** What testers have now. A bundled Chromium is Electron without its API; the system's needs Chrome on Linux (what the owner asked to drop) and gives no sockets. It stays as the browser route.
- **Capacitor.** Android only (M), plugins for USB and Bluetooth serial exist (K) but a desktop shell would still be needed. **Others**: Wails and Neutralinojs share Tauri's web views without Android (M); Kotlin, Qt and Flutter rewrite the page (app design §3).

## 3. The recommendation: Tauri 2 on Linux, Windows and Android

- **One shell.** The native serial and audio bridge is needed on Android and Linux whatever we choose, so Windows gets it for free and doesn't depend on WebView2's Web Serial. Its Rust core is the one app design §2 needs for sockets, signing and the tunnel. Electron would mean a second shell for Android and two native layers, at 15 to 30 times the download.
- **How much of `web/` stays.** All modules except: `link.js` gains `NativeTransport` (about 80 lines), chosen when the app's bridge is present; `app.js`'s connect picks it and labels the session "app" instead of a browser name; the eight save sites call one `saveFile`. A new `web/native.js` holds `saveFile`, `openFile`, `notify`, `fetchAny` and the audio devices, each with a browser fallback, so the page still runs in Chrome. About 98% of the lines unchanged (G); `node --test web/test/` runs as now.
- **The best method by default, seamless.** In the app the link is native: it finds the radio's port by USB ids (as `lastPort` does now) and the radio's sound card by name, with no chooser unless there are two. In a browser it stays Web Serial.
- **The bridge.** `NativeTransport` keeps `link.js`'s interface. Behind it, `tauri-plugin-serialplugin` (4.2.6, 24 Nov 2026: desktop ports, Android USB host with Rust drivers incl. CDC-ACM, DTR and RTS control, BLE, K) once its licence and its handling of RTS at open are checked; otherwise our own commands on the `serialport` crate (MPL-2.0, M). Bytes to the page on a Tauri channel (M). Bluetooth: COM ports on Windows, an RFCOMM socket in Rust on Linux, a small Kotlin plugin on Android. Audio: capture and playback in Rust by device name (`cpal`: ALSA, WASAPI, AAudio, M), 20 ms PCM frames to the page, so RADE's WebAssembly decoder stays in `web/`. The RTS rule holds: open with DTR on and RTS off before the first byte.
- **Origin and data.** The https scheme option from the first build, never changed after (changing it loses the data, M); `window.isSecureContext` checked on each system. Firmware backups also go to files in the app's data folder (`~/.local/share/OpenPMR`, `%APPDATA%\OpenPMR`, the app's files on Android), out of reach of a cleared web cache. A first-run offer to bring settings and the log from the browser by the settings export.
- **Packaging for testers.** Linux: a .deb (4-8 MB, M) with a menu entry, and an AppImage (70-100 MB, it carries WebKitGTK, M) for other systems, the owner's Arch included. Windows: a per-user NSIS .exe (no admin, 3-6 MB, M); an .msi only if someone asks. Android: an arm64 APK (15-30 MB, G). One window, its own taskbar icon, a single instance so two windows never fight over the port. The tester start scripts open the app when it is installed, else the browser route.
- **Signing.** Windows: unsigned for testers means a SmartScreen warning to click past once; a certificate before the public release is the owner's call. Android: every APK must be signed, and updates need the same key: the owner makes and keeps it (agents never touch keys). Linux: nothing. The updater's own key signs each update (M).
- **Updates.** Tauri's updater for Windows and the AppImage, from a signed manifest (M). The .deb and the APK get a notice in the app with the download, which the system installs. Where releases live while the repositories are private is the owner's question (as in serial update §5).

## 4. Jobs, in order

1. **app-shell** (medium): a Tauri 2 app in `app/` around `web/` as built-in files; https origin; content policy allowing blob workers; single instance; `NativeTransport` on the serial plugin or our own Rust; the radio found by USB ids; serial and a 250 KB/s stream measured over a channel; a Linux .deb and AppImage. Tests: the node suite unchanged, plus `NativeTransport` against a fake bridge (DTR on and RTS off before the first write, `lost` on unplug); cargo tests on a pty pair. Owner: install, start from the menu with no terminal and no Chrome, connect by USB with TX lock on, check the radio stays on receive, unplug and replug, close and reopen.
2. **app-files** (small): `web/native.js` with its browser fallbacks; the eight save sites moved to `saveFile`; backups also written as files. Tests: node tests on both paths. Owner: export the log as ADIF and make a backup in the app, then find both files.
3. **app-windows** (small): the NSIS .exe, the WebView2 check, COM ports including paired Bluetooth SPP; built where the owner says. Owner: install on Windows past SmartScreen, connect by USB and by Bluetooth.
4. **android-links** (medium, app design job 2): the APK; USB host serial by the plugin; the Kotlin RFCOMM plugin; the Rust RFCOMM socket on Linux; the radio's accept prompt on each connect stays. Owner: a phone by OTG cable, then by Bluetooth, and a Linux laptop by Bluetooth.
5. **app-audio** (medium): native audio both ways by device name, the radio's sound card picked by itself, a Web Audio fallback in a browser; ahead of row 42. Tests: cargo tests on a null device and frame timing; node tests of the page side. Owner: receive audio through the app on each system, no TX.
6. **app-update** (small): the updater for Windows and the AppImage, the notice for the .deb and APK, once releases have a home. Owner: update one tester build to the next on each system.

Then app design §4 jobs 3 to 9 (background link, net bridge, cluster, APRS-IS, QSL, linked repeaters, tunnel) on this shell. What would change the plan: WebKitGTK failing job 1's waterfall or window checks moves Linux alone to Electron with the browser's Web Serial path; the serial plugin failing its checks means our own Rust, about a medium job more.

Before job 1 the machine needs a Rust toolchain (rustup is here but has no default, so `rustc` and `cargo` don't run, K: this session, which corrects app design §3) and Tauri's Linux packages; the Android NDK is unchecked.

## 5. What was looked up, 5 Dec 2026

- WebKit's standards positions (`github.com/WebKit/standards-positions`, `summary.json`): Web Serial, WebUSB and Web Bluetooth "oppose"; `AudioContext.setSinkId()` no position.
- `learn.microsoft.com/en-us/microsoft-edge/webview2/concepts/browser-features`: its unavailable list names push notifications and the Web Payment API; no word on Web Serial.
- `electronjs.org/docs/latest/tutorial/devices`: Web Serial through `select-serial-port`, `serial-port-added` and `-removed`, `setDevicePermissionHandler`, `setPermissionCheckHandler`.
- `v2.tauri.app/reference/webview-versions`: WebView2 updates itself, comes with Windows 11, and Tauri's installer makes sure of it on older Windows.
- crates.io and the README of `tauri-plugin-serialplugin` 4.2.6: the platforms in §3; needs Rust 1.90 or later. npm: Capacitor CLI 9.1.0, `@leeskies/capacitor-usb-serial` 0.2.0 (on usb-serial-for-android), `@e-is/capacitor-bluetooth-serial` 8.0.0.
- This machine: node 26.12.0, npm 11.20.0; rustup without a default toolchain.
