# test5-docs-1: the changelog entry and tester guide for 1.0-beta1-test.5

Agent: pmr171-dev, Sonnet (docs). Call budget 20, hard: 8 for reading, 8 for writing, 4 for checking and the report. Written 06 Dec 2026 13:21 UTC by the coordinator. Past about 150k tokens of context with work left: commit, push, write what's left at the end of the report and stop.

## Why

The next tester build, 1.0-beta1-test.5, carries the Settings app: on the radio, one full-screen app (hold MENU) with groups Display, Sound, Transmit, Receive, Modes (CW, the CW decoder and FM so far), Scan, Position and time and System, each setting with a help text; in the app (laptop or phone), the settings page built from the radio's own list over the cable, the same checks as on the radio, and backups from older builds still restoring. The owner's words: "Make it easy for me as if I'm someone else who doesn't know", and the goal "to be able to completely control the radio and settings 100% from either a phone or laptop".

## Start

Worktree `/home/user/Work/pmr171-wt/test5-docs`, branch `test5-docs` (main 8eb3eb0e). Read `~/claude-guides/claude-style-guide/STYLE.md` in full first. Then, by searching and reading ranges only: `CHANGELOG.md`'s test.4 entry (the form to follow), `docs/tester-guide.md` (its headings, "The app" and "Known issues"), `docs/settings-app.md` §1-2 (what the app is), and the reports `docs/reports/settings-table.md`, `settings-link.md`, `settings-move.md` to `settings-move-6.md` and `flash-room-2.md`, their first lines and Next only. `git log --oneline 94a27864..HEAD` (test.4 is main 94a27864) lists what changed; read subjects, not diffs.

## What to do

1. **`CHANGELOG.md`**: a `## 1.0-beta1-test.5 - 2026-12-06` entry above test.4's, in its form: one opening line (the fifth build for testers, not a release, TX Lock is on in this build), then at most 10 bullets of changes since test.4 a tester would notice, plain words, no file names or ids.
2. **`docs/tester-guide.md`**: a new section "Settings" after "The app": how to open the Settings app on the radio (the keys, from the code and the design: check `firmware/uiapps/` and `docs/settings-app.md` for the real ones), how to move between groups and change a setting, what the amber TX settings mean (refused while transmitting), and where the same settings are in the app; at most 15 lines. Update the title's build name and any line that names test.4 as the current build. In "Known issues", add: not every setting has moved yet (the rest are under "UHSDR menu", the last group), and remove any issue the changes fixed.

No legal commentary. Canadian spelling. Times, if any, in UTC.

## Leave alone

Code, `STATUS.md`, `docs/status-archive.md`, other docs. Don't change the release name anywhere (the coordinator does). Scratch under `$CLAUDE_JOB_DIR/tmp/t5d-*`.

## Report

Commit the changelog and the guide as two commits, push the branch. No report file: hand back at most 4 lines (the commits, and anything you couldn't confirm from the code, such as a key).
