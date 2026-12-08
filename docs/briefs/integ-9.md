# integ-9: merge tuner-switch (with settings-g89), owner-asks, scope-out and js8-first (with js8-words)

Agent: pmr171-dev, Opus high (merges in TX-side and settings code). Call budget 45, hard: 30 for the merges and their conflicts, 15 for the build and the report. Never guess (a hard rule since 8 Dec 2026): what you can't check, say is not known and what would settle it. Past about 150k tokens of context with work left: commit, push, write what's left at the end of the report and stop.

Worktree `/home/user/Work/pmr171-wt/integ-9`, branch `integ-9` in both repositories (main c9cd5415 = master, fork 40e15d1b = pmr171). Merge, with merge commits (never squash or rebase), in this order:
- main: `origin/tuner-switch` (13e8f2f5; it holds settings-g89), `origin/owner-asks` (2bc06fd9), `origin/scope-out` (33cb3638), `origin/js8-first` (26c1bde0; it holds js8-words).
- fork: `origin/tuner-switch` (9cad5af3), `origin/owner-asks` (10ddf54c), `origin/scope-out` (fcea41bf). js8-first has no fork change.

Conflicts: keep both sides' behaviour (scene lists unioned, both Makefile blocks, both settings rows; the Settings › System order owner-asks set: the firmware update row first, Model check 671 after it). Read each branch's report (`docs/reports/<branch>.md`, by search) only where a conflict needs it. Say each conflict and how you resolved it. Fix code only where the merge itself breaks it, and say so.

Checks, yours: `tools/build-uhsdr.sh firmware-pmr171` on the merged pair (rc 0, warnings at most 36, layout ok, bank 1 free stated: the floor is 65,536 B; if it is under, stop and say so, without cutting anything), and the host tests of any file a conflict touched (say which). The whole panelsim and `make check test` are run by the coordinator in the merge check: don't start them.

Other jobs run beside you: `store-v2`, `nor-flash`, `hw-unknowns`. Don't merge them. No device, no `openocd`. Leave `STATUS.md`, `README.md`, `CHANGELOG.md` alone (a conflict there: take master's). Scratch under `$CLAUDE_JOB_DIR/tmp/i9-*`. Every run through `tools/capped.sh`. Push `integ-9` in both repositories, never master or pmr171. Report `docs/reports/integ-9.md`, at most 15 lines: the merges with their hashes, each conflict, the build result and bank 1 free. Hand back at most 4 lines. Written 8 Dec 2026 by the coordinator.
