# store-v2-review-2: review fixes 1 and 4 of store-v2-fix

Agent: pmr171-dev, Opus xhigh (the owner's settings, keys and channels; TX off when the store closes). Call budget 30. Review only: no code changes. No runs of your own: the coordinator's panelsim run is going in this worktree (`/home/user/.claude/jobs/8d7d82b5/tmp/sv-ps`); the build, test_flash_store 44/44 and the full host tests passed on main 4f3abd6b / fork 6146e0f5. Never guess (a hard rule since 8 Dec 2026): what you can't check, say is not known and what would settle it.

Worktree `/home/user/Work/pmr171-wt/store-v2`, branch `store-v2` (main 2b95ed6f, fork 6146e0f5). Read `docs/reports/store-v2-review.md` findings 1 and 4 and the "Fix job" section of `docs/reports/store-v2.md`, then the code of the two fixes (`git log -p` on the fix commits, by file) and their tests.

1. Fix 1 went further than the review asked: the store closes only when faults hit inside its own boot code, and when it closes TX is off. Is "inside its own boot code" decided soundly (what marks it, what a fault elsewhere does, whether a fault loop can still brick saves or keep TX off for good), and does the user see why TX is off and how it clears?
2. Fix 4 adds an erase at the migration and at each boot's first copy. Over years of daily power cycles, what does it cost in erase cycles against RM0433's endurance (`~/Work/pmr171-docs/rm0433.pdf`, read sections with `pdftotext -f N -l M`)? Is there a cheaper way with the same safety?
3. Anything else in fixes 2, 3, 5 and 6 you see on the way.

Report `docs/reports/store-v2-review-2.md`, at most 25 lines: findings with file:line, the failure in steps, the fix; verdict (ready for the device run, or fix first). Commit and push it. Leave `STATUS.md` alone. Hand back at most 4 lines. Written 8 Dec 2026 by the coordinator.
