# update-confirm-1: the radio's "update firmware?" question, whole, clear and on top

Agent: pmr171-dev, Opus high (code in the image that goes to testers; it guards the jump to the updater). Call budget 35, hard: 5 for reading, 14 for the page, 6 for the scene, 10 for the checks and the report. Run times: each build 3-6 min (builds queue on a lock; another job or a merge check may be building), panelsim about 5 min, `make check test` 5-15 min. Run each long one detached and wait in calls of at most 280 s; the waits count in the budget. Read every build's summary line before you write the report, and keep calls for it. Written 5 Dec 2026 05:10 UTC by the coordinator. Past about 150k tokens of context with work left: commit, push, write what's left at the end of the report and stop.

The owner (5 Dec 2026), asked by the app to update: "Connect on radio doesn't show up and its clunky", and "Make it easy for me as if I'm someone else who doesn't know". In their photos, the "Firmware update (USB)" box (`Pmr171UiApps_ShowBox(fu_lines, FU_LINES)` in `pmr171_fwupdate_glue.c`, text in `firmware/fwupdate/fwupdate.c`) shows 3 of its 9 lines for a second. Then the scope and waterfall draw over it, so its last line ("▶ restart, any other key cancels") is never seen, and it cancels itself after 30 s.

## Start

Worktree `/home/user/Work/pmr171-wt/update-confirm`, branch `update-confirm` in both repositories (main 191d7164, fork e013b29d). Read by grepping and reading ranges only: `pmr171_fwupdate_glue.c`, `firmware/fwupdate/`, `Pmr171UiApps_ShowBox`, and how the Apps grid keeps the main view from drawing behind it (the apps-line fix, `docs/reports/apps-line.md`).

## What to do

1. **A page of its own, on top**: while the question is up, nothing behind it draws (no scope, waterfall, S-meter, info line or status bar over it), the same way as the Apps grid. It closes on ▶ (yes), any other key (no) or the time-out, and the main view comes back whole.
2. **Plain words that fit**, for someone who knows nothing about updaters. Every line fits the width with margins. Say who asked (for example "The laptop over USB asks to update this radio's firmware", from the link's own name, or the Apps tile), what ▶ does, that any other key says no, and the seconds left. Use big, clear keys. Drop the "(not yet tested)" lines.
3. **After ▶**: one last screen for about a second before the jump: the screen goes dark while the computer updates the radio, don't unplug the cable or turn the radio off, and it restarts by itself when done.
4. **A panelsim scene** for each way in (the app's request and the Apps tile): the page is whole after a second of the scope running, the time-out closes it and the main view comes back whole, and every line fits. Say whether the first check fails before your fix.

Keep the guards as they are: no jump while transmitting or with a send waiting, and none on a low battery. Keep the 30 s time-out, the jump itself and the sectors the updater may write. Don't change the release name, TX Lock's default or the TX range's default.

## Leave alone

`web/` (another job, update-flow, is changing the app's update page), the store's format, `tools/swd/`, the expander's band select and the clocks. Sectors 0, 14 and 15 and the serial EEPROM: never erased or written, and the flash guard's checks must still pass. No device, no `openocd`, no USB serial port, no key-up. Don't touch `STATUS.md`, `docs/status-archive.md` or `docs/tester-guide.md`. Scratch goes under `$CLAUDE_JOB_DIR/tmp/uc-*`, never `/tmp`. Every test, simulator and runner goes through `tools/capped.sh`. A program that crashes once is a finding: never run it in a loop. Stop every run you start; never hand back with one going.

## Checks

- `~/Work/.venv/bin/python -I tools/panelsim/check.py` through `tools/capped.sh`: rc 0, every scene passing, with the count;
- `tools/build-uhsdr.sh firmware-pmr171`, then `firmware-pmr171-rx`, then `both`, once each and never two at a time: warnings 37, 37 and 38, no bool order FAIL; `tools/check-pmr171-layout.sh` on each pmr171 ELF, with bank 1 free;
- `make -s -C firmware check test` through `tools/capped.sh`, if a file it compiles changed: rc 0, with the names of any failing.

Commit and push after each step, in both repositories where both change.

## Report

`docs/reports/update-confirm.md`, at most 20 lines: what drew over the box and the fix, the page's text, the scenes and whether the first failed before the fix, the checks with their results, Next. Commit it alone. Push the branch in both repositories. Hand back at most 4 lines.
