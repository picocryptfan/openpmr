# settings-design-1: the Settings app on the radio, designed whole

Agent: pmr171-dev, Opus xhigh (design). Call budget 40, hard: keep the last 8 for the doc and the report. Written 06 Dec 2026 06:52 UTC by the coordinator. Past about 150k tokens of context with work left: commit, push, write what's left at the end of the report and stop.

## Why

The owner (5 Dec 2026) on UHSDR's menu: "it needs a ton of work... It doesn't exist unless you know about it. And it includes a ton of stuff we don't need", and of the replacement: "It should take over the whole screen. And should be clear, and easily navicatable". The project's goal is that the radio and every setting can be run 100 % from a phone or laptop app too, so the radio's list and the app's list come from one table. `docs/screen-plan.md` §4a (lines 54-56) is the requirement; the common frame and fonts are earlier in that file.

## Read only

- `docs/screen-plan.md`: the top (the frame, fonts, keys) and §4a, §8 (SET).
- `docs/settings-map.md` (71 lines): every setting, its UHSDR id or our config id, and what the web app reads and writes.
- `docs/stock-firmware.md` § 3 "Menu settings": what the stock offers.
- `firmware/uiapps/` (`ua_rows`, the SET page as it is) and `uhsdr/mchf-eclipse/drivers/pmr171/pmr171_uiapps_glue.c`: the Apps grid and how a page takes the screen and the keys.
- `firmware/menuwalk/menuwalk.h` and the link's settings messages in `docs/protocol.md` (search SETTING): how the app reads and writes settings now.
- For what UHSDR's menu holds that this radio still needs: search `uhsdr/mchf-eclipse/drivers/ui/menu/` by label, never read it whole.

## What to make

`docs/settings-app.md`, at most 150 lines, on branch `settings-design` (worktree `/home/user/Work/pmr171-wt/settings-design`):

1. The groups and, in each, every setting this radio uses: plain name, where it lives now (store id, UHSDR `ts` field or config id), values or range, default, and whether it needs a restart. Settings UHSDR has that this radio doesn't use are listed in one line each as dropped, with why.
2. The screens: rows and fonts in the common frame, how a long group scrolls, how a value is edited (a list, a number with steps, text by multi-tap or the app), the keys and the encoder, how to leave, and how a changed value is saved (the store's rules, flash wear).
3. One table, two lists: how the radio's pages and the app's settings page come from the same table, and what the link needs (existing messages, or what to add, by name).
4. The way off UHSDR's menu: what still needs it, in order, and when the hold-MENU-then-0 way in can go.
5. Size: an estimate of flash for the table and the pages against what's free (`build/merge-check.txt` line "flash free": bank 1 67,772 B, sectors 8-9 22,572 B), and where the table goes.
6. The jobs, two to four, each with its size, its tests (host and panelsim scenes) and what it leaves alone.
7. Questions for the owner, one line each, with a recommendation and what happens if they say nothing.

Keep TX Lock's and the TX range's defaults, and their meaning, as they are (`CLAUDE.md`).

## Leave alone

All code: this job writes the design only. `STATUS.md`. No device, no `openocd`, no USB serial port, no builds. Scratch under `$CLAUDE_JOB_DIR/tmp/sd-*`.

## Report

`docs/reports/settings-design.md`, at most 15 lines: what the doc decides, the jobs, the questions. Commit the doc and the report separately, push the branch. Hand back at most 4 lines.
