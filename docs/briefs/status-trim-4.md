# status-trim-4: STATUS.md under its 2,500-word limit, nothing lost

Agent: pmr171-dev, Sonnet (docs). Call budget 22, hard: about 6 for reading, 10 for the moves, the last 6 for the report. Written 3 Dec 2026 00:00 UTC by the coordinator. Past about 150k tokens of context with work left: commit, push, write what's left at the end of the report and stop.

## Start

Worktree `/home/user/Work/pmr171-wt/status-trim-4`, branch `status-trim-4` (main only), from master 3317bff. Read `docs/reports/status-trim-3.md` (its suggestion: Decisions in force lines already recorded in code or docs, about 1,000 words). Read the status file rules in `~/claude-guides/claude-working-guide/GUIDE.md` §4 (search "status file"), only that part. `wc -w STATUS.md` is 4,496 now; the limit is 2,500.

## What to do

1. **Decisions in force.** For each line, search the repository (`docs/`, `firmware/`, the fork's `drivers/pmr171/`) for where its decision is already recorded: a design doc, a report, a code comment, `CLAUDE.md` or the roadmap. A line whose whole decision is recorded elsewhere moves word for word to `docs/status-archive.md` under a new heading "Moved 3 Dec 2026 HH:MM UTC (status-trim-4, Decisions in force: recorded elsewhere)", the time from `date -u`. A line recorded only in part, or nowhere else, stays as it is. Never reword or shorten a line that stays.
2. **Queue:** lines that are done (merged, answered or recorded elsewhere) move the same way under their own heading.
3. Count again. If 2,500 isn't reached, say what's left over, by section, and what would get it there; don't move anything else.

Never touch the Session handoff section, Pick up here, Waiting on me or Parked: the coordinator edits those while you work.

## Leave alone

Every file but `STATUS.md`, `docs/status-archive.md` and your report. Other jobs at the same time: swr-sweep (the fork, `firmware/`) and hop-crypt (a design doc). Scratch files under `$CLAUDE_JOB_DIR/tmp/st-*`.

## Checks

`wc -w STATUS.md` before and after; every moved line found word for word in the archive (`grep -F` each one's first 60 characters, a count, not a list). Commit and push after each item.

## Report

`docs/reports/status-trim-4.md`, at most 30 lines: words before and after by section; a table of the moved lines (the first five words, then where each is recorded, file and line); what's left over the limit and what would fix it. Branch pushed. Hand back at most 4 lines.
