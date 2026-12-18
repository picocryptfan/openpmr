# Brief: update-35 (queued 16 Dec 2026; start once PR #38 is merged)
Model Opus, effort high. Budget about 15 calls. Worktree `~/Work/pmr171-wt/tuner-app`, branch `tuner-app` (draft PR #35, approved by the co-maintainer before this update).

## Goal
The co-maintainer (aramder) warned (group, 16 Dec 07:31 UTC) that git won't flag this: #38 adds tune end reason 17 (TUN_RES_BYPASS_OK, "Bypass within limit"), which #35's app doesn't know, so the app can keep showing Failed after a good tune. `git merge origin/master` (with #38 in it), then make #35 work with it, with the smallest change.

## Done means
The touched tests pass on the merge (name them in the PR comment), pushed, a short PR comment with commit ids saying what changed because of #38. Leave it a draft.

## Rules for this job
Work only in your worktree. Commit identity `trashphyer <trashphyer@pm.me>` (set). Plain one-line messages, no trailers. Push after each commit. Never run the full host suite (the merge-check queue does); leave nothing running or waiting on the build lock; other jobs' builds may hold the lock: wait, never stop them. No radio. Never guess. Reply in at most 10 lines.
