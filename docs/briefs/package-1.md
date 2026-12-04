# package-1: the tester zip, OpenPMR 1.0-beta1-test.1

Agent: pmr171-dev, Sonnet (scripted runs and docs). Call budget 40, hard: 4 for reading, 10 for the image and archives, 12 for the start scripts and the zip script, 8 for the guide, 6 for checks and the report. Each build takes 2-6 min (it queues on a lock): run it detached and wait in calls of at most 280 s; the waits count in the budget. Written 4 Dec 2026 04:16 UTC by the coordinator. Past about 150k tokens of context with work left: commit, push, write what's left at the end of the report and stop.

## Start

Worktree `/home/user/Work/pmr171-wt/package`, branch `package` in both repositories, on master 8b38ae58 and pmr171 b7e1a214 (merge check 37 passed on them; the release name 1.0-beta1-test.1 and TX Lock on by default are in). Read `docs/release-checklist.md` sections 3 and 5 (grep the headings, read those two), `docs/install.md`, and the "Update firmware" part of `web/dfu-ui.js` (grep its button labels). Read `~/claude-guides/claude-style-guide/STYLE.md` whole before writing the guide. The owner's words for the package: "All in a package I can ship out to testers"; "I do not want to have to host the app on a server. I want it to run locally."

## What to do

1. **The image and archives,** with `R=~/Work/rc/1.0-beta1-test.1` (outside every repository): checklist 3.1 to 3.7 (two builds, the same SHA-256 or stop and hand back; the size), then 5.1 and 5.2 with the two commit hashes in place of tags (if `tools/source-archive.sh` takes only tags, stop and hand back: tags need the owner's word), then `tools/release-files.sh $R`.
2. **The app's start scripts,** kept in `tools/tester/`: `start-linux.sh` serves the app folder on `127.0.0.1` only (Python's `http.server`, a free port) and opens it in an app window of Chromium, Chrome or Edge, whichever is there, else prints the address; `start-windows.bat` runs `start-windows.ps1` (PowerShell's `HttpListener` on `localhost`, the right MIME types for `.html .js .css .json .png .svg .wasm`, opens Edge with `--app=`). Test the Linux one through `tools/capped.sh`: it serves `index.html` and a `.js` with the right types (curl), and stops cleanly. The Windows one can't be tested here: say so in the guide and the report.
3. **`tools/tester-zip.sh R`** makes `$R/OpenPMR-1.0-beta1-test.1.zip`, folder `OpenPMR-1.0-beta1-test.1/`: `README.md` (the guide), `firmware/FW-NEW.bin` and `firmware/SHA256SUMS` (from `$R/out`), `app/` (a copy of `web/` without `web/test/` and anything not the app) with the two start scripts, `source/` (the two archives and their `SHA256SUMS`). Never the stock firmware, nothing under `vendor/` or `swd/`, no dump, key or file with this unit's calibration. List the zip (`unzip -l | tail`) and check it holds exactly those.
4. **`docs/tester-guide.md`** (the zip's README), at most 120 lines, for a ham who has never flashed this radio: what this build is (a test build, not a release; built on UHSDR, GPLv3, source in `source/`); install by USB stick (from `docs/install.md`); install by cable from the app (its buttons by their labels; it backs up first); back to the stock firmware by stick (the stock `FW-NEW.bin` comes from Guohetec or the dealer; this build was tried against V3.7.6) and back to the last working OpenPMR by stick or cable; TX Lock is on, where to turn it off, and that TX is untried on a radio so far (the coordinator updates this line after the owner's test); the app: start script per system, Chrome, Chromium or Edge (tested in Chromium), Firefox 151+ untested, Safari and phones not yet; it goes online only for the spot lists and satellite data you open (POTA, WWFF, Celestrak); known issues: the line over the Apps grid (GPS and HFSS tiles), the cut-off help line under it, the S-meter reading high (S9+40 on an empty band). Plain words, Canadian spelling, no hype.

## Leave alone

Firmware code, `web/` code, `STATUS.md`, `docs/status-archive.md`. No device, no `openocd`, no USB serial port, no key-up, no tag, no release, nothing public. Scratch under `$CLAUDE_JOB_DIR/tmp/p1-*`, never `/tmp`. Every test and runner through `tools/capped.sh`; stop every server you start.

## Checks

The two builds' SHA-256 equal; size under 1,179,648; `sha256sum -c` in `$R/out` and in the zip's `firmware/` and `source/`; the Linux start script's curl test; `bash -n` on the shell scripts; the zip's listing.

Commit and push the scripts and the guide (the guide in a commit of its own). Never commit anything from `$R`.

## Report

`docs/reports/package.md`, section "package-1", at most 12 lines: the SHA-256 and size of `FW-NEW.bin`, the two commits, the zip's path and size, each check's result, what's untested, Next. Commit it alone, push the branch in both repositories, hand back at most 4 lines.
