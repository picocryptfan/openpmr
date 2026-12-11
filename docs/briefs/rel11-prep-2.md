# rel11-prep-2: test.11's draft text brought up to merge 25 (not published)

Agent: pmr171-dev, Sonnet (release text from the reports). Call budget 30, hard: 12 for reading, 12 for writing, 6 for checks and the report. Past about 150k tokens of context with work left: commit, push, write what's left and stop. Never guess (a hard rule since 8 Dec 2026): each line from a report or commit; "tried on the radio" only where a radio-check row ran it. Written 11 Dec 2026 by the coordinator.

## Why
`rel11-prep` (merged into this branch: `docs/reports/rel11-prep.md`) drafted test.11's CHANGELOG section, README lines and post up to merge 19. Merges 20-25 since: `git log --oneline 0292f30e..origin/master --merges`; each merge's branch has a report in `docs/reports/`. Radio checks: radio-check-7 to -12 (`docs/reports/radio-check-7.md` to `-11.md`, and `git show origin/radio-check-12:docs/reports/radio-check-12.md`). The owner hasn't said to publish.

## Start
Worktree `/home/user/Work/pmr171-wt/rel11-prep-2`, branch `rel11-prep-2` (main only, based on master with rel11-prep merged). Read `STYLE.md` in `~/claude-guides/claude-style-guide/` in full first. Then by search: the draft's test.11 section in `CHANGELOG.md`, `README.md`'s what works, what doesn't, not tested and known bugs, `docs/public/facebook-post.md`'s draft test.11 post, and the reports of merges 20-25.

## What to write
Bring the three drafts up to merge 25, in their existing form, each item marked tried on the radio (with its radio-check row) or not yet tried. Must be in it:
- In test.10 and earlier the radio lost its last frequency at every restart (each band's stored frequency came back divided by four, then reset to the band's default); fixed, tried (radio-check-9 and -10). Known-bugs line for test.10 users.
- Tuning by the app, by CAT or by the keypad moves the band memory with it and keeps the mode; a frequency outside the bands goes under the nearest band; the band list recalls each band's last frequency and mode (FT8 keeps its FT8 frequency). Tried, with Hamlib's rigctl for CAT (radio-check-12).
- The app: the knob turns by its step count, the knob press, a key's reply in its own frame, RIT and XIT read; the first knob turn after the app connects now tunes (radio-check-12; its reply is slow, about 140 ms: a known limit).
- The HF key-up's changes, the speaker off while keyed among them: not yet tried keyed.
Public text rules (the project's `CLAUDE.md`): nothing about TX outside the ham bands; no tester named; no legal commentary; Canadian spelling. Leave out tools that only the developers use (settings-read, stock addresses, release-files) unless the draft already names such tools.

## Leave alone
Code, `uhsdr/`, `STATUS.md`, `docs/release-checklist.md`, `vendor/`, `swd/`. No tag, no release, no push to master: this branch only. Scratch under `$CLAUDE_JOB_DIR/tmp/r112-*`.

## Report
`docs/reports/rel11-prep-2.md`, at most 15 lines: what each file got, and each claim you couldn't source. Commit and push branch `rel11-prep-2`. Hand back at most 3 lines.
