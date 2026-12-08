# hidden-settings: one list of every setting hidden, held or removed, and why, kept true by the rows check

Agent: pmr171-dev, Sonnet (docs and a check script). Call budget 35, hard: 10 for reading, 18 for the doc and the check, 7 for the checks and the report. Never guess (a hard rule since 8 Dec 2026): a reason you can't find in the code, a report or the owner's words is written "not known" with what would settle it.

## Why

The owner (8 Dec 2026): "I want you to keep track of all the settings we have hidden or removed because it would be a bad idea to change them in one way or another".

## Start

Worktree `/home/user/Work/pmr171-wt/hidden-settings`, branch `hidden-settings` (main 6b6f10b4, fork fc1e3ea8). Read by search and ranges: `tools/settings-rows-check.py` (its lists INTERNAL, NOT_READ, HELD, FLAG_NOT_READ, FLAG_HELD, TOUCH, OURS and the comments that give each entry's reason), `docs/settings-app.md` §1 (the four list paragraphs, "Dropped, with why", §7's owner answers), and for reasons: `docs/reports/menu-out.md` (fixes 1-9), `menu-out-review-2.md`, `menu-out-review-3.md`, `integ-11.md` (TCXO), `docs/reports/tune-limits.md` and `tuner-switch.md` (the SWR trip's lowest setting), `owner-asks.md` (model question), `docs/stock-firmware.md` for stock settings we don't offer.

## What to do

1. `docs/hidden-settings.md` (at most 150 lines), in plain words for the owner, three sections:
   - **Held because changing them is risky**: each with what it is, where it used to be changed (UHSDR's menu, the stock's menu), what goes wrong if it's changed (in concrete terms: "a toggle quadruples the drive against the calibration"), what sets it now (the calibration import, a default, our TX policy), and the date and job. HELD's 11 calibration fields and the two band-scale bits at least; `FLAGS1_TX_OUTSIDE_BANDS` (our TX range governs); any setting whose range was narrowed for safety (the SWR trip's lowest setting 2, no "off"); anything else you find with such a reason.
   - **Removed because nothing uses them or the owner dropped them**: NOT_READ and the touch-only bits, the TCXO rows, the transverter offsets and any other "Dropped" entry, each with its reason in one line.
   - **Internal**: kept by the firmware itself, one line each.
   Each entry names its store id or field so a search finds it.
2. The rows check fails when a HELD, FLAG_HELD, NOT_READ, FLAG_NOT_READ, TOUCH or INTERNAL entry has no line in `docs/hidden-settings.md`, and when the doc names a field that's on none of those lists and has a row; a negative for each.
3. In the project's `CLAUDE.md`, the "Docs:" line gains `docs/hidden-settings.md` (every setting hidden or removed, and why; the owner, 8 Dec 2026), a few words only, in a commit of its own.

Docs and the check script only: no firmware code. Leave `STATUS.md`, `README.md`, `CHANGELOG.md` alone. Scratch under `$CLAUDE_JOB_DIR/tmp/hs-*`. Plain words, Canadian spelling (read `~/claude-guides/claude-style-guide/STYLE.md`'s plain-writing part first). Checks: the rows check and its negatives, `make -s -C firmware check-rows` if that target exists. Commit and push after each step. Report `docs/reports/hidden-settings.md`, at most 12 lines: counts per section, entries marked not known. Hand back at most 4 lines, with the held list's entries named. Written 8 Dec 2026 by the coordinator.
