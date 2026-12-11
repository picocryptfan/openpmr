# rel11-prep: test.11's text, drafted on a branch (not published)

Agent: pmr171-dev, Sonnet (release text from the reports). Call budget 30, hard: 12 for reading, 12 for writing, 6 for checks and the report. Past about 150k tokens of context with work left: commit, push, write what's left and stop. Never guess (a hard rule since 8 Dec 2026): each line from a report or commit; "tried on the radio" only where a radio-check row ran it. Written 10 Dec 2026 by the coordinator.

## Why
The owner hasn't said to publish test.11 yet; when they do, its text should be ready. Everything merged since test.10 (tag `v1.0-beta1-test.10`, main f3058a20) is in master now: `git log --oneline f3058a20..origin/master --merges` lists the merges, and each has a report in `docs/reports/` by its branch name. Radio checks: `docs/reports/radio-check-4.md` (with -4b), `radio-check-5.md`, and `git show origin/radio-check-6:docs/reports/radio-check-6.md` (merge 19, being checked, adds it and `storecheck-l3`, a tool only).

## Start
Worktree `/home/user/Work/pmr171-wt/rel11-prep`, branch `rel11-prep` (main only). Read `STYLE.md` in `~/claude-guides/claude-style-guide/` in full first (public writing). Then by search: `CHANGELOG.md`'s test.10 section (the form to follow), `README.md`'s what works, what doesn't, not tested and known bugs, `docs/public/facebook-post.md`'s test.10 post, `docs/release-checklist.md` § 6 and 8.0, and the reports above.

## What to write
1. `CHANGELOG.md`: a `## 1.0-beta1-test.11 - (date when published)` section above test.10's, in the same form: what changed since test.10, each item marked tried on the radio (with its radio-check row) or not yet tried. Must be in it: the stock channel import fix (channels from an earlier import need Settings > Import channels again, which replaces the whole channel list); the channel store's new layout (an older build shows an empty channel list on a moved store; nothing is lost and this build shows them again); the HF key-up's changes (not yet tried keyed).
2. `README.md`: what works, what doesn't, not tested and known bugs brought up to date from the same reports.
3. `docs/public/facebook-post.md`: a test.11 post below test.10's, marked "draft, not published", in the post's usual form.
Public text rules (the project's `CLAUDE.md`): nothing about TX outside the ham bands; no tester named; no legal commentary; Canadian spelling.

## Leave alone
Code, `uhsdr/`, `STATUS.md`, `docs/release-checklist.md`, `vendor/`, `swd/`. No tag, no release, no push to master: this branch only. Scratch under `$CLAUDE_JOB_DIR/tmp/r11-*`.

## Report
`docs/reports/rel11-prep.md`, at most 15 lines: what each file got, and each claim you couldn't source. Commit and push branch `rel11-prep`. Hand back at most 3 lines.
