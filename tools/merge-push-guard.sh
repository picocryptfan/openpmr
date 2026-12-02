#!/usr/bin/env bash
# pre-push guard: refuse pushing master (main) or pmr171 (fork) when the push
# carries a merge commit that the last finished merge check did not include.
# Installed as .git/hooks/pre-push in both repositories (docs/working.md).
# It checks that a check ran to DONE on the merge, not that it passed: the
# coordinator still reads the result before pushing.
side=${1:?main or fork}; shift
# The hooks live in each repository's common git dir, so worktrees share them:
# paths come from this script's own place in the main tree, never the worktree.
log=$(cd "$(dirname "$0")/.." && pwd)/build/merge-check.txt
if [ "$side" = main ]; then branch=refs/heads/master; else branch=refs/heads/pmr171; fi
zero=0000000000000000000000000000000000000000
while read -r lref lsha rref rsha; do
  [ "$rref" = "$branch" ] || continue
  [ "$lsha" = "$zero" ] && continue
  if [ "$rsha" = "$zero" ]; then range=$lsha; else range=$rsha..$lsha; fi
  merges=$(git rev-list --merges "$range")
  [ -z "$merges" ] && continue
  if [ ! -f "$log" ] || ! tail -1 "$log" | grep -q '^DONE'; then
    echo "merge-push-guard: no finished merge check ($log); push the merge after it" >&2; exit 1; fi
  start=$(grep -m1 '^start ' "$log")
  if [ "$side" = main ]; then checked=$(echo "$start" | awk '{print $3}'); else checked=$(echo "$start" | awk '{print $NF}'); fi
  for m in $merges; do
    if ! git merge-base --is-ancestor "$m" "$checked" 2>/dev/null; then
      echo "merge-push-guard: merge $(git rev-parse --short "$m") is newer than the last check ($checked); run tools/merge-check.sh first" >&2; exit 1; fi
  done
done
exit 0
