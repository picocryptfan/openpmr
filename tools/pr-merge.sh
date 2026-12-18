#!/usr/bin/env bash
# tools/pr-merge.sh <number>: the coordinator's merge of one pull request (docs/working.md, Pull requests and merges).
# It refuses unless the pull request is open, not a draft and based on master; its head contains origin/master;
# GitHub's review decision is APPROVED or none; for each changed path the base's .github/CODEOWNERS covers, one of
# its owners other than the author has, as their latest review, APPROVED the head commit itself (the reviews API's
# commit_id: an approval of an earlier push doesn't count, nor the author's own; team owners never match); and a passing check record (tools/check-record.sh) is there for the head's tree: tools/merge-check.sh's,
# or for a pull request that changes only docs-only paths (docs_only in tools/check-record.sh) the public-tree
# check, which this script runs and records itself. When the head's tree has no merge-check record at all, a passing
# merge-check record of an earlier tree stands for it if that tree is the tree of one of the head's first-parent
# ancestors and differs from the head's tree only in docs-only plain files (docs_delta in tools/check-record.sh); the
# walk stops at the first ancestor whose tree differs in any other way, and of the records found the newest counts (a
# FAIL wins a tie; a record with no well-formed time or result line refuses). Such a delta also needs the public-tree
# check on the head, as a docs-only pull request does: the docs-only files it adds were never checked. A FAIL record
# on the head's own tree still refuses. Submodules are compared whatever .gitmodules says. Then `gh pr merge <n> --merge --match-head-commit <head>`; then
# it checks the merge commit's tree is the checked tree and prints the authors. GitHub makes the merge commit, so its
# author is the merging account's GitHub noreply address: that is expected, not a wrong identity.
# Exit 0 merged, 1 refused or failed, 2 usage. It changes no file of the checkout it runs in.
set -uo pipefail
die() { echo "pr-merge: $*" >&2; exit 1; }
n=${1:-}
[ $# -eq 1 ] && [[ $n =~ ^[1-9][0-9]*$ ]] || { echo "usage: tools/pr-merge.sh <number>" >&2; exit 2; }
ROOT=$(cd "$(dirname "$0")/.." && pwd -P) && cd "$ROOT" || exit 2
. tools/check-record.sh

# covers PATTERN PATH: 0 when a CODEOWNERS pattern covers PATH (a * may cross a /: stricter)
covers() {
  local pat=$1
  if [[ $pat == /* ]]; then pat=${pat#/}; else [[ $pat == */* ]] || { [[ ${2##*/} == $pat ]]; return; }; fi
  if [[ $pat == */ ]]; then [[ $2 == "$pat"* ]]; else [[ $2 == $pat || $2 == "$pat"/* ]]; fi
}
# owners_of PATH BASE: prints the owners on the last line of BASE's .github/CODEOWNERS that covers PATH (the last
# match wins, as on GitHub); 1 when no line covers it or that line names no owner
owners_of() {
  local pat rest found=
  while read -r pat rest; do
    case $pat in '' | '#'*) continue ;; esac
    covers "$pat" "$1" && { rest=${rest%%#*}; found=$(echo $rest); found=${found:--}; }
  done < <(git show "$2:.github/CODEOWNERS" 2>/dev/null)
  [ -n "$found" ] && [ "$found" != - ] && echo "$found"
}

info=$(gh pr view "$n" --json state,isDraft,baseRefName,headRefOid,reviewDecision,url,author \
  --jq '[.state, (.isDraft | tostring), .baseRefName, .headRefOid, (if (.reviewDecision // "") == "" then "NONE" else .reviewDecision end), .url, .author.login] | @tsv') ||
  die "gh pr view $n failed"
IFS=$'\t' read -r state draft base sha review url author <<<"$info"
[ -n "$author" ] || die "#$n: no author in gh's answer"
[ "$state" = OPEN ] || die "#$n is $state, not open"
[ "$draft" = false ] || die "#$n is a draft: mark it ready first (gh pr ready $n)"
[ "$base" = master ] || die "#$n is based on $base, not master"
[[ $sha =~ ^[0-9a-f]{40}$ ]] || die "#$n: no head commit in gh's answer"
git fetch -q origin master "+refs/pull/$n/head:refs/remotes/origin/pr/$n" || die "fetch of master and #$n failed"
[ "$(git rev-parse "refs/remotes/origin/pr/$n")" = "$sha" ] || die "#$n's head moved while it was read: run it again"
master=$(git rev-parse refs/remotes/origin/master)
git merge-base --is-ancestor "$master" "$sha" ||
  die "#$n's head ${sha:0:8} doesn't contain origin/master ${master:0:8}: merge master into the branch, push, and run the checks on that result"
tree=$(git rev-parse "$sha^{tree}")

docs=1 count=0 owned=()
while IFS= read -r -d '' p; do
  count=$((count + 1))
  mode=$(git ls-tree "$sha" -- "$p" | awk '{ print $1 }')
  { docs_only "$p" && { [ -z "$mode" ] || [ "$mode" = 100644 ]; }; } || docs=0
  o=$(owners_of "$p" "$master") && owned+=("$p"$'\t'"$o")
done < <(git -c core.quotePath=false diff -z --name-only --no-renames --ignore-submodules=none "$master" "$sha")
[ $count -gt 0 ] || die "#$n changes nothing against master"
case $review in
  APPROVED | NONE) ;;
  *) die "#$n: GitHub's review decision is $review" ;;
esac
if [ ${#owned[@]} -gt 0 ]; then   # GitHub's APPROVED alone isn't enough: it holds after a later push
  rv=$(gh api "repos/{owner}/{repo}/pulls/$n/reviews" --paginate --jq '.[] | [.user.login, .state, .commit_id] | @tsv') ||
    die "gh api: the reviews of #$n failed"
  declare -A last=()   # each reviewer's latest review (the API lists them oldest first): "STATE COMMIT"
  while IFS=$'\t' read -r who st cid; do
    [ -n "$who" ] && last[${who,,}]="$st $cid"
  done <<<"$rv"
  for e in "${owned[@]}"; do
    ok=
    for o in ${e#*$'\t'}; do
      o=${o#@}; o=${o,,}
      [ "$o" != "${author,,}" ] && [ "${last[$o]:-}" = "APPROVED $sha" ] && { ok=$o; break; }
    done
    [ -n "$ok" ] || die "#$n changes ${e%%$'\t'*} (CODEOWNERS: ${e#*$'\t'}), and no code owner other than the author @$author has, as their latest review, approved its head ${sha:0:8}"
  done
  echo "#$n: ${#owned[@]} CODEOWNERS path(s), approved at ${sha:0:8} by a code owner other than @$author"
fi

# pubcheck: unless a passing docs-check record is there for the head's tree, run the public-tree check on the head
# and record it
pubcheck() {
  if ! rec_pass docs-check "$tree"; then
    tmp=$(mktemp -d "${TMPDIR:-/tmp}/pr-merge.XXXXXX") || die "no temporary folder"
    trap 'rm -rf "${tmp:?}"' EXIT
    if tools/source-archive.sh "$sha" "$tmp/src" >"$tmp/log" 2>&1 && mkdir "$tmp/pub" &&
      tar -xzf "$tmp"/src/*.tar.gz -C "$tmp/pub" --strip-components=1 && tools/public-tree-check.sh "$sha" "$tmp/pub" >>"$tmp/log" 2>&1; then
      r=pass
    else
      r="FAIL: $(tail -1 "$tmp/log" | cut -c1-160)"
    fi
    rec_write docs-check "$sha" "$tree" "$r" || die "can't write the record"
    echo "public-tree check on ${sha:0:8}: $r"
  fi
}
kind=merge-check
if [ $docs = 1 ] && ! rec_pass merge-check "$tree"; then
  kind=docs-check
  pubcheck
fi
rtree=$tree delta=
if [ $kind = merge-check ] && [ ! -e "$(rec_dir)/$tree.merge-check" ]; then
  # an earlier tree's record: only trees of the head's own first-parent history, so a record of another branch's
  # tree is never tried (a tree id names its content: the same id is the same files, whichever commit holds it)
  bt= btime= bpaths=
  for c in $(git rev-list --first-parent --max-count=300 "$sha"); do
    t=$(git rev-parse "$c^{tree}") || break
    [ "$t" = "$tree" ] && continue
    paths=$(docs_delta "$t" "$tree") || break
    f="$(rec_dir)/$t.merge-check"
    [ -f "$f" ] && grep -qx "tree $t" "$f" && grep -qx "kind merge-check" "$f" || continue
    tm=$(awk '$1 == "time" { print $2 }' "$f")
    [[ $tm =~ ^[0-9]{4}-[0-9]{2}-[0-9]{2}T[0-9]{2}:[0-9]{2}:[0-9]{2}Z$ ]] && grep -qE '^result (pass$|FAIL)' "$f" ||
      die "the merge-check record of tree ${t:0:8} in #$n's history has no well-formed time or result line: run tools/merge-check.sh in a worktree at ${sha:0:8}"
    if [ -z "$bt" ] || [[ $tm > $btime ]] || { [ "$tm" = "$btime" ] && ! grep -qx 'result pass' "$f"; }; then
      bt=$t btime=$tm bpaths=$paths
    fi
  done
  if [ -n "$bt" ] && rec_pass merge-check "$bt"; then
    rtree=$bt delta=1
    echo "#$n: the head's tree ${tree:0:8} has no merge-check record; the passing record of earlier tree ${bt:0:8} stands, as the trees differ only in these docs-only paths:"
    printf '%s\n' "$bpaths" | head -40 | sed 's/^/  /'
    pubcheck
    rec_pass docs-check "$tree" || die "#$n's docs-only delta from earlier tree ${bt:0:8} failed the public-tree check on its head ${sha:0:8}"
  elif [ -n "$bt" ]; then
    die "the newest merge-check record of #$n's history within docs-only changes, tree ${bt:0:8}, is a FAIL: run tools/merge-check.sh in a worktree at ${sha:0:8}"
  fi
fi
rec_pass "$kind" "$rtree" ||
  die "no passing $kind record for #$n's head tree ${tree:0:8} (commit ${sha:0:8}): run tools/merge-check.sh in a worktree at that commit"
echo "the $kind record it relies on (any worktree of this clone can write one: check where and when):"
grep -E '^(commit|tree|time|where) ' "$(rec_dir)/$rtree.$kind" | sed 's/^/  /'

git fetch -q origin master || die "fetch of master failed"
[ "$(git rev-parse refs/remotes/origin/master)" = "$master" ] || die "master moved while #$n was checked: run it again"
gh pr merge "$n" --merge --match-head-commit "$sha" || die "gh pr merge $n failed: see gh pr view $n"
m=$(gh pr view "$n" --json mergeCommit --jq '.mergeCommit.oid') && [[ $m =~ ^[0-9a-f]{40}$ ]] || die "#$n: gh reports no merge commit"
git fetch -q origin master || die "fetch of master after the merge failed"
git merge-base --is-ancestor "$m" refs/remotes/origin/master || die "merge commit ${m:0:8} is not on origin/master: run tools/merge-check.sh in a worktree at origin/master now"
[ "$(git rev-parse "$m^2")" = "$sha" ] || die "merge commit ${m:0:8}'s second parent is not #$n's head ${sha:0:8}: run tools/merge-check.sh in a worktree at origin/master now"
[ "$(git rev-parse "$m^{tree}")" = "$tree" ] ||
  die "merge commit ${m:0:8}'s tree is not the checked tree ${tree:0:8}: master moved before the merge; run tools/merge-check.sh in a worktree at origin/master now"
echo "merged #$n as ${m:0:8}, tree ${tree:0:8} as checked ($kind${delta:+ of earlier tree ${rtree:0:8}, docs-only delta})"
git log -1 --format="  %h %an <%ae>: GitHub's merge commit (the merging account's noreply address)" "$m"
echo "  the branch's commits, by author:"
git log --format='%an <%ae>' "$m^1..$m^2" | sort | uniq -c | sed 's/^ */    /'
