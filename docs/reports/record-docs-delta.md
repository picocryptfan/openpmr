# Report: record-docs-delta (16 Dec 2026)

Brief: `record-docs-delta` (a passed merge check stands across a docs-only change). Branch `record-docs-delta`.

## What changed
- `tools/check-record.sh`: `docs_delta A B`, 0 when trees A and B differ, and only in docs-only paths (`docs_only`) that are plain files of mode 100644, or absent, on both sides; it prints the paths. A mode change either way, a symlink, a submodule or any other path makes it 1. Commit 085533b0.
- `tools/pr-merge.sh`: when the head's tree has no merge-check record at all, it walks the head's first-parent ancestors (at most 300), skipping trees equal to the head's, and stops at the first whose tree is not a docs-only delta from the head's. Of the merge-check records of those trees, the newest by its `time` line counts, and a FAIL wins a tie. A pass stands for the head: the script prints the earlier tree and the paths that differ, then the record's commit, tree, time and where; the final line says "merge-check of earlier tree X, docs-only delta". A FAIL dies with "is a FAIL". Commit 085533b0.
- Everything else as before: head contains origin/master, CODEOWNERS approval of the head itself, the docs-only path's public-tree check, and the merge commit's tree is still compared with the head's own tree. A record on the head's own tree, pass or FAIL, decides alone: the walk runs only when there is none.
- `docs/working.md`, Pull requests and merges: step 3 and the check-records line describe the rule; the pre-push guard line says why it keeps the strict rule. Commit c053a73a.

## Why it can't use an unrelated branch's record
Only trees of commits in the head's own first-parent history are looked up, and the walk ends at the first non-docs difference. A record whose tree is on another branch only is never read. A tree id names its content, so the only way another branch's record applies is when the tree is the very same files, which the old rule already accepted.

## Choices I made
- First-parent only: merging `master` into a checked branch makes a merge commit whose first parent is the checked tip, so the motivating case is one step back. Second parents (master's side) are not walked.
- Stop at the first non-docs difference rather than skip past it: a later revert could make an older tree match again, but that record would then stand across a code change and back; stopping is the stricter reading of the brief.
- Newest record counts, FAIL wins a tie (record times are to the second): so a rerun that passes on a docs-equivalent tree after a FAIL is honoured, but no pass outranks a FAIL of the same second.
- Cap of 300 ancestors bounds the cost (one `git diff-tree` each); past it, no earlier record is found and the script asks for a check as before.

## merge-push-guard.sh
Not changed. It runs only as the pre-push hook on a direct push of `master`, the emergency bypass; pull requests merge on GitHub, which never runs it, so `pr-merge.sh`'s new allowance never meets the guard. Keeping it strict costs nothing on the normal path.

## Tests
`tools/test-pr-merge.sh`, 9 new cases: the motivating case (master moved by a docs-only merge, merged into a checked branch) merges, naming the earlier tree, the path and the record's tree; a non-docs delta refuses; docs on top of an unchecked code change refuses; a FAIL on the head's tree with an earlier pass refuses; a docs delta of mode 100755 and of a symlink refuse; a docs file's mode change 100755 to 100644 refuses; a newer FAIL of an earlier tree over an older pass refuses; a docs-only twin's passing record from an unrelated branch isn't used.
- Before the change (new tests against the old scripts): 51 passed, 2 failed (the motivating case and the newer-FAIL message).
- On c053a73a: pr-merge tests 53 passed, 0 failed. No other suite run (brief: only these).

## Round 2: Aram's review (17 Dec 2026)
Merged `origin/master` first (71 commits, no conflicts): 2685cb1e. Tests in 1242baa0 and e7f16bae, fix in 5f5da986.
1. Submodule move hidden by `ignore = all`: `docs_delta`'s `git diff-tree` and the docs-only loop's `git diff` now pass `--ignore-submodules=none`. Tests: `docs_delta` on a gitlink move plus a report, a pull request with that delta from a checked tree, and a docs-only pull request with a gitlink move, each with `ignore = all` in `.gitmodules`.
2. Files added after the checked tree: of the two fixes offered, the safer one. When an earlier tree's record stands, `pr-merge.sh` runs the public-tree check on the head (recorded as docs-check for the head's tree) and refuses on a FAIL. `docs_only` is unchanged. Test: a `.github/ISSUE_TEMPLATE/key.pem` added after a passed check refuses; the motivating case now also needs the check's pass line.
3. Follow-up: a merge-check record met in the walk with no well-formed `time` line (`YYYY-MM-DDTHH:MM:SSZ`) or no `result pass`/`result FAIL...` line refuses. Tests: time line removed, time cut off, result line removed.
- On e7f16bae (new tests, old scripts): 51 passed, 9 failed; the first six are the new and strengthened cases, the rest follow from the old script merging them (master moved).
- On 5f5da986: pr-merge tests 60 passed, 0 failed. No other suite run.
- Cost: a docs-only delta now runs the public-tree check where it ran none (not timed here; the test file gives about a minute for two such runs).

## Next
Coordinator: review (it changes a merge gate) and merge.
