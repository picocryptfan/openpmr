# coverage-sync: bring `docs/coverage.md` and `docs/next-jobs.md` up to what is built

Agent: pmr171-dev, Sonnet (docs). Call budget 40, hard: about 6 for reading, 20 for coverage.md, 8 for next-jobs.md, the last 6 for the report and push. Written 3 Dec 2026 13:00 UTC by the coordinator. Past about 150k tokens of context with work left: commit, push, write what's left at the end of the report and stop.

## Why

`docs/coverage.md` is the owner's list of what "done" means, and its status column has fallen behind: for example row 30 (WSPR) says "planned" while `docs/next-jobs.md` says the WSPR host code, glue and screen are built, and the fork has `pmr171_wspr_glue.c`; rows for SSTV, WeFax, JS8 and others may be the same. `docs/next-jobs.md` (a triage of 3 Dec) has also fallen behind.

## Start

Worktree `/home/user/Work/pmr171-wt/coverage-sync`, branch `coverage-sync` in main (from master ce98838); the fork is not changed. Read `docs/coverage.md`'s header and legend (the first lines, up to the first table row) and `docs/next-jobs.md` lines 1-45. Don't read reports whole: `ls docs/reports`, then for each row grep the reports for its names and read only each report's title line and its result or Next lines. Glue that exists in the fork: `ls uhsdr/mchf-eclipse/drivers/pmr171/*.c` (in the worktree's `uhsdr/`).

## What to do

1. **coverage.md:** for each row, check its status cell against the reports and the fork's glue, and rewrite the cell to say what is built, in the file's own style: host-tested, glue built, on the screen, in the web app, untested on the radio, each with its report link. Never say a thing works on the radio unless a device report (`docs/reports/*-run*.md` or `docs/device-runs.md`) says it was run and passed. Change no other column, add or remove no rows, keep each cell to about the length the others have. Where a report and the table disagree and you can't tell which is right, leave the cell and list it in the report.
2. **next-jobs.md:** update each item's "Left" to match, and the date in its title line (3 Dec 2026, "refreshed 13:xx UTC" from `date -u`). Keep the file's shape and length.

## Leave alone

Everything but those two files and the report: no code, no other docs, `STATUS.md`, `docs/status-archive.md`, the release roadmap. No device. Scratch files under `$CLAUDE_JOB_DIR/tmp/cs-*`, never `/tmp`. Canadian spelling, plain words, sentence case, no hype.

## Checks

`make -s -C firmware check` once at the end (it checks doc links, if it does; say if it doesn't). Commit coverage.md and next-jobs.md in commits of their own, push after each (`git push -q -u origin coverage-sync` the first time).

## Report

`docs/reports/coverage-sync.md`, at most 30 lines: how many rows changed and how many were already right; the rows still planned with no work done, grouped by section, each with what it needs first (nothing, receive only, TX, the owner); the disagreements you left. Commit it alone. Branch pushed. Hand back at most 4 lines.
