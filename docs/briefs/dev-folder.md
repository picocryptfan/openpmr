# dev-folder: a public `development/` folder with the hidden-settings list and the hardware dump tool, and its README

Agent: pmr171-dev, Sonnet medium (docs and file moves). Call budget 40, hard: 6 for reading, 22 for items 1-4, 12 for the checks and the report. Never guess (a hard rule since 8 Dec 2026): what you can't check, say is not known and what would settle it. Written 8 Dec 2026 15:00 UTC by the coordinator.

## Why

The owner, 8 Dec 2026: "Also I want to post hidden settings list and the hardware dump utility on the github as well in a development folder. With the github readme explaining what its for and who is it for." The repository is public: everything pushed is read by anyone.

## Start

Worktree `/home/user/Work/pmr171-wt/dev-folder`, branch `dev-folder` in this repository (fb995185: master d2678d2b with branch `hw-dump` merged, which brought `tools/hw-dump/`, `CONTRIBUTING-HARDWARE.md`, `docs/hw-dump-design.md` and `.github/ISSUE_TEMPLATE/hardware-dump.md`). No fork change. Read by search and ranges only; first, `~/claude-guides/claude-style-guide/STYLE.md` in full (public writing).

## What to do

1. `git mv docs/hidden-settings.md development/hidden-settings.md`, and fix every reference outside `docs/reports/` and `docs/briefs/` (those are history; leave them): `firmware/Makefile:547-548`, `tools/settings-rows-check.py:204-206`, `CLAUDE.md:25` (a rules file: its own commit), and whatever `git grep -n hidden-settings` finds besides.
2. `git mv tools/hw-dump development/hw-dump`; `CONTRIBUTING-HARDWARE.md` becomes `development/hw-dump/README.md` and `docs/hw-dump-design.md` becomes `development/hw-dump/design.md`. Fix every path to them: the script's own messages and help, its tests (they use `tools/swd/standin_openocd.py`, which stays where it is), the issue template, the design doc, and whatever runs these tests (find it: `docs/reports/hw-dump-code.md` names the run, "hw-dump and swd/test_run 273 passed").
3. `development/README.md`, at most 50 lines, STYLE.md's rules: what the folder is for (tools and records for people working on OpenPMR, not needed to use the radio) and who it's for (developers; owners of a PMR-171, TBR-119 or Q900 willing to send a hardware dump; anyone wondering why a setting is missing). One short section per item: the hidden-settings list (what it holds and why a setting is held, removed or internal) and the hardware dump (what it reads and why we ask, what you need: an ST-Link V2 and an opened radio, read only, tried on one radio, the project's own PMR-171, on Linux; macOS and Windows not tried; keep the full dump, it holds your radio's calibration; send only the summary, through the issue form), each linking to its file. Take every fact from the files themselves; nothing they don't say.
4. Root `README.md`: one line, in the section that fits, pointing to `development/`. Nothing else in README.md.

Public text: no personal details, no home-folder paths, no calibration values, nothing from `vendor/`, `swd/` or `~/Work/pmr171-re`, no legal commentary, Canadian spelling.

## Leave alone

`STATUS.md`, `CHANGELOG.md`, `tools/swd/`, all firmware code, the fork. Other jobs run beside you (tx-indicator, tx-static, battery-colour): stay out of their files. No device, no `openocd`, no USB serial port. Scratch under `$CLAUDE_JOB_DIR/tmp/df-*`. Every run through `tools/capped.sh`.

## Checks

The hw-dump tests and `tools/settings-rows-check.py` as their usual run does them, and the `firmware/Makefile` target holding lines 547-548 on its own: each rc 0 with counts, each before and after the moves (they must match). `git grep -n "tools/hw-dump\|docs/hidden-settings\|CONTRIBUTING-HARDWARE\|docs/hw-dump-design"` outside `docs/reports/` and `docs/briefs/`: none left. The coordinator runs the full merge check after.

Commit after each item (plain one-line messages, no trailers) and push each. Report `docs/reports/dev-folder.md`, at most 20 lines: what moved where, each reference fixed, the checks with counts before and after, Next. Hand back at most 4 lines.
