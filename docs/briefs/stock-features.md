# stock-features: what the stock PMR-171 firmware does, from its manual

Agent: pmr171-dev, Sonnet medium (GUIDE §2: docs). Call budget 40, hard: keep the last 8 for the checks and the report. Written 27 Nov 2026 18:33 UTC by the coordinator. Owner's decision: `CLAUDE.md`, What it's for: "we will emulate the functionality, and make heavy improvements" (27 Nov 2026).

## Why

Our firmware is to do everything the stock firmware does, then do it better, and nobody has written down what that is. This doc becomes the checklist for the UI, menu and feature jobs. Before: `docs/hardware-reference.md` (the hardware only).

## Read only

All local and proprietary: read them, never commit or quote them at length.

- `~/Work/pmr171-re/vendor/PMR171Manual2_1updated2026.pdf`: User Manual V2.1 (42 pages, Jan 2026), the newest manual. `pdftotext -layout`, a section at a time.
- `~/Work/pmr171-re/vendor/passion-radio-2026-11-27/PMR-171 Network Remote Control.pdf`: the network remote guide (9 pages) published with firmware V3.7.7 (July 2026). No manual for 3.7.7 itself turned up.
- `~/Work/pmr171-re/vendor/Firmware release history.docx`: change log, up to V3.4.0 (`unzip -p` its `word/document.xml`, strip tags).
- Strings, to catch what the manual leaves out (grep them, don't read whole): `~/Work/pmr171-re/vendor/PMR-171/FW-NEW.bin.strings.txt` (the V3.7.6 image), and `strings -n 4` of `FW-NEW.bin` from `passion-radio-2026-11-27/firmware-PMR171-V3.7.7.zip`, unzipped into a new folder under `/tmp`, never into a repository. Their diff shows what 3.7.7 added.
- UHSDR's menu: `~/Work/pmr171-open-source/uhsdr/mchf-eclipse/drivers/ui/menu/ui_menu_structure.c`, by grep.

## What to write

Branch `stock-features` in worktree `~/Work/pmr171-wt/stock-features`, made by the coordinator from `origin/master`.

1. `docs/stock-firmware.md`, at most 250 lines, in our own words, page refs as (p. N):
   - Controls and display: each key, knob and connector, short and long press.
   - Modes, bands and coverage, VFO and memories, scanning.
   - Every menu setting, as a table: menu path (with ›), what it does, options or range, default where the manual gives one, and "UHSDR": the matching UHSDR menu item, or none.
   - Interfaces: CAT, USB, Bluetooth, the network remote (3.7.7), GPS, DMR, whatever else the manual lists.
   - Firmware update and calibration: file names, the port, the steps, and anything hinting at how the bootloader checks an image (needed before our first boot).
   - Version history: one line per version, newest first, through V3.7.7.
   - Gaps: what the sources leave unclear, as questions.
2. `docs/reports/stock-features.md`, at most 30 lines: counts (settings found, with a UHSDR match, with none), the five biggest gaps between stock and UHSDR, what the strings show that the manual doesn't, the questions.

## Leave alone

Code, every other file, the radio. No web access needed.

## Checks

- `git diff --stat origin/master` lists only the two files.
- A short script finds no run of 12 or more words shared between the doc and the manual's `pdftotext` output.
- they/them for anyone whose pronouns aren't stated; Canadian spelling.
- Small commits, plain one-line messages, no trailers, as `trashphyer <trashphyer@pm.me>`; push each (`git push -u origin stock-features` the first time).

## Done when

Both files pushed on `stock-features`; final message at most 15 lines.

## After

The coordinator merges `stock-features` into `master`, then starts `bsp-flash`.
