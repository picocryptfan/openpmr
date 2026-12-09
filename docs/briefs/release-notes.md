# release-notes: draft the public text for 1.0-beta1-test.9

Agent: pmr171-dev, Sonnet (docs). Call budget 40, hard: 10 for reading, 22 for writing, 8 for checks and the report. Never guess (a hard rule since 8 Dec 2026): every claim in the text comes from `CHANGELOG.md`, `git log`, the reports or `STATUS.md`; what isn't recorded isn't claimed. Written 9 Dec 2026 by the coordinator, after 10:39 UTC.

## Why
The owner, 8 Dec 2026: "today we need a release with everything we have done so far in it including working tx. With github updated with features. A description for what this update fixes and brings in. And a small Facebook post stating the same. Always include the simplex and github links at the bottom of the Facebook group. Also include this group link.https://www.facebook.com/share/g/1AQC6XLp1Q/". The last published release is `v1.0-beta1-test.6`; `CHANGELOG.md` has unpublished sections for test.7 and test.8. TX is not working yet (no RF at the PA: `STATUS.md`, the 9 Dec self-test entry); the release waits on it, so every TX line is a marked placeholder.

## Start
Worktree `/home/user/Work/pmr171-wt/release-notes`, branch `release-notes` (main only; leave `uhsdr/` alone). Read first, whole: `~/claude-guides/claude-style-guide/STYLE.md` (the rules for anything public). Then by search and ranges: `docs/release-checklist.md` § 8, `CHANGELOG.md` test.6 to test.8, `README.md`, `docs/public/facebook-post.md`, and `git log --oneline v1.0-beta1-test.6..master` (merges and their report names; read a report's first lines only where the log isn't enough).

## What to write
1. `CHANGELOG.md`: a `1.0-beta1-test.9 - (date when published)` section on top, for what landed after test.8's section (merged on master), in the file's own style. Leave test.7 and test.8 as they are.
2. `docs/public/release-notes-test9.md` (new): the GitHub release text, everything since test.6 in one place: what it brings in, what it fixes, what works, what doesn't, what isn't tested, known bugs, how to install and go back to stock (as the README says it). Include the power steps 1-25 with the watt limit as the safeguard, the GPS compass, and the rest the changelog records. TX: one line `[TX: filled in after the key-up test]`.
3. `README.md`: what works, what doesn't, what isn't tested, known bugs, brought up to date the same way, TX lines as placeholders as above.
4. `docs/public/facebook-post.md`: a short post (about 120-180 words) saying the same, with, at the bottom, these three links exactly: SimpleX https://smp9.simplex.im/c#Ixki4hzee9br677QHpBZWGd1RBneFeV3H1YMBsyfN50 , GitHub https://github.com/picocryptfan/openpmr , the Facebook group https://www.facebook.com/share/g/1AQC6XLp1Q/ . Keep the file's earlier posts below if it holds them.

Name: OpenPMR. Canadian spelling, plain words, no hype, no legal commentary, no personal details, no unit calibration values. Nothing is published: no tag, no release, no push to master.

## Leave alone
Code, `STATUS.md`, `uhsdr/`, `vendor/`, `swd/`. No device, no builds. Scratch under `$CLAUDE_JOB_DIR/tmp/rn-*`.

## Checks
Every link in the new text resolves to a file in the repository or one of the three URLs above (check the repository paths with `ls`). Commit each item and push the branch. Report `docs/reports/release-notes.md`, at most 15 lines: the files, the placeholders left, anything the records didn't say. Hand back at most 4 lines.
