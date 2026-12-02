# mockup-chan: the channels list, scanning and mute in the screen mockup

Agent: pmr171-dev, Sonnet (mockup and docs). Call budget 30, hard: about 6 for reading, 18 for the mockup, 2 for a check, the last 4 for the report. Written 2 Dec 2026 05:31 UTC by the coordinator. Main repository only, `docs/screen-mockup.html` and your report: no firmware, no builds, no panelsim, no device. `layouts-2` works beside you on the fork's drawing: leave the code alone. Past about 150k tokens of context with work left: commit, push, write what's left in the report, stop.

## Start

Worktree `/home/user/Work/pmr171-wt/mockup-chan`, branch `mockup-chan` (main e2d851c: keys-1b, ui-finish-3, layouts and chan-list-2 merged). Read, by section: `docs/keys-plan.md` (the key table, scanning, channels), `docs/reports/chan-list.md` (item 1 and "The list's look"), `docs/reports/chan-list-2.md`, `docs/reports/keys-1b.md`. Then the mockup's `S` state, `POP`, `drawBar`, `vMain` and its key handler.

## What the radio does now (the firmware is the reference; where the mockup differs, follow the firmware)

- BAND hold opens the channels list. ▲ ▼ (held: repeat) and the knob move; MENU or the knob press on a used line goes to it, on an empty line saves the VFO there (name entry first); ▶ opens a used line's menu (Save over, TX/RX tone, DCS, offset, power, skip, name, clear; Save over and Clear ask once more); ◀ or BAND hold closes it; A/B goes to the VFO from the list and from channel mode. Other keys do nothing while it's up.
- ◀ ▶ press: one step down or up; hold: scan down or up (the band in VFO mode, the channels in channel mode). While scanning: ◀ ▶ skip that way, any other key or a knob turn stops it.
- AF hold: mute on or off. ▲ ▼ hold repeats.
- Scan settings are SET rows (range, on a signal, level, wait, time, priority and its channel): names and defaults as `firmware/uiapps` has them.

## What to do

1. The channels list view as "The list's look" says (rows, columns, colours, the selected line, the bottom hint line, the name entry, the menu, the confirm), with the keys above working in the mockup and a few sample channels in `S`.
2. Channel mode on the main view (the channel number and name where the VFO label is) and A/B back to the VFO.
3. Scanning in the mockup: ◀ ▶ hold starts it, the yellow scanning label on the main view and its key line, ◀ ▶ skip, any other key stops.
4. Mute: AF hold toggles it, and the main view shows it as the firmware does (or as a short key-line note if the firmware draws nothing: say which).
5. The scan settings rows in SET.
Keep every key line within 320 px at the mockup's text size; nothing cut or overlapping.

## Check

The page's script parses (`node --check` on the extracted script, or a headless browser load with no console errors if one is installed). Look at the list, the menu, the name entry and scanning in a headless screenshot if you can; keep pictures under `$CLAUDE_JOB_DIR/tmp/mkc-*`, never commit them.

## Leave alone

All code, `firmware/`, `uhsdr/`, `web/`. Commit nothing from `vendor/` or `swd/`, no PNGs.

## Report

`docs/reports/mockup-chan.md`, at most 25 lines: each item with its commit, what you could not match to the firmware, Next. Branch pushed. Hand back at most 5 lines.
