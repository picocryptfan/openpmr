# store-v2-review-3: fix jobs 3 and 4 before the store's device run

Agent: pmr171-dev, Opus xhigh (the owner's settings, keys and channels; flash erases). Call budget 30, hard: 24 for the review, 6 for the report. Review only: no code changes. Never guess: what you can't check, say is not known and what would settle it. Don't start panelsim or `make check test`: the coordinator runs them.

Worktree `/home/user/Work/pmr171-wt/store-v2`, branch `store-v2` (main 9f0d8a42, fork 1d21cdae). Read `docs/reports/store-v2-review-2.md` (its findings) and `docs/reports/store-v2.md` "Fix job 3" and "Fix job 4", then the diffs: fork `git -C uhsdr diff 6146e0f5..1d21cdae`, main `git diff 49db787a..9f0d8a42 -- firmware tools/panelsim`, by file and ranges. RM0433 is at `~/Work/pmr171-docs/rm0433.pdf` (`pdftotext -f N -l M`, never the whole file).

Review hardest:
1. Reset store: only sectors 12-13 erased on every path; never in TX; never from a stray key (the confirm's keys, the 30 s timeout, a key held through the restart); a power cut between the two erases or before the restart leaves a state the next boot handles (say what it does).
2. Fix 3's "a copy no longer erases the old copy": with two valid copies after a cut, does the reader always pick the newer, and does the next copy's erase land on the older? The cost per year by RM0433's endurance figure.
3. The store mark over every store use, cleared at each boot: can a fault loop still be seen and close the store, or does clearing at boot hide it?
4. "TX off: store" and the TX Lock row reading on while no settings are loaded: every key-up path refused, and nothing written to the store from that state.
5. The batched save: a failed flush drops its pairs and the next save writes them; any path where a setting the owner changed is lost silently.
6. Test gaps: fix job 4's checks never shown failing with their behaviour out (its report's Next); say which matter.

Report `docs/reports/store-v2-review-3.md`, at most 30 lines: findings ranked by harm, each with file:line, the failure in concrete steps and the fix; a verdict (device run as is, fix first). Leave `STATUS.md`, `README.md`, `CHANGELOG.md` alone. No device, no `openocd`. Commit and push the report. Hand back at most 4 lines. Written 8 Dec 2026 by the coordinator.
