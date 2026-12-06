# appshell-1: OpenPMR as its own program on Linux, no browser

Agent: pmr171-dev, Opus high (the app that will control and update the radio). Call budget 50, hard: 8 for reading, 28 for the app and its bridge, 10 for the checks, 4 for the report. A first `cargo build` of Tauri can take 10-20 min: run it detached and wait in calls of at most 280 s. Written 5 Dec 2026 19:55 UTC by the coordinator. Past about 150k tokens of context with work left: commit, push, write what's left at the end of the report and stop.

The owner (5 Dec 2026): the app "start without chrome on Linux and windows", "Make it seamless for the user. Always.", and "Install whatever you need". The design is `docs/native-app.md` (read §1, §3 and §4 job 1 in full; this is job 1). Rust 1.100.1 and cargo are installed (`rustup default stable`); WebKitGTK 4.1, GTK 3, librsvg, OpenSSL and base-devel are on the machine; libappindicator is not.

## Start

Worktree `/home/user/Work/pmr171-wt/appshell`, branch `appshell` (main 0ce85018). Read by grepping and reading ranges only: `docs/native-app.md`, `web/link.js` (the transport interface `NativeTransport` must match), `web/app.js`'s connect, `tools/tester/start-linux.sh`, `tools/tester-zip.sh`.

## What to do

1. **A Tauri 2 app in `app/`** around `web/` as built-in files, as §3 and §4 job 1 say: the https origin option from the start, a content policy that lets the page's workers run, one instance only, one window with its own icon and name "OpenPMR".
2. **`NativeTransport`** behind `link.js`'s interface, on the serial plugin or our own Rust on the `serialport` crate (check the plugin's licence and its RTS at open first; say which you chose and why). It finds the radio by its USB ids with no chooser unless there are two; DTR on and RTS off before the first write; `lost` when the port goes. In a browser the page keeps Web Serial.
3. **A Linux build**: a .deb and an AppImage from `cargo tauri build` (install the Tauri CLI with `cargo install tauri-cli --locked` into your home if it isn't there; crates and npm packages from their registries are fine, nothing system-wide). Their sizes in the report.
4. **Tests**: `node --test web/test/` unchanged and passing; `NativeTransport` against a fake bridge in `web/test/`; a Rust unit test of the port finder against a list of fake ports; the app starts headless enough to print its version (`--version` or a smoke flag) without a display if that is possible, else say so.

## Leave alone

Firmware, `uhsdr/`, `web/dfu*.js` and the update flows (only the transport choice in `app.js` changes), `tools/swd/`, `STATUS.md`, `docs/status-archive.md`, `docs/tester-guide.md`. No device, no USB serial port, no `openocd`, no key-up. No `sudo`, no package manager. Nothing under `app/target/` or any build output committed: add the ignores first. Every test runs through `tools/capped.sh`; a build may run through it with a memory cap of 8G if 4G is too small (say so). Stop every run you start, and check by working folder that nothing of yours is left. Scratch goes under `$CLAUDE_JOB_DIR/tmp/as-*`, never `/tmp`.

## Checks

- `node --test web/test/` through `tools/capped.sh`: rc 0, with the count;
- `cargo test` in the app's Rust folder: the counts;
- `cargo tauri build` (or the bundler's own command): the .deb and AppImage paths and sizes.

Commit and push after each step.

## Report

`docs/reports/appshell.md`, at most 20 lines: the app's layout, the transport choice, how the radio is found, the build outputs and sizes, the tests with counts, what the owner should try (install the .deb, open it, connect by USB-C), Next. Commit it alone. Push the branch. Hand back at most 4 lines.
