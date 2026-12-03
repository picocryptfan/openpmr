# Report: app-design

Branch `app-design` from master 14282ed. Design: `docs/app-design.md` (85 lines), commit 5d93c3f; roadmap 52 gains one sentence pointing to it, appended to the item's own line (same commit).
- Recommendation: Tauri 2, one app for Linux and Android around `web/` unchanged, Rust for sockets, the tunnel, HTTP without CORS and signing, Kotlin plugins for Android's USB serial, Bluetooth RFCOMM, foreground service and USB audio.
  It changes if Tauri's Android side or its bridge (250 KB/s) falls short (our own WebView shells, same `web/`), or the owner wants no Rust (Kotlin, Compose Multiplatform).
- Rows only a native app closes (coverage rows by table position at 14282ed): 33 APRS-IS, 44 QSL (LoTW signing), 45 DX cluster, 46 RBN and PSK Reporter's UDP, 65 internet remote, 74 linked repeaters, 64 TCI (compatibility); also the phone's microphone and GPS over the LAN, and the CORS fallback for rows 16, 41, 49, 52, 54.
- First release: app-shell (medium), android-links (medium), background-link (medium), net-bridge (small), cluster-rbn (small to medium), aprs-is (small to medium), qsl (medium, large with LoTW); then linked-repeaters and tunnel (large each, after roadmap 55's open questions).
  Firmware: a check that PACKET can send (aprs-is), a TX time limit for link-keyed TX if protocol §6 lacks one (linked-repeaters), pairing (tunnel); nothing for the rest.
- Facts to confirm: 111 marked from memory or guess, 9 more marked to check. The three that matter most: (1) the `http://` LAN page is no secure context, so no microphone, location, Wake Lock or AudioWorklet there (decides LAN voice and iOS);
  (2) Android's WebView has no Web Serial or WebUSB, and whether its getUserMedia can pick the USB sound card; (3) Tauri 2 on Android: a secure-context origin, plugin depth and bridge throughput.
- Choices: coverage rows numbered by place in the table (it has no number column). No builds, device, installs or fetches; toolchains checked with `command -v` only (cargo, rustc, java, adb, qmake6, node present; gradle, flutter absent; NDK unchecked).
- Docs made out of date: `docs/link-plan.md` says the LAN page works in every browser without naming the secure-context limits (design §1).
- Next: the owner's word on the toolkit (Tauri 2 recommended); then job 1, app-shell.
