#!/usr/bin/env bash
# Usage: tools/release-tag-check.sh TAG
# Steps 1.3 to 1.5 of docs/release-checklist.md. In this repository and in the fork (uhsdr/) checks that
# TAG is an annotated tag, that the worktree is clean, that HEAD is on a branch and equals that branch's
# commit on its remote (pushed), and that HEAD is the tagged commit. Never makes or pushes a tag: when the
# tag is missing in a repository, it prints the `git tag -a` and push commands for the coordinator to run
# once the owner has said so. Exit 0 only when every check passes in both.
set -uo pipefail
unset GIT_DIR GIT_WORK_TREE GIT_CEILING_DIRECTORIES
[ $# -eq 1 ] || { echo "usage: $0 TAG" >&2; exit 2; }
tag=$1
case $tag in -*|"") echo "refused: bad tag name" >&2; exit 2;; esac
git check-ref-format "refs/tags/$tag" || { echo "refused: bad tag name: $tag" >&2; exit 2; }
ROOT=$(cd "$(dirname "$0")/.." && pwd -P)
bad=0; cmds=()
check() { # name path
  local n=$1 p=$2 head br rem tt ok=1
  git -C "$p" rev-parse --git-dir >/dev/null 2>&1 || { echo "FAIL $n: not a repository: $p"; bad=1; return; }
  head=$(git -C "$p" rev-parse HEAD)
  [ -z "$(git -C "$p" status --porcelain)" ] || { echo "FAIL $n: worktree is not clean"; ok=0; }
  if br=$(git -C "$p" symbolic-ref --short -q HEAD); then
    rem=$(git -C "$p" ls-remote origin "refs/heads/$br" 2>/dev/null | cut -f1)
    [ "$rem" = "$head" ] || { echo "FAIL $n: HEAD is not pushed to origin/$br"; ok=0; }
  else echo "FAIL $n: HEAD is detached, so 'pushed' cannot be checked"; ok=0; fi
  if tt=$(git -C "$p" cat-file -t "refs/tags/$tag" 2>/dev/null); then
    [ "$tt" = tag ] || { echo "FAIL $n: $tag is a lightweight tag, not annotated"; ok=0; }
    [ "$(git -C "$p" rev-parse "refs/tags/$tag^{commit}")" = "$head" ] \
      || { echo "FAIL $n: HEAD ($head) is not the tagged commit"; ok=0; }
  else
    echo "FAIL $n: tag $tag does not exist"; ok=0
    cmds+=("git -C $p tag -a $tag $head -m $tag && git -C $p push origin $tag")
  fi
  [ $ok = 1 ] && echo "ok   $n: $tag annotated at $head, clean, pushed" || bad=1
}
check "main" "$ROOT"
check "fork" "$ROOT/uhsdr"
if [ ${#cmds[@]} -gt 0 ]; then
  echo "Not run (the owner's word first): to tag, the coordinator runs"; printf '  %s\n' "${cmds[@]}"
fi
exit $bad
