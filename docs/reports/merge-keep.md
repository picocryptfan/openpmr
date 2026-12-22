# merge-keep: approvals survive master moving (check the merge, not the branch)

Brief `~/.local/state/openpmr/briefs/merge-keep.md`, design `~/.cache/openpmr-jobs/merge-keep-design/report.md`. Branch `merge-keep` from origin/master 4ba3bc82 (nothing newer on master at the start, so no merge was needed). 19 Dec 2026, about 01:50 UTC.

## Done
- 0cfb130b, code:
  - `tools/pr-check-prep.sh N` (new): fetches master and pull/N/head, makes M = `git merge-tree --write-tree` of origin/master and the head (a conflict refuses), keeps M under `refs/openpmr/check/N`, puts a detached worktree `~/Work/pmr171-wt/check-N` at M (or moves the one there when clean and nothing runs in it), runs the submodule update, and queues `check-N` once. `OPENPMR_WT` and `OPENPMR_MCQ_QUEUE` override the folders (the tests use them).
  - `tools/merge-check.sh`: for a two-parent HEAD the record gets `base` and `head` lines (HEAD^1, HEAD^2). What it runs and refuses is unchanged.
  - `tools/check-record.sh`: `rec_write` writes those lines when `REC_BASE` and `REC_HEAD` are set (both, 40-hex, or it fails); `rec_by_head KIND COMMIT...` lists records whose head line names one of the commits.
  - `tools/pr-merge.sh`: the "head contains origin/master" refusal is gone. The checked tree is M's tree, worked out from the current master. It reads `mergeable` (CONFLICTING refuses), and a failed local merge refuses. GitHub's `refs/pull/N/merge` is fetched as a cross-check: when its parents are exactly (master, head) its tree must equal M's, otherwise it is noted as stale. Changed paths for CODEOWNERS are the union of master..M and merge-base..head; modes come from M. The public-tree check runs on a local commit of M (the head itself when the trees match). Earlier records: the old first-parent tree walk, plus records whose `head` line is the head or a first-parent ancestor, each against M with `docs_delta`; the newest counts and a FAIL wins a tie. After the merge it also says whether the first parent is the master it checked.
  - Every refusal that was there before is still there: open, not a draft, based on master, review decision, the code owner's approval of the head commit, the record or public-tree check, a FAIL on the tree itself, the head moving, master moving before the merge, the tree check after the merge. `gh pr merge --match-head-commit` was already used.
- 3f780ce4, tests:
  - `tools/test-pr-merge.sh`: 15 new checks. The prep script: makes the worktree, ref and queue entry; run twice queues once; refuses a worktree with changes; refuses a conflict. pr-merge: refuses a local conflict and gh's CONFLICTING; refuses a fresh test merge whose tree differs; notes a stale one and merges; keeps a check of master merged with the head over a docs-only move of master (head-line record, public-tree check, merged tree equals M); refuses an owned path on the head side with no approval, then merges once the head is approved although it lacks master; needs no approval for an owned path that only master changed; refuses after a code move of master; lets a newer FAIL through a head line win; refuses a FAIL of M itself. The fake gh serves `mergeable`, a helper writes `refs/pull/N/merge`, and the submodules are set to `update = none` in the test clone so the prep doesn't fetch them from GitHub.
  - One existing case changed: "head without master merged" used to expect the old refusal ("doesn't contain origin/master"). It now expects "no passing merge-check" for a record of the head's own tree only (design case b). This changes what the case expects, as the brief asks; it removes no check.
  - `tools/test-merge-check.sh`: a one-parent HEAD writes no base/head line; a two-parent HEAD writes `base`/`head` between tree and result.
- 635b8f4c, docs: `docs/working.md`, Pull requests and merges (steps 1 to 3 and the check-records bullet; the two cases still open are named).

## Tests (on 3f780ce4; later commits are docs only)
- `tools/test-pr-merge.sh`: 76 passed, 0 failed. The first run had 75 passed and 1 failed. The failing case was a mistake in the test's set-up: the check worktree was older than a code merge made in between, so pr-merge was right to refuse. The fix re-runs prep before the record is written.
- `tools/test-merge-check.sh`: 18 of 18 ok. Run with the scripts of 4ba3bc82, the new "two-parent HEAD records base and head" case fails (17 of 18), as expected.
- The new pr-merge cases were not run against the old `pr-merge.sh`. The refusal it had for a head without master is removed in 0cfb130b's diff.
- A merge check by someone else was running when the pr-merge test started. That test isn't on the brief's list of heavy runs. No full host suite was run, and no build.

## Not done or not known
- Not run for real: no `pr-check-prep.sh` on a real pull request, no queued check, no `pr-merge.sh`. The coordinator's first real use is also the first test that the queue runner takes a detached `check-N` worktree and that `merge-check.sh` passes there. Its "files changed or untracked at start" and "head moved" lines read HEAD, which is detached: that should be fine, but it hasn't been checked.
- Whether GitHub's reviewDecision changes when master moves is not known (design, Aram's side).
- Still open, as before: master moving between the last fetch and GitHub's merge is caught only after the merge, and merges made outside `pr-merge.sh` aren't caught at all.

## Docs made out of date (not changed: the brief names only working.md)
- `CONTRIBUTING.md` l.8 and l.22, and `.github/pull_request_template.md` ("Up to date with master by merging it in"): merging master in is still allowed, just no longer needed.
- `docs/working.md` l.38 ("GitHub enforces nothing yet") was already out of date; #141 updates it.

## Next
- Coordinator: an Opus xhigh review, then one merge check of this branch through the queue, then a first real use on one of #119, #118, #134 or #107.

## Fix round: Aram's review and review-156 (fix-156)

Each item with its commit and the test that failed on e9becec3 (the new tests run against the old scripts: 79 passed, 8 failed).
1. Aram's point 2, a code-owned path changed on both sides: 1f1176c0. Refuses unless the head contains master when a CODEOWNERS path (master's file) is in both diff(merge-base, master) and diff(merge-base, head). Failed before: "a code-owned file changed on both sides merged". Also tested: the same file merges once the head contains master and is approved.
2. Review M1, a stale test merge: 3de1f290. When the head lacks master, GitHub's refs/pull/N/merge must be of this master and the head, with M's tree. While it is stale or missing it asks `gh pr view N --json mergeable` again, up to 18 reads 10 s apart (`OPENPMR_TM_TRIES`, `OPENPMR_TM_STEP`), then refuses; CONFLICTING refuses at once. A head that contains master keeps the test merge as a cross-check only. Failed before: "a test merge that stays stale merged". The owner is asked to confirm this choice (brief). Not known: how long GitHub takes to rebuild a test merge after the question; nothing here was run against GitHub.
3. Review M2, the path diff fails closed: ca36727b. Each list goes to a file with `|| die`; an empty list refuses. Failed before: "a failed path diff merged" (a git wrapper fails `diff -z --name-only`).
4. Review L4: 38a6bb80. merge-check.sh writes base and head lines only when HEAD is named by a refs/openpmr/check/* ref (pr-check-prep.sh's). pr-merge.sh offers a head-line record only when the head line is one of the head's own first-parent commits not on master, and the base line is on master. Failed before: "a merge no check ref names writes no base or head line" (test-merge-check), "a record whose head line is master's commit below the branch point merged" (test-pr-merge).
5. Review L5: 4bf0b649, tests of paths that worked but were untested, so they pass on e9becec3 too: GitHub's merge of another tree caught after the merge (fake `gh` takes gm-N), master moved to a commit of the same tree, each half of the changed-path union (an owned path changed as master did; an owned path only master's rename brings in). The fake `gh` now rebuilds the test merge on each `pr view`, as GitHub does when asked for mergeable, with stale-N and tm-N to hold it stale or give it another tree.

Tests on 4bf0b649, each with its own temp dir: test-pr-merge.sh 87 passed, 0 failed; test-merge-check.sh 20 of 20 ok (19 of 20 with the scripts of e9becec3). No build, no full host suite, nothing queued.

Not done (the brief leaves them out): CONTRIBUTING.md and the template (Aram's point 1, both maintainers decide), wt-clean.sh and check-N clean-up (M3), mcq.lock in pr-check-prep.sh (the review's item 5; the brief's L5 is the review's item 6, tests). The queue's merge check still doesn't run test-pr-merge.sh or test-merge-check.sh: run both by hand on the merge result. Not tested: the queue runner on a detached check-N.
Docs out of date, not changed: docs/working.md line 38 ("GitHub enforces nothing yet"; ruleset 29605225 is active), and its text on records should name the base-line and own-commit rules and the test-merge wait.

Next: the coordinator reviews and queues the merge check; the owner confirms item 2's choice.

## Fix round 2: case 31 (fix-156-2)

- Cause: a test set-up mistake, not pr-merge.sh or the fake `gh`. cf6f436e added a `#` comment in the middle of case 31's set-up line, so `pr 31 ...; rec_write ...` became part of the comment: no pr-31.json, hence "gh pr view 31 failed". 9283b06a kept it. Fix c0a8a3bd: the comment on its own line, the commands back in force.
- The head's parent keeps its date 7 s after now, so it is never m31 itself: merge-base..head then holds the owned file and master..M does not, which is what the case's name says it tests. Refused as expected ("no code owner other than the author").
- Tests, each run with its own temp dir: test-pr-merge.sh 87 passed, 0 failed, twice; test-merge-check.sh 20 of 20 ok, twice. The first pr-merge run started just before c0a8a3bd was committed, on the same tree (the commit changed no file after). test-merge-check.sh has no `MC_TEST_DIR`: it takes `mktemp` under `TMPDIR`, given a folder of this job's.
- Next: the coordinator reviews and queues the merge check.

## Fix round 3: CONTRIBUTING and the template (fix-156-3)

- da43e642 merges `origin/master` in (4 commits, no conflicts; #159 among them).
- 9131e915: `CONTRIBUTING.md` step 3 now says the checks run once on the merge of `master` and the head (`tools/pr-check-prep.sh`), that merging `master` in is needed only when `tools/pr-merge.sh` refuses (no clean merge, or a code-owned path both the head and `master` changed since their merge base), what it needs (a passing record for that tree, a code owner's approval of the head commit itself), and that after such a merge the new head needs a new approval. Step 4 and the Checks section's merge-check line say the same. `.github/pull_request_template.md`: the Checks comment and the "Before merging" box. `docs/working.md` step 1: names the both-changed guard beside the conflict.
- Left as they are: the `tools/*.sh` messages "merge master into the branch and push" (pr-merge.sh, pr-check-prep.sh): each is a refusal, the one case the new rule still asks for that merge. `tools/merge-check.sh` l.2: describes both worktrees it accepts, still true. `docs/maintainers/aramder.md` l.17 ("bring it up to date with `master` first"): a maintainer's own file, about a hand-reviewed docs merge without `pr-merge.sh`'s check; its owner decides whether it changes.
- No test runs: docs only, no tool message changed.
- Next: the coordinator reviews and queues the merge check; Aram re-reviews #156.
