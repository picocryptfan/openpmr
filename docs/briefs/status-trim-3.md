# status-trim-3: STATUS.md back under its limit, superseded lines moved to the archive word for word

Agent: pmr171-dev, Sonnet (a docs move). Call budget 18, hard: about 4 for reading, 10 for the moves, the last 4 for the check and report. Written 2 Dec 2026 23:29 UTC by the coordinator. Past about 150k tokens of context with work left: commit, push, write what's left at the end of the report and stop.

## Start

Worktree `/home/user/Work/pmr171-wt/status-trim-3`, branch `status-trim-3` (main only), from master 4250886. The rule, from the working guide: "each time a session rewrites Pick up here, it counts the words (`wc -w`, and Pick up here alone) and, past the file's limit, moves superseded lines to the archive word for word the same turn. A line about a job, image or check that later work replaced goes once its successor's line is written; only what is running, waiting or still owed stays." The limit is 2,500 words; `STATUS.md` is 6,002 (Pick up here 1,725). The archive is `docs/status-archive.md`. Read `STATUS.md` section by section (its headings with `grep -n '^## '`), not twice.

## What to do

1. **Move, never delete:** each superseded line goes to the end of `docs/status-archive.md` under a heading `## Moved 2 Dec 2026 (status-trim-3)`, word for word, in its original order, with its old section's name in a sub-heading. Superseded means: a job, merge, image or check that a later line in the file replaced (for example image Z's lines once image AA's line says what replaced it; each job's "merged locally" line once merge check 10's line covers it); a queue line whose work is done (check by its report in `docs/reports/` or its branch merged in `git log master`; name the proof in your report). Usage lines older than today go too.
2. **Keep, unchanged in wording:** "Session handoff" whole (it is permanent), "Waiting on me", "Decisions in force", "Parked", "Routines and reminders", every line about something running, waiting on the owner or still owed, and the "My last message" line. If a kept line names an old image or job only in passing, leave it.
3. **Pick up here:** after the moves, at most 400 words, ending with what is waiting on the owner now (image AA's OK and route, device test 1, the encryption and frequency-hopping question) and the next jobs.
4. Check that nothing was lost: every line removed from `STATUS.md` is in the archive (a short script comparing the two, its result in the report).

## Leave alone

Every other file. No code, no device. Scratch files under `$CLAUDE_JOB_DIR/tmp/st3-*`. The coordinator won't edit `STATUS.md` until you hand back.

## Checks

The words of the file and of Pick up here (`wc -w`), and the lost-lines script's result. Commit and push after item 1 and again at the end with a plain `git push`.

## Report

`docs/reports/status-trim-3.md`, at most 12 lines: words before and after (file and Pick up here), lines moved per section, queue lines moved with their proof, the lost-lines result, anything you were unsure of and kept. Branch pushed. Hand back at most 4 lines.
