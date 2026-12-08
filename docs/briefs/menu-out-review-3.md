# menu-out-review-3: fix-6's TX power change and fix-7's flag rows

Agent: pmr171-dev, Opus xhigh (TX power). Call budget 30, hard: 24 for the review, 6 for the report. Review only: no code changes. No device. Never guess: what you can't check, say is not known and what would settle it.

Worktree `/home/user/Work/pmr171-wt/menu-out`, branch `menu-out` (main d9cc7edc, fork e93ef829; review fork b79413a6..e93ef829 and main f3f9732c..d9cc7edc). Read `docs/reports/menu-out-review-2.md` findings 1-2 and `docs/reports/menu-out.md` "Fix 6" and "Fix 7", then the diffs.

Review hardest:
1. The skipped out-of-band cut on the PMR-171: every path that sets TX power (key-up, tune, CW, digital modes, the beacon, a band or frequency change during TX, the link) now gets a level no higher than calibration allows, in every region and TX range; the factor between bands (the lower neighbour) and outside every band of the set (below the lowest, above the highest, VHF/UHF); a missing or zero calibration still refuses or holds TX as before. Our TX policy and the SWR trip still run first on each path.
2. Fix-7's 11 rows: each changes only its own bit; TX-flagged rows refused during TX; defaults match a fresh store's; the 9 NOT_READ reasons true in the ELF (spot-check three by the line table); the touch mirror bits on NOT_READ (read only to set up a touch panel this board lacks): right, or a list of their own?
3. The rows check's per-bit change and the menuwalk buffer (256 to 320): no check weakened.

Report `docs/reports/menu-out-review-3.md`, at most 25 lines: findings ranked by harm with file:line, the failure in steps and the fix; a verdict (merge, or fix first). Leave `STATUS.md`, `README.md`, `CHANGELOG.md` alone. Commit and push the report. Hand back at most 4 lines. Written 8 Dec 2026 by the coordinator.
