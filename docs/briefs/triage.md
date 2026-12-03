# triage: what's left on the roadmap without the radio, and Decisions in force out of STATUS

Agent: pmr171-dev, Sonnet (docs). Call budget 26, hard: about 10 for reading, 10 for writing and moves, the last 6 for the report. Written 3 Dec 2026 01:37 UTC by the coordinator. Past about 150k tokens of context with work left: commit, push, write what's left at the end of the report and stop.

## Start

Worktree `/home/user/Work/pmr171-wt/triage`, branch `triage` (main only), from master a20971f (local commits not yet on origin's master; your branch push carries them). Read `docs/reports/status-trim-4.md` line 33 (its advice on Decisions in force). Search, don't read whole files.

## What to do

1. **Next jobs list:** `docs/next-jobs.md`, at most 60 lines. For each `docs/roadmap.md` item not marked "Done" (read the items in parts of 30 lines; search `docs/reports/` by the item's key words to see what's built), one line: the item number and name, what's built (report names), what's left, and whether what's left needs the radio (none / receive only / a flash / TX with the owner), the owner's word, or nothing. Then a short list, in order, of the eight jobs that need nothing from the radio or the owner and move the project most toward the owner's goal in `CLAUDE.md` ("all the ham radio protocols, features, and needs are fulfilled by this radio and a phone or laptop"; "completely control the radio and settings 100% from either a phone or laptop"), each with a one-line reason and a rough size. Don't list jobs already running or merged in the last day: crypt-keys (running), hop-core, crypt-core, swr-sweep, swr-ui, ui-tidy.
2. **Decisions in force:** for each line of `STATUS.md`'s "Decisions in force", find where its decision is recorded (a doc, a report, a code comment, `CLAUDE.md`, the roadmap). A line recorded whole elsewhere moves word for word to `docs/status-archive.md` under "Moved 3 Dec 2026 HH:MM UTC (triage, Decisions in force: recorded elsewhere)", the time from `date -u`. A line recorded only in part or nowhere: write the decision into the doc where it belongs (key rules in `docs/keys-plan.md`, screen answers in `docs/screen-plan.md`, working rules in `docs/working.md`), in plain words with the owner's date, then move the line the same way. Never reword a line that stays, and never change what a decision says.

Never touch Session handoff, Pick up here, Waiting on me, Parked or Queue in `STATUS.md`: the coordinator edits those while you work. Append to the archive only at its end, in one commit.

## Leave alone

Code, the fork, `CLAUDE.md`, the mockup. No device. Another job, crypt-keys, works in `firmware/crypt/`, `firmware/oproto/`, `web/` and the fork. Scratch files under `$CLAUDE_JOB_DIR/tmp/tr-*`.

## Checks

`wc -w STATUS.md` before and after; every moved line found word for word in the archive (`grep -F` each one's first 60 characters, a count, not a list); `wc -l docs/next-jobs.md`. Commit and push after each item.

## Report

`docs/reports/triage.md`, at most 25 lines: the eight jobs in one line each; STATUS words before and after; how many Decisions lines moved, and which docs got new lines (file and line); what's left over 2,500 and what would fix it. Branch pushed. Hand back at most 4 lines.
