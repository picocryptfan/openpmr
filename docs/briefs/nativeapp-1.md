# nativeapp-1: the design for the app as its own program on Linux, Windows and Android, without Chrome

Agent: pmr171-dev, Opus xhigh (design and the choice of platform). Call budget 30, hard: 12 for reading and looking up, 14 for the design, 4 for the report. No builds and no installs. Written 5 Dec 2026 06:20 UTC by the coordinator. Past about 150k tokens of context with work left: commit, push, write what's left at the end of the report and stop.

The owner (5 Dec 2026): "the way you opened the app in the beginning opened chrome but also opened a seperate window for the PMR app. I was able close chrome and it stayed open. I liked that if we can gain all the functionality we need for the app and if we can have it start without chrome on Linux and windows", "Make it seamless for the user. Always.", "But we default to the best method always". The project's aim (`CLAUDE.md`): "completely control the radio and settings 100% from either a phone or laptop's extension application", and "all the ham radio protocols, features, and needs are fulfilled by this radio and a phone or laptop, without the need of any other software" (`docs/coverage.md`). Today the app is a web page (`web/`) served by the tester start scripts and opened in Chrome or Edge as an app window.

## Start

Worktree `/home/user/Work/pmr171-wt/nativeapp`, branch `nativeapp` (main c6e872f7). Read by grepping and reading ranges only: `docs/app-design.md`, `docs/coverage.md` (what the app must do), `web/` (what browser features it uses: Web Serial, WebUSB, Web Audio, IndexedDB, file downloads, notifications; grep for `navigator.`), `tools/tester/start-linux.sh` and `start-windows.ps1`, `docs/serial-update.md` §5 (the update moves onto the serial link, so WebUSB may go). What is installed on this machine: `rustc`, `cargo`, `node`, `npm` versions only.

## What to do

Write `docs/native-app.md`, at most 120 lines:
1. **What the app needs from its shell**, from the code: serial over USB and over Bluetooth (classic SPP shows as a serial port on a laptop; on Android it doesn't), the radio's USB audio in and out (digital modes), files, storage that lasts, notifications, start-up without a terminal, updates of the app itself.
2. **The choices**, each scored against that list on Linux, Windows and Android: Tauri 2 (WebKitGTK on Linux and WebView2 on Windows, and which web APIs each lacks; its serial and audio plugins), Electron (Chromium with Web Serial and its permission hooks; size), a Chromium app window as now with a bundled or system browser, Capacitor for Android (USB serial and Bluetooth SPP plugins), and any other worth a line. Say what was looked up (with the page) and what is a guess; mark facts about web view API support with where they came from.
3. **The recommendation**: one shell (or one per platform if that is clearly better), how much of `web/` it keeps unchanged, the bridge it needs (a serial plugin behind the same `link.js` interface), the packaging for testers (AppImage or .deb, an .msi or .exe, an APK) and the size, signing, and how the app updates itself.
4. **Jobs**: the code jobs in order, each with its tests and what the owner must try.

## Leave alone

All code: this job writes the design only. No installs (no `cargo install`, `npm install` or package manager). `STATUS.md`, `docs/status-archive.md`, `docs/tester-guide.md`. No device, no USB serial port. Scratch goes under `$CLAUDE_JOB_DIR/tmp/na-*`, never `/tmp`.

## Report

`docs/reports/nativeapp.md`, at most 12 lines: the design's place, the recommendation, the open questions for the owner, Next. Commit the design and the report separately. Push the branch. Hand back at most 4 lines.
