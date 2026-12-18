# windows-app: can the desktop app be built for Windows (16 Dec 2026, read only, nothing installed or built)

## What is set today
- `app/tauri.conf.json:28` `bundle.targets` is `["deb","appimage"]`, category Utility, license GPL-3.0-or-later, icons `icons/32x32.png`, `128x128.png`, `128x128@2x.png`, `icon.png` (`ls app/icons`: no `icon.ico`). Windows bundles need `"nsis"` (and `"msi"` on Windows only) added to targets, or `--bundles nsis` on the command line, and an `icons/icon.ico` (`cargo tauri icon icons/icon.png` makes it; the Tauri doc's icon step is not read here, so that command is from tauri-cli's own feature, not checked). No `bundle.windows` section yet: NSIS/WebView2 install mode is not set (default not known; `docs/native-app.md:34` says Tauri's installer adds WebView2 on older Windows).
- `app/src/main.rs:3` already has `windows_subsystem = "windows"` for release builds. `app/Cargo.toml`: tauri 2, single-instance plugin, serialport 4 (Cargo.lock 4.10.1), no cfg-gated targets.
- No build script in `tools/` builds the app. Only `tools/publish-firmware.sh:4,52` attaches `app/*.deb` and `app/*.AppImage` to a release: a Windows installer (`*-setup.exe`) needs its glob added there. No `.github/workflows` directory exists.

## This machine (Linux-to-Windows)
- rustup targets installed: `x86_64-unknown-linux-gnu` only (needs `x86_64-pc-windows-msvc`). rustc 1.100.1; `cargo tauri` 2.13.0: present.
- `cargo xwin`: missing. `makensis`: missing. `wine`/`wine64`: missing (not needed for NSIS build per the Tauri guide; only for running the .exe here).
- `clang` 23.1.3, `ld.lld` 23.1.3, `lld`: present. `llvm-rc`: present (it ran and asked for an input file; version not printed).

## Tauri's guide, "Build Windows apps on Linux and macOS" (fetched 16 Dec 2026)
- Only NSIS (`-setup.exe`) can be cross-built; MSI needs Windows (WiX runs only there). Cross-building is "possible with caveats", "not tested as much", "a last resort if local VMs or CI like GitHub Actions don't work".
- Needs: NSIS (`apt install nsis`; on other distros the stubs and plugins may be missing, so build it or copy them), LLVM with lld and `llvm-rc`, clang only if a dependency compiles C (not for a default app), the Rust target `x86_64-pc-windows-msvc`, and `cargo-xwin` as the runner (it downloads the Windows SDK; `XWIN_CACHE_DIR` sets where). Command: `cargo tauri build --runner cargo-xwin --target x86_64-pc-windows-msvc`; output `target/x86_64-pc-windows-msvc/release/bundle/nsis/`.
- Signing a cross-built installer needs an external tool (nothing signed here; no signing keys touched).
- Not known: whether serialport 4's Windows build compiles under cargo-xwin without more (it has no C build step as far as Cargo.toml shows, but only a build settles it).

## Install commands for the cross-build (all need the owner's yes; nothing run)
1. `rustup target add x86_64-pc-windows-msvc`
2. `cargo install --locked cargo-xwin` (a compile of a few minutes; downloads the Windows SDK on first build, from Microsoft, licence terms to accept)
3. NSIS: this machine is Arch-style (omarchy): `sudo pacman -S nsis` (package name not checked with `pacman -Si`; the guide gives only Ubuntu and Fedora forms). If the package lacks stubs, the guide's `nsis-3.zip` copy applies.
4. Then add `"nsis"` to targets and an `icon.ico`, and build with the command above.

## GitHub Actions instead (issue #9, "CI", low priority; its text lists Linux jobs only, no Windows app job)
- `runs-on: windows-latest` (Rust, MSVC and WebView2 are on the image; not checked here), checkout, `dtolnay/rust-toolchain` stable, Rust cache, then `cargo tauri build --bundles nsis` (also `msi` is possible there) in `app/` with tauri-cli installed by `cargo install tauri-cli --locked` (or `tauri-apps/tauri-action`). No Node needed: `build.frontendDist` is `../web` and there is no beforeBuildCommand.
- Upload `app/target/release/bundle/nsis/*-setup.exe` (and msi) as an artifact; release attaching stays with `tools/publish-firmware.sh` and the owner's release OK. Test step: `cargo test` in `app/` (the pty test is `#[cfg(unix)]`, so it is skipped on Windows, `serial.rs:252`).
- Pin the action versions, per the project's pinned-toolchain habit (`tools/toolchain.txt`). The Windows runner's own binaries are not reproducible like the Arch pin; whether that matters for a GPL release is the owner's call.

## Windows readiness of the code
- `app/src/serial.rs`: no unix-only code outside the test at `:252-255` (`serialport::TTYPort::pair`, gated `#[cfg(unix)]`). Port names come from `serialport::available_ports()` (`:53`) and are passed through as opaque strings to `serialport::new(&path, baud)` (`:118`), so COM names should work; the `/dev/tty*` strings at `:184-205` are test data only. Whether serialport 4.10.1 handles COM10 and above is not known (not checked).
- `app/src/main.rs`: no cfg(target_os), no udev or file paths. Cargo.lock has `libudev` (`Cargo.lock:1951`): serialport's Linux-only dependency, not built on Windows.
- Radio matching is by USB vid/pid (`serial.rs:34`), not by path, so the Windows driver matters: the radio is a CDC-ACM device; whether Windows 10/11 binds its in-box usbser driver to vid 0x5680 pid 0x5740 without an .inf is not known (needs a Windows machine, such as Aram's).
- `web/`: no Linux paths outside tests (`web/test/*.js` use `/dev/ttyACM*` as made-up data). `web/link.js:321,328` use `port.path` as an opaque string. The app's transport replaces Web Serial in the webview (`web/link.js:301`), so WebView2 needs no Web Serial. `tauri.conf.json:12` sets `useHttpsScheme: true` and the CSP `connect-src` already has `http://ipc.localhost` (Windows IPC origin), so no config change for the webview. Not known: WebView2 behaviour of the waterfall canvas and Web Audio (needs a run on Windows).
- Aram has a Windows machine (`docs/maintainers/aramder.md`: agents reach the radio from Windows through WSL), so the first installer test can go to him.

## Recommendation
Cross-build is possible but the guide itself calls it a last resort; MSI is not possible from Linux. The CI job on `windows-latest` is the cleaner route and also gives MSI, and would run off this machine. Either route needs `icon.ico` and the targets edit first.
