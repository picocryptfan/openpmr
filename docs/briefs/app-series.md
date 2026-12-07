# The app series: the radio's own apps, one job at a time

Written 7 Dec 2026 15:38 UTC by the coordinator. The owner, 7 Dec 2026: "Can you have an one agent build and test one of the radios internal apps at a time?" One job runs at a time, each on the branch of the one before, so they stack without conflicts; the coordinator merges them in batches and flashes them for the owner's checks.

## The order (the Apps grid, `firmware/uiapps/uiapps.c`; the design, `docs/screen-plan.md` §8)

1. ABOUT: version, release name, build date, serial number, board found, the calibration's source, where the source code is (the GitHub address), the licence.
2. GPS (DIR in the stock): grid locator, position, speed, heading, height, a compass rose, sun times, fix and satellites, the time source.
3. FT8: the tile opens the FT8 screen that the mode already has.
4. TEXT: the CW, RTTY and PSK31 text screen.
5. A-CALL: the preset texts, sent from keys 1-4 (after `tx-enable` is merged: it sends through the TX request).
6. APRS: stations (call, distance, bearing, age), messages, beacon state.
7. HFSS: hop set, key id, sync state, time source.
8. MUSIC: files on a USB stick.
9. DMR: as the stock, behind the module check.
Built already, checked on the radio later: VSWR, Settings, LINKS, KEYS.

## Every app job

- The tile opens the app (a new `ua_kind` and its glue); MENU or a long press goes back; nothing of it draws once closed; it follows the mockup's common frame (rows 16-227 for the body, the status strip above).
- What the app needs that already exists (glue, decoders, GPS parsing) is reused, not rewritten; what's missing is built, with host tests.
- A panelsim scene per view with its box manifest, and `tools/panelsim/check.py` all scenes passing.
- `make -C firmware check test` in full (over 15 min: a timeout above that), `tools/build-uhsdr.sh firmware-pmr171` with no new warnings, flash guard and layout, bank 1 free said (and above its floor, `docs/working.md`). The ELF copied to `build/flash/app-<name>-<fork hash>.elf`, and checked to exist.
- No old UHSDR drawing, menu or layout code used (the owner wants it gone: `docs/legacy-purge-plan.md` when it lands).
- No `openocd`, no radio, no USB serial port: the coordinator flashes and reads. Not `STATUS.md`, `README.md`, `CHANGELOG.md`. Scratch under `$CLAUDE_JOB_DIR/tmp/app-<name>-*`. Commit and push after each step. Past about 150k tokens of context with work left: commit, push, write what's left at the end of the report and stop.
- Report `docs/reports/app-<name>.md`, at most 15 lines: what the app shows and does, what it reuses, the tests and checks with counts, bank 1, the ELF path, and a short list of what the owner should check on the radio. Hand back at most 3 lines.
