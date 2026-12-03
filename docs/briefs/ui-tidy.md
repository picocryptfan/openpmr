# ui-tidy: the key line's arrows, mode-menu's leftovers, and the picture checks owed

Agent: pmr171-dev, Opus high (fork screens and fonts). Call budget 36, hard: about 6 for reading, 18 for the code and docs, 6 for the checks, the last 6 for the report. Items in priority order; stop an item that grows past 10 calls and put it in Next. Written 3 Dec 2026 00:07 UTC by the coordinator. Past about 150k tokens of context with work left: commit, push, write what's left at the end of the report and stop.

## Start

Worktree `/home/user/Work/pmr171-wt/ui-tidy`, branch `ui-tidy` in main and in the fork (`uhsdr/`), from master 57fa100 (local commits not yet on origin's master; your branch push carries them) and fork 96ead058. Read the `## mode-menu-4` section of `docs/reports/mode-menu.md` (its last bullet) and line 36 (the picture check). Search, don't read whole files: the fork's fonts (which font the key line and the Modes list's ▶ use, how a glyph is added: search `drivers/pmr171/` and the font tables for `F10`, `F11` and a glyph range), `uk_mode_preset`, `uk_mode_preset_of`, `Pmr171UiKeys_OpenModes`, UHSDR's "MODE Key List" menu row (id 553, `EEPROM_PMR171_MODE_KEYS`), and in `docs/` the words "double" and "sideband" near MODE.

## What to do

1. **Arrows.** On the radio the key line's ▶ and ▲▼ draw as > and ^v: the font has no such glyphs. Add ▶ ◀ ▲ ▼ to the font or fonts the screens use for them, drawn to match the mockup's at that size, and use them wherever the mockup shows them. Say the flash bytes they cost.
2. **Leftovers from mode-menu-4:** remove `uk_mode_preset`, `uk_mode_preset_of` and `Pmr171UiKeys_OpenModes` (no callers now) with their tests; take the "MODE Key List" row out of UHSDR's menu with its help, keeping id 553 reserved in the store and never reused (no format change; say so in a comment where the id is defined). Fix the docs that still name MODE's double press or sideband hold: `docs/keys-plan.md`, `docs/screen-plan.md`, `docs/protocol.md` (never `docs/status-archive.md`: it's history).
3. **Picture checks owed:** panelsim's `modes`, `modesdigi`, `digipage` and `digimain`, then `main`, `linked`, `ft8` and `wspr`, each against the mockup's same view (`node tools/mockup-shot.js`), by eye (Read the PNGs). One line per difference; fix only text position or wording, list the rest.

## Leave alone

The TX path and PTT, the store's format, sectors 0, 14, 15, the serial EEPROM, `tools/swd/`, `firmware/wspr/`. No device, no USB serial port. Another job, swr-sweep, works at the same time on the SWR app (`pmr171_uiapps_glue.c`'s VSWR part, `firmware/swrsweep/`, the txprotect glue) and adds panelsim scenes: leave those, and add yours to `check.py` so a merge keeps both. Don't touch `STATUS.md` or `docs/status-archive.md`. Scratch files under `$CLAUDE_JOB_DIR/tmp/ut-*`. PNGs are never committed.

## Checks

By-name host tests any time (`test_uikeys`, `test_uiapps`, `test_uimodes`, `test_menuwalk` and anything you touch). Panelsim, the mockup render, the ARM build and `make check test` each wait for the build lock in the same command: `flock -w 590 ~/Work/pmr171-open-source/build/merge-check.lock true`, once; if it times out, don't wait again: commit, push, hand back with those listed as not run. Panelsim `check.py` takes over 280 s: give its call a `timeout` of 590 s. Then `check.py` all scenes pass with no covers and no new fork warning; `node tools/mockup-shot.js` draws every scene with no script error; one ARM build at the end, `tools/build-uhsdr.sh firmware-pmr171-rx`, then `tools/check-pmr171-layout.sh build/uhsdr/fw-i40h7-pmr171-rx.elf` (that exact file); `make -s -C firmware check test` once at the end. Each in the foreground with a `timeout` above its length. Commit and push after each item, the fork first.

## Report

`docs/reports/ui-tidy.md`, at most 25 lines: each item with commits and tests (by name, with counts); the glyphs and their bytes; what was removed; each picture difference in a line, fixed or left; free flash bytes; Next. Branches pushed. Hand back at most 4 lines.
