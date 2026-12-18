# changeover-2: the review's fixes to PR #7 (issue #3)

Agent: pmr171-dev, Opus high (the merge gate and the TX protection guard). Call budget 60, hard: 10 for reading, 35 for the fixes and their tests, 15 for checks, the commits and the report. Never guess (a hard rule since 8 Dec 2026). No device. Written 15 Dec 2026 by the coordinator.

## Why
An independent review of PR #7 at c24b62ba found 7 must-fix and 9 suggestions: `/home/user/.claude/jobs/8d7d82b5/tmp/pr7-review.md` (read it in full first). The coordinator's calls on it are below; do exactly these.

## Start
Worktree `/home/user/Work/pmr171-wt/chore-3-changeover` (branch `chore-3-changeover`). Read `docs/reports/changeover.md`, then each file a fix names.

## Do
1. Must-fix 2: `tools/pr-merge.sh` takes an approval only when, for a change on a CODEOWNERS path, a code owner other than the author has, as their latest review, APPROVED with `commit_id` equal to the head sha (`gh api repos/{owner}/{repo}/pulls/N/reviews`). Tests: a stale approval, the author's own approval, CLAUDE.md (docs but code-owned) with no approval, the null-to-NONE mapping (make the fake `gh` honour `--json`/`--jq` or test that mapping another way).
2. Must-fix 3: CODEOWNERS adds `tools/build-uhsdr.sh`, `tools/capped.sh`, `firmware/Makefile`, `tools/warnings-baseline`, `tools/layout-negtest/` in the checks' section.
3. Must-fix 4: the txtick guard pins the text of every block header enclosing the `Pmr171TxProtect_Tick` call in `UiDriver_TaskHandler_MainTasks` and fails on any change; tests for `if (0)` around the call and for a changed enclosing condition.
4. Must-fix 5 and 6, word for word: "No legal commentary in docs, briefs or replies: using them is the operator's call (the user, 27 Nov 2026)" (with its sentence as the old CLAUDE.md had it) back into `CLAUDE.md`; "started only through `tools/build-uhsdr.sh`" into `CLAUDE.md` beside the sectors rule (picocryptfan.md keeps "one heavy build at a time (the machine is shared)"). `CLAUDE.md`'s pointer to `docs/project-rules.md` names when to read it: plans, briefs and feature ideas (the purpose), stock and tuner work, unknown hardware, each new version. `CLAUDE.md` stays under 600 words; if it can't, say by how much.
5. Must-fix 7: no change (the line is the owner's own words, public since 6 Dec; the coordinator raises it with the owner).
6. Must-fix 1: not in code. `docs/working.md` and the report say plainly that until the ruleset is on, only `pr-merge.sh` holds the code-owner rule and GitHub's button holds nothing; the ruleset is the owner's step after #1 and #7 merge.
7. Suggestions: 1 (CONTRIBUTING.md:5 and :76 brought up to date with this pull request, the smallest change, listed in the report for Aram), 2 (doc-pr.sh checks the changed files before it pushes: text only, a size cap, key and stock-material patterns, the 100644 mode), 3, 4, 5, 6, 7, 8 as the review says; 9's first four items, and the hard-coded home paths in `tools/wt-new.sh`, `tools/swd/run.py` and `tools/calib/check.py` the same way the changeover did the others. Not 9's branch-name item.
8. Checks: every test you touched, `tools/test-pr-merge.sh`, the txtick tests, `tools/job-checks.sh` (builds none), `tools/public-tree-check.sh`. The coordinator reruns the merge check. Push; the pull request stays a draft.

## Leave alone
The firmware and `uhsdr/` code, `STATUS.md`, `docs/maintainers/aramder.md`, `vendor/`, `swd/`. Never run a script of the main checkout. Don't start a build while `build/merge-check.txt` lacks its DONE line. Scratch under `$CLAUDE_JOB_DIR/tmp/chg2-*`.

## Report
Add a "Review fixes" part to `docs/reports/changeover.md` (the file at most 80 lines): each item done and how, tests and checks. Commit identity trashphyer <trashphyer@pm.me>; plain one-line commit messages, no trailers; rules files in commits of their own; commit and push after each item. No process of yours left running. Hand back at most 3 lines, naming every check not run.
