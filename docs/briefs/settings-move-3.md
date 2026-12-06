# settings-move-3: the reviews' fixes, then the Receive group, paid for in bank 1

Agent: pmr171-dev, Opus high (code in the image; VOX and the TX gains). Call budget 60, hard: 6 for reading, 18 for item 1, 22 for item 2, 14 for item 3, the checks and the report. Run times: each build 3-6 min (builds queue on a lock; the coordinator may be building), panelsim about 5 min, `make check test` 10-25 min. Run each long one detached and wait in calls of at most 280 s; the waits count in the budget. Written 06 Dec 2026 10:17 UTC by the coordinator. Past about 150k tokens of context with work left: commit, push, write what's left at the end of the report and stop. Never hand back with a run of yours still going: wait for it or stop it, and give its result.

## Why

The owner wants one Settings app that takes the whole screen, with every setting this radio uses, and UHSDR's menu gone. The design is `docs/settings-app.md` (§1 group 4 Receive, §2, §5, §6 job 3). Parts 1 and 2 moved Display, Sound and Transmit (`docs/reports/settings-move.md`, `docs/reports/settings-move-2.md`); the base is `settings-move-2` 63af2b1a / fork 3689e039 (the review's finding 1 is fixed there): bank 1 67,644 B free.

## Start

Worktree `/home/user/Work/pmr171-wt/settings-move-3`, branch `settings-move-3` in both repositories. Read by searching and reading ranges only: `docs/reports/settings-move-2-review.md` (findings 2-10), `docs/reports/settings-move-review.md` and `docs/reports/settings-link-review.md` (their minor findings), `firmware/settings/`, the glue's `row_get` and `row_set`, and each Receive setting's UHSDR menu entry and handler case in `ui_menu.c`.

## What to do

1. **settings-move-2-review's findings 2, 4, 5, 7 and 8**, each with a test that fails before its fix:
   - 2 and 3: while transmitting (or with a PTT asked for), turning VOX off or its level down is allowed; only arming it (off to on, or level 0 to more with VOX on) is refused, on the page and over the link.
   - 4: line in gain sets the TX gain of the TX audio source picked, USB audio and USB I/Q included, as UHSDR's case did.
   - 5: the setter tests also count Mic gain's codec call, the encoder display refresh, and line gain's copy to the right channel.
   - 7: the mode panel's refusal also covers a PTT asked for. 8: CAT mic gain clamped to the row's range.
2. **Group 4 Receive**: every §1 row not yet in the table, into it, its setter on UHSDR's own update function with every side effect kept, its UHSDR menu entry and handler case removed in the same commit, `web/settings.js`'s V1 aliases kept working for the items removed, with setter tests in the style of part 2's. Each commit must leave bank 1 at or above 67,644 B free (`tools/check-pmr171-layout.sh`): if the group can't pay for itself, stop and say by how much it fell short; never lower the floor. Split the group into two commits if it is large.
3. **The rest, smallest first**, as the budget allows: a node test for the V1 aliases (owed from part 1), settings-move-2-review findings 9 and 10, then the minor findings left from the other two reviews. List those left.

TX Lock's default (off; on only in a tester build) and the TX range's default (Filters) stay exactly as they are; the SWR trip and every protection hold.

## Leave alone

Groups 5 onward, calibration data, the EEPROM, the TX policy's rules, the store's format and ids, `tools/swd/`, `pmr171/` unless a test there breaks. Sectors 0, 14 and 15 and the serial EEPROM: never erased or written. No device, no `openocd`, no USB serial port, no key-up. Don't touch `STATUS.md`. Scratch under `$CLAUDE_JOB_DIR/tmp/sm3-*`. Every test, simulator and runner through `tools/capped.sh`.

## Checks

- `tools/build-uhsdr.sh firmware-pmr171`, then `firmware-pmr171-rx`, then `both`, once each and never two at a time: warnings 37, 37 and 38, no bool order FAIL; `tools/check-pmr171-layout.sh` passing on each pmr171 ELF, bank 1 free stated.
- `~/Work/.venv/bin/python -I tools/panelsim/check.py` and `node --test web/test/` through `tools/capped.sh`: rc 0, with the counts.
- `make -s -C firmware check test` through `tools/capped.sh`, detached: its rc, with the names of any failing.

Commit and push after each step, in both repositories where both change.

## Report

`docs/reports/settings-move-3.md`, at most 20 lines: the fixes and the test that failed before each, the Receive settings moved and UHSDR items removed, bank 1 free after each commit, the findings fixed and left, the checks with results, Next (the groups left). Commit it alone, push both branches. Hand back at most 4 lines.
