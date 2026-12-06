# settings-move-4: Receive part 2, then the Modes group, paid for in bank 1

Agent: pmr171-dev, Opus high (code in the image). Call budget 60, hard: 6 for reading, 22 for item 1, 20 for item 2, 12 for item 3, the checks and the report. Run times: a build 3-6 min (builds queue on a lock; the coordinator may be building), panelsim about 8 min on a busy machine. Run each long one detached and wait in calls of at most 280 s; the waits count in the budget. Written 06 Dec 2026 10:44 UTC by the coordinator. Past about 150k tokens of context with work left: commit, push, write what's left at the end of the report and stop. Never hand back with a run of yours still going: wait for it or stop it by its process group, and give its result.

## Why

The owner wants one Settings app that takes the whole screen, with every setting this radio uses, and UHSDR's menu gone. The design is `docs/settings-app.md` (§1 groups 4 Receive and 5 Modes, §2, §5, §6 job 3). Parts 1-3 moved Display, Sound, Transmit and half of Receive (`docs/reports/settings-move-3.md` and the reports before it). The base is `settings-move-3` e63f5673 / fork 9231cba7, which is under review now: any fixes from that review land on `settings-move-3` and the coordinator merges them, so don't touch VOX, line in gain, the mode panel's refusal or CAT's mic gain.

## Start

Worktree `/home/user/Work/pmr171-wt/settings-move-4`, branch `settings-move-4` in both repositories. Read by searching and reading ranges only: `docs/reports/settings-move-3.md` (its Next), `firmware/settings/`, the glue's `row_get` and `row_set`, panelsim's set scene and stubs (how part 3 counted side effects), and each setting's UHSDR menu entry and handler case in `ui_menu.c`.

## What to do

1. **Receive part 2**: SSB and CW edges, band pull, keep out-of-band frequency, the RX filter model, and any other §1 Receive row not yet in the table. Each into the table, its setter on UHSDR's own update function with every side effect kept, its UHSDR menu entry and handler case removed in the same commit (a case the mode panel or another caller still uses stays, and you say which), `web/settings.js`'s V1 aliases kept working, with panelsim set counts for each side effect and `test_menuwalk`'s pins moved to the table.
2. **Group 5 Modes**, the same way, if the budget allows; split it into two commits if it is large.
3. **The minor findings** left from `docs/reports/settings-link-review.md` and `docs/reports/settings-move-review.md` (settings-move-3's report lists which are done), smallest first; list those left.

For each new test, show it fails with its behaviour removed (one throwaway edit, reverted; say which). Each commit must leave bank 1 at or above 67,868 B free (`tools/check-pmr171-layout.sh`): if a group can't pay for itself, stop and say by how much it fell short; never lower the floor. TX Lock's default (off; on only in a tester build) and the TX range's default (Filters) stay exactly as they are; the SWR trip and every protection hold.

## Leave alone

Groups 6 onward, calibration data, the EEPROM, the TX policy's rules, the store's format and ids, `tools/swd/`, `pmr171/` unless a test there breaks. Sectors 0, 14 and 15 and the serial EEPROM: never erased or written. No device, no `openocd`, no USB serial port, no key-up. Don't touch `STATUS.md`. Scratch under `$CLAUDE_JOB_DIR/tmp/sm4-*`. Every test, simulator and runner through `tools/capped.sh`.

## Checks

- `tools/build-uhsdr.sh firmware-pmr171` after each group and `tools/check-pmr171-layout.sh` on its ELF: warnings 37, no bool order FAIL, bank 1 free stated. (The -rx and both builds run in the coordinator's merge check.)
- `~/Work/.venv/bin/python -I tools/panelsim/check.py` and `node --test web/test/` through `tools/capped.sh`: rc 0, with the counts, on your final code.
- Only the host tests your change touches, by name (`make -s -C firmware build/test_settings build/test_menuwalk build/test_uiapps`, run each, and any other whose source you touch), through `tools/capped.sh`. The full suite runs in the coordinator's merge check.

Commit and push after each step, in both repositories where both change.

## Report

`docs/reports/settings-move-4.md`, at most 20 lines: the settings moved and UHSDR items removed, cases kept and why, bank 1 free after each commit, the tests and the throwaway edit each caught, the findings fixed and left, the checks with results, Next (the groups left). Commit it alone, push both branches. Hand back at most 4 lines.
