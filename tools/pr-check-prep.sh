#!/usr/bin/env bash
# tools/pr-check-prep.sh <number>: the coordinator's set-up of a pull request's merge check without a push to its
# branch, so an approval of its head survives master moving (docs/working.md, Pull requests and merges).
# It fetches master and the pull request's head, makes M, the merge of origin/master (first parent) and the head
# (second parent), with `git merge-tree --write-tree` (a conflict refuses: merge master into the branch and push),
# keeps M under refs/openpmr/check/<number> (local only, never pushed), puts a detached worktree check-<number> at M
# (a new one, or the one already there when it is clean and nothing runs in it), and queues check-<number> for the
# merge-check queue. tools/merge-check.sh then records M's tree with M's parents as its base and head lines, and
# tools/pr-merge.sh accepts that record for as long as master merged with the head still gives M's tree.
# Folders: worktrees in $OPENPMR_WT (default ~/Work/pmr171-wt), the queue in $OPENPMR_MCQ_QUEUE (default
# ~/.local/state/openpmr/mcq-queue.txt). Exit 0 queued (or already queued), 1 refused or failed, 2 usage.
set -uo pipefail
die() { echo "pr-check-prep: $*" >&2; exit 1; }
n=${1:-}
[ $# -eq 1 ] && [[ $n =~ ^[1-9][0-9]*$ ]] || { echo "usage: tools/pr-check-prep.sh <number>" >&2; exit 2; }
ROOT=$(cd "$(dirname "$0")/.." && pwd -P) && cd "$ROOT" || exit 2
WT=${OPENPMR_WT:-$HOME/Work/pmr171-wt}; Q=${OPENPMR_MCQ_QUEUE:-$HOME/.local/state/openpmr/mcq-queue.txt}
name=check-$n dir=$WT/check-$n
git fetch -q origin master "+refs/pull/$n/head:refs/remotes/origin/pr/$n" || die "fetch of master and #$n failed"
master=$(git rev-parse refs/remotes/origin/master) && head=$(git rev-parse "refs/remotes/origin/pr/$n") || die "no master or head"
git merge-base --is-ancestor "$head" "$master" && die "#$n's head ${head:0:8} is already in master ${master:0:8}"
t=$(git merge-tree --write-tree "$master" "$head" 2>/dev/null) && [[ $t =~ ^[0-9a-f]{40}$ ]] ||
  die "#$n's head ${head:0:8} doesn't merge cleanly with master ${master:0:8}: merge master into the branch and push"
c=$(git commit-tree "$t" -p "$master" -p "$head" -m "check: #$n, master ${master:0:8} merged with head ${head:0:8}") &&
  git update-ref "refs/openpmr/check/$n" "$c" || die "can't make the check commit"
if [ -e "$dir" ]; then
  [ "$(git -C "$dir" rev-parse --path-format=absolute --git-common-dir 2>/dev/null)" = "$(git rev-parse --path-format=absolute --git-common-dir)" ] ||
    die "$dir is there and is not a worktree of this clone"
  [ -z "$(git -C "$dir" status --porcelain 2>/dev/null)" ] || die "$dir has changes: leave it, or clean it first"
  for p in /proc/[0-9]*; do
    case $(readlink "$p/cwd" 2>/dev/null) in "$dir" | "$dir"/*) die "process ${p#/proc/} runs in $dir: wait for it" ;; esac
  done
  git -C "$dir" checkout -q --detach "$c" || die "checkout of the check commit in $dir failed"
else
  git worktree add -q --detach "$dir" "$c" || die "git worktree add $dir failed"
fi
git -C "$dir" -c protocol.file.allow=always submodule update --init -q || die "submodule update in $dir failed"
echo "#$n: check commit ${c:0:8} (refs/openpmr/check/$n), tree ${t:0:8}, master ${master:0:8} + head ${head:0:8}, in $dir"
mkdir -p "$(dirname "$Q")" || die "no queue folder"
if grep -qx "$name" "$Q" 2>/dev/null; then echo "$name is queued already"; else echo "$name" >>"$Q" && echo "queued $name"; fi
