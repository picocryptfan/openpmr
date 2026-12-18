#!/usr/bin/env bash
# pre-push guard: refuse a push of master (main) that carries a merge commit no passing merge check covers.
# Since the changeover (issue #3) master moves through pull requests (tools/pr-merge.sh); a direct push of master
# is the admin bypass, for emergencies, and this hook still guards it. Installed as .git/hooks/pre-push
# (docs/working.md): exec "$(git rev-parse --show-toplevel)/tools/merge-push-guard.sh" main "$@".
# A merge is covered when a passing tools/merge-check.sh record (tools/check-record.sh) names a commit that holds
# every merge in the push and is itself in the pushed commit's history: a check that ran but failed covers nothing.
# Since uhsdr/ is part of this repository (issue #2), the old fork clone's hook (`fork`) refuses every push of
# pmr171 that carries a merge.
side=${1:?main or fork}; shift
. "$(dirname "$0")/check-record.sh" || exit 1
if [ "$side" = main ]; then branch=refs/heads/master; else branch=refs/heads/pmr171; fi
zero=0000000000000000000000000000000000000000
while read -r lref lsha rref rsha; do
  [ "$rref" = "$branch" ] || continue
  [ "$lsha" = "$zero" ] && continue
  if [ "$rsha" = "$zero" ]; then range=$lsha; else range=$rsha..$lsha; fi
  merges=$(git rev-list --merges "$range")
  [ -z "$merges" ] && continue
  if [ "$side" != main ]; then
    echo "merge-push-guard: pmr171-uhsdr is folded into this repository as uhsdr/ (issue #2); merge into master instead" >&2; exit 1; fi
  ok=
  for c in $(rec_pass_commits merge-check); do
    git merge-base --is-ancestor "$c" "$lsha" 2>/dev/null || continue
    all=1
    for m in $merges; do git merge-base --is-ancestor "$m" "$c" 2>/dev/null || { all=; break; }; done
    [ -n "$all" ] && { ok=$c; break; }
  done
  if [ -z "$ok" ]; then
    echo "merge-push-guard: no passing merge check covers the merge(s) in this push ($(echo $merges | cut -c1-80)); run tools/merge-check.sh on the merge first, or merge through a pull request (tools/pr-merge.sh)" >&2; exit 1; fi
done
exit 0
