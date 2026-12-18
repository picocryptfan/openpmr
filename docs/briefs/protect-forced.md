# Brief: protect-forced (queued 16 Dec 2026; start once PR #48 is merged)
Model Opus, effort high. Budget about 35 calls. New branch `protect-forced` from `origin/master` with #48 in it: `tools/wt-new.sh protect-forced origin/master`.

## Goal
`docs/reports/tx-plan.md` §3 F: a test-only build that forces the PA at 71 °C (and #48's user temperature limit), the supply at 5.50 V and 18.01 V, and an unset model, so each refusal shows on a press that never switches to TX (tx-protect device row 1). It must never key: the forced values only make the refusal paths run. Read tx-plan §3 F, `firmware/txprotect/`, and how `firmware-pmr171-tunerrelays` adds a build target in `tools/build-uhsdr.sh` and the Makefile.

## Done means
The build target, a host test per forced value that shows the refusal and its message with no TX switch, the touched test binaries passing, `tools/build-uhsdr.sh` for the new target and `firmware-pmr171` once (the normal image must not change but for its stamp: show it), tx-plan's device row written for the runner, a draft PR. Whether the press needs the owner there is the owner's call: say so in the PR. Report `docs/reports/protect-forced.md`, at most 80 lines.

## Rules for this job
Work only in your worktree. Commit identity `trashphyer <trashphyer@pm.me>` (set). Plain one-line messages, no trailers. Push after each commit. Never run the full host suite (the merge-check queue does); leave nothing running or waiting on the build lock; other jobs' builds may hold the lock: wait, never stop them. No radio, no key-up. Never guess. Reply in at most 15 lines.
