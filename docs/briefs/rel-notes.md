# rel-notes: the public text for test.9: changelog, GitHub release description, README, Facebook post

Agent: pmr171-dev, Sonnet medium (docs). Call budget 45, hard: 10 for reading, 28 for items 1-4, 7 for the check and the report. Never guess (a hard rule since 8 Dec 2026): every line comes from a commit, a report or a test result you opened; what you can't settle, leave out and name in the report. Written 8 Dec 2026 15:20 UTC by the coordinator.

## Why

The owner, 8 Dec 2026: "today we need a release with everything we have done so far in it including working tx. With github updated with features. A description for what this update fixes and brings in. And a small Facebook post stating the same. Always include the simplex and github links at the bottom of the Facebook group. Also include this group link." The last build published on GitHub is test.6 (7 Dec 02:57 UTC); test.7 and test.8 were built, never published. The next is `1.0-beta1-test.9`, a pre-release like test.5 and test.6.

## Start

Worktree `/home/user/Work/pmr171-wt/rel-notes`, branch `rel-notes` (main 1dddeb56). First read `~/claude-guides/claude-style-guide/STYLE.md` in full (public writing). Then by search and ranges: `CHANGELOG.md` (the test.7 and test.8 entries), `README.md` (§ What works on the radio, § Built, not yet checked on the radio, § In the works, § Known bugs), `docs/public/facebook-post.md`, `docs/release-checklist.md` 8.0. What came in after test.8 (main 560f1bde, fork 811c603f): `git log --merges --format='%h %s' 560f1bde..master` and `git -C uhsdr log --merges --format='%h %s' 811c603f..origin/pmr171`, each merge's report in `docs/reports/` (its Done lines only). Still to merge, read from their branches with `git show origin/<branch>:docs/reports/<branch>.md`: `battery-colour`, `tx-indicator`, `dev-folder` (a public `development/` folder: the hidden-settings list and the hardware dump tool).

## What to do

1. `CHANGELOG.md`: a `1.0-beta1-test.9` entry above test.8, same form: what changed since test.8, one plain line each, the user's view, no commit hashes.
2. `docs/public/release-notes-test.9.md`: the GitHub release description for someone who last tried test.6: what it brings and what it fixes since test.6 (test.7, test.8 and test.9 together, grouped: new, fixed, changed), how to install (point to README § Installing), what isn't tested, the known bugs (from README), and the source archives line as test.6's release had it (`gh release view v1.0-beta1-test.6 --json body -q .body` shows its form). At most 60 lines.
3. `docs/public/facebook-post.md`: the post for test.9, short (at most about 15 lines of body): what the update brings and fixes, the headline items only, then the three links at the bottom exactly as 8.0 says: the SimpleX group, the GitHub repository, the Facebook group. Keep the file's first line form (a note on its state) and the `---` divider.
4. `README.md` § Status through § Known bugs: brought up to test.9 from the same sources; nothing else in README.

Transmit: no build has switched TX yet (`docs/reports/ptt-trace.md`); a TX job and the owner's key-up tests come after you. Wherever transmit goes in items 1-4, write the line as `TX-PENDING: <what it will say if the tests pass>` on a line of its own, so the coordinator settles each one after the tests; nowhere else a placeholder. Public text: no personal details, no home-folder paths, no calibration values, nothing from `vendor/`, `swd/` or `~/Work/pmr171-re`, no legal commentary, Canadian spelling, the owner's voice as the existing post and README have it.

## Leave alone

`STATUS.md`, all code, the fork, other jobs' worktrees. No device. Scratch under `$CLAUDE_JOB_DIR/tmp/rn-*`.

## Check and report

`grep -c TX-PENDING` on each file (say the counts). Commit after each item (plain one-line messages, no trailers) and push each. Report `docs/reports/rel-notes.md`, at most 15 lines: what each file now holds, each TX-PENDING line's place, what you left out and why, Next. Hand back at most 4 lines.
