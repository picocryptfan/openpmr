# Brief: update-34 (queued 16 Dec 2026; start once PR #30 is merged)
Model Opus, effort high. Budget about 15 calls. Worktree `~/Work/pmr171-wt/tx-rows`, branch `tx-rows` (draft PR #34, approved by the co-maintainer before this update).

## Goal
The co-maintainer (aramder) warned (group, 16 Dec 07:31 UTC) that git won't flag this: with #30 merged, 23 of #34's 30 tx-row tests fail, because #30 changes the last key-up record (now 15 words, magic TXL2, with raw counts; `run.py diag` still reads TXL1). `git merge origin/master` (with #30 in it), then make #34 work with it, with the smallest change.

## Done means
The touched tests pass on the merge (name them in the PR comment), pushed, a short PR comment with commit ids saying what changed because of #30. Leave it a draft.

## Rules for this job
Work only in your worktree. Commit identity `trashphyer <trashphyer@pm.me>` (set). Plain one-line messages, no trailers. Push after each commit. Never run the full host suite (the merge-check queue does); leave nothing running or waiting on the build lock; other jobs' builds may hold the lock: wait, never stop them. No radio. Never guess. Reply in at most 10 lines.
