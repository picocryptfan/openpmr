# nativeapp-1 report

- Design: `docs/native-app.md` (commit 4bc2b224, 70 lines), branch `nativeapp`. No code, builds or installs.
- Recommendation: Tauri 2 as one shell on Linux, Windows and Android. WebKit opposes Web Serial (looked up), Android's WebView lacks it and WebView2's support is unconfirmed, so serial, Bluetooth and the radio's audio go native on all three behind a `NativeTransport` with `link.js`'s interface; about 98% of `web/` unchanged (guess) and it still runs in Chrome. Electron was the surest on the desktop but needs a second shell for Android and is 80-120 MB per download.
- Jobs: app-shell, app-files, app-windows, android-links, app-audio, app-update, then app design §4 jobs 3-9.
- Correction: rustup is installed but has no default toolchain, so `rustc` and `cargo` don't run (app design §3 says they're present). Out of date: `docs/app-design.md` §3 and §4 job 1, and `docs/tester-guide.md` once the app ships.
- For the owner: (1) a Rust toolchain and Tauri's Linux packages on this machine before job 1 (`rustup default stable`, then the WebKitGTK 4.1 packages with sudo); (2) Windows builds on GitHub Actions or a Windows PC; (3) Windows code signing for the public release, or unsigned with the SmartScreen warning; (4) an Android signing key the owner makes and keeps; (5) where app releases and update manifests live while the repositories are private.
- Next: the owner answers (1) and (2), then the coordinator writes the app-shell brief from `docs/native-app.md` §4 job 1.
