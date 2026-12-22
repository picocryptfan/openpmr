# windows-ci: the Windows desktop build in GitHub Actions (16 Dec 2026, issue #9 part, PR #82)

## What it does
`.github/workflows/windows-app.yml` runs on `workflow_dispatch` and on `pull_request` touching `app/**` or `web/**`. Never on push, no secrets, `permissions: contents: read`, `persist-credentials: false`. One job on `windows-latest` (60 minute cap):
1. Checkout, then Rust 1.100.1 through `dtolnay/rust-toolchain`. The repository has no `rust-toolchain` file; 1.100.1 is `rustc --version` on the maintainer's machine (16 Dec 2026). `app/Cargo.toml`'s `rust-version = "1.77"` is only the minimum.
2. `Swatinem/rust-cache` for `app/`, then `cargo install tauri-cli --version 2.13.0 --locked` (2.13.0 is the version on the maintainer's machine).
3. `cargo tauri build --bundles nsis,msi` in `app/`, then two artifacts: `openpmr-windows-nsis` (`*-setup.exe`) and `openpmr-windows-msi` (`*.msi`). No release, no tag, nothing signed.
Every action is pinned by commit SHA with its tag in a comment: checkout v7.0.1, upload-artifact v7.0.2, rust-cache v2.9.3. `dtolnay/rust-toolchain` has no release tags to pin by (its pin is the head of `master`, 2026-12-10).

## Other changes
- `app/icons/icon.ico` (16 to 256 px) made with ImageMagick from `app/icons/icon.png`; `git log` shows the PNG came in with our own app commit (f50cdb8e, by trashphyer). Added to the icon list in `app/tauri.conf.json`.
- Targets: `app/tauri.conf.json` keeps `["deb","appimage"]`, so Linux builds are unchanged. `app/tauri.windows.conf.json` (Tauri's platform-specific config file, merged over the main one on Windows) sets `["nsis","msi"]`. The workflow also passes `--bundles nsis,msi`, so the CI build does not depend on that merge. Not checked: that a local Windows build without the flag picks the merged targets; no Linux build was run here (no Rust or Rust-config change, only the icon list gained a file, so `cargo check` was not run).
- `.github/CODEOWNERS`: `/.github/workflows/` for both maintainers (issue #9, item 3).
- `tools/publish-firmware.sh`: `app/*-setup.exe` and `app/*.msi` join the globs, attached only when the file is there (the loop tests `-f`). `bash -n` passes; the dry run was not run (it needs a release folder); the tests for it, if any, were not looked for beyond `ls tools | grep publish`.
- `docs/reports/windows-app.md`: the study, copied as it was.

## The run
The `pull_request` run started on its own when PR #82 opened: run 49832234330, branch `windows-ci`, 15:24:37 to 15:36:17 UTC, result success. Both artifacts were made: NSIS `OpenPMR_0.1.0_x64-setup.exe` (2.36 MB), MSI `OpenPMR_0.1.0_x64_en-US.msi` (3.20 MB), from `gh api .../artifacts`. The Rust cache was empty on this first run: later runs should be faster (how much is not known).

## Untested
- Neither installer was installed or run on Windows. Whether the app starts, finds the radio's COM port, and has a working WebView2 waterfall and audio: not known (needs a Windows machine; Aram has one).
- Whether Windows binds its own driver to the radio's USB id: not known (see `windows-app.md`).
- `cargo test` is not in this job; the app's tests were not run on Windows.
- The build downloads NSIS 3.13, `nsis_tauri_utils` 0.6.1 and (for the MSI) WiX at build time through tauri-cli, from `tauri-apps` GitHub releases; our workflow does not pin or hash-check them. `windows-latest` is not a pinned image. Whether that matters for a GPL release is the owner's call.
- The installers are unsigned; Windows will likely warn on install (not tested).

## What the owner must do
Nothing for the workflow to work: review and approve PR #82 (it touches CODEOWNERS, so another maintainer must approve). To get an installer: Actions, windows-app, the run's artifacts, or "Run workflow" on a branch. Attaching installers to a release stays a separate step with the owner's word.
