# mode-menu: MODE opens the Modes list, hold MODE opens the mode's settings, and a DIGI row

Agent: pmr171-dev, Opus high (the keys and the mode glue on the radio). Call budget 42, hard: about 6 for reading, 22 for the code, mockup and tests, 8 for the checks, the last 6 for the report. Items in priority order; stop an item that grows past 12 calls and put it in Next. Written 2 Dec 2026 21:33 UTC by the coordinator. Past about 150k tokens of context with work left: commit, push, write what's left at the end of the report and stop.

## Start

Worktree `/home/user/Work/pmr171-wt/mode-menu`, branch `mode-menu` in main and in the fork (`uhsdr/`), from master 6cc75db and fork 05908c8c (local merges of wspr-glue-2 and wspr-screen, not yet on origin's master; your branch push carries them). Search, don't read whole files: `firmware/uikeys/uikeys.c` (the `UK_MODE` row at line 21: press `NEXT_MODE`, hold `SIDEBAND`, double `MODE_LIST`) and `uikeys.h` (`enum uk_mode`, line 163), the fork's `pmr171_modekey_glue.c` (how a uk_mode becomes a demod and digital mode, lines 38-67), the mode list and its ▶ settings panels, how `DEMOD_DIGI` is labelled and saved (`pmr171_mainview_glue.c:153`, `pmr171_cat_glue.c:178-193`, `pmr171_chanui_glue.c:55-77`), and in `docs/screen-mockup.html` `MODES` (line 241), the MODE key's handling and help text, and the settings panels (`MFDV` and the others near line 284).

## The owner's words (2 Dec 2026, about 21:31 UTC, on image Z)

"ok i think quick press mode should just open the mode selection screen and long press mode on main screen opens that modes specific settings page. but make sure digi is in the mode menu it currenty isnt. also when you try to go to digi it skips out of it and goes to freedv"

## What to do

1. **MODE press** opens the Modes list, the current mode's row highlighted (the knob and ▲▼ move, MENU picks and closes, ▶ opens the row's settings, as now). MODE pressed again while the list is open closes it with no change. The double press goes (so a press acts at once, with no wait for a second press); the press list and `NEXT_MODE` go from MODE's row; LSB and USB are picked from the list, so the hold's sideband swap goes too.
2. **MODE hold** on the main screen, and on each mode's own screen (FT8, JS8, WSPR, FreeDV, the text decoders), opens the current mode's settings page, the same page ▶ opens from its row in the list. Every mode in the list has one; if one doesn't, say which in the report and give it the rows its mode already has in the menus.
3. **DIGI row.** A DIGI row in the Modes list after FM (`UK_MD_DIGI`): `DEMOD_DIGI` with no digital mode (UHSDR's data mode: the receive audio to the USB sound card and the transmit audio from it, for an app on the phone or laptop, with no decoder on the radio), USB by default, with a settings page (the sideband, and the filter rows its mode already has). Find why picking DIGI now lands on FreeDV and fix it, so DIGI stays DIGI from the list, from CAT and the web app (`CAT_M_DIGI`), from a channel, and across a power-off (the store keeps the mode). FreeDV, RTTY and PSK31 keep their own rows and their digital modes.
4. **Mockup first, then the radio:** `MODES` gets DIGI, the MODE key's press and hold and the help text change to match, DIGI gets its settings panel; the fork's screens match. Panelsim scenes: the Modes list with DIGI (it scrolls if it no longer fits), DIGI's settings page, and the main screen in DIGI (the mode shown as "DIGI").
5. Update the key tables and help wherever MODE's press, double and hold are described (search the docs and the fork's help strings for "double" and "sideband" near MODE).

## Leave alone

The TX path and PTT (DIGI keys through `firmware/txpolicy/` as `DEMOD_DIGI` does now), the decoders (`firmware/wspr/`, FT8, JS8, FreeDV's codec), every other key's press and hold, the store's format, sectors 0, 14, 15 and the serial EEPROM, `tools/swd/`. No device, no USB serial port. Scratch files under `$CLAUDE_JOB_DIR/tmp/mm-*`. PNGs are never committed. Another job, wspr-speed, works at the same time in `firmware/wspr/` only.

## Checks

By-name host tests any time (`test_uikeys`, `test_uimodes`, `test_chanui`, `test_cat` and anything you touch). Panelsim, the mockup render, the ARM build and `make check test` each wait for the build lock in the same command: `flock -w 590 ~/Work/pmr171-open-source/build/merge-check.lock true`, once; if it times out, don't wait again: commit, push, hand back with those listed as not run. Then panelsim `check.py` all scenes pass with no covers and no new fork warning; `node tools/mockup-shot.js` draws every scene with no script error; one ARM build at the end, `tools/build-uhsdr.sh firmware-pmr171-rx`, then `tools/check-pmr171-layout.sh build/uhsdr/fw-i40h7-pmr171-rx.elf` (that exact file, never `fw-i40h7.elf`); `make -s -C firmware check test` once at the end. Each in the foreground with a `timeout` above its length. Commit and push after each item, the fork first.

## Report

`docs/reports/mode-menu.md`, at most 25 lines: each item with commits and tests (by name, with counts), why DIGI fell to FreeDV and the fix, the Modes list's rows in order, the settings page each mode opens on hold, the scenes, free flash bytes, what the owner should try on the radio, Next. Branches pushed. Hand back at most 5 lines.
