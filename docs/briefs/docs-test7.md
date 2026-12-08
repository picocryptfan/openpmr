# docs-test7: the public pages for test.7 (checklist 8.0), held until the TX tests

Agent: pmr171-dev, Sonnet. Call budget 30, hard: 10 for reading, 14 for the edits, 6 for the checks and the report. Written 7 Dec 2026 23:38 UTC by the coordinator. Past about 150k tokens of context: commit, push, stop.

Worktree `/home/user/Work/pmr171-wt/docs-test7`, branch `docs-test7` (main f0e7d73a). This branch merges after the owner's TX tests, so write what's true now and mark each TX sentence the tests decide with `<!-- TX -->` at its line end, for the coordinator to settle.

Read `~/claude-guides/claude-style-guide/STYLE.md` in full first (public writing), then `CHANGELOG.md`'s test.7 entry, `docs/release-checklist.md` 8.0, and by grep the sections of `README.md`, `docs/public/facebook-post.md` and `docs/tester-guide.md` that name test.6 or say what works.

1. `README.md`: test.7 as the latest; what works, what doesn't, what isn't tested, known bugs, from the changelog and the job reports in `docs/reports/` (tx-enable, tx-enable-2, tx-enable-3, smeter-fix, ui-fixes, dsp-fix, app-about, app-gps, legacy-guard, legacy-keys). The old S-meter drawn over other screens is fixed; the S-meter now uses the radio's calibration, not yet checked against a known signal. Nothing claimed that a report doesn't show.
2. `docs/public/facebook-post.md`: the post for test.7 in the owner's voice as it stands (keep its first line's hold note and its structure); the TX paragraph marked as above.
3. `docs/tester-guide.md`: what testers should know for test.7: TX Lock on in a fresh install, the first key-up steps (lowest TX and tune power, TX timer on, PTT first, how to end the `.` carrier), the radio's own tuner off in this build, FT8's MENU calls CQ.
Plain words, Canadian spelling, no hype, no legal commentary, no personal details. Commit each file separately, push the branch. Report `docs/reports/docs-test7.md`, at most 12 lines: each file and what changed, the marked lines. Hand back at most 3 lines.
