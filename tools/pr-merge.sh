#!/usr/bin/env bash
# tools/pr-merge.sh <number>: the coordinator's merge of one pull request (docs/working.md, Pull requests and merges).
# The tree it checks and merges is M's: `git merge-tree --write-tree origin/master <head>`, what GitHub's merge puts
# on master (the head's own tree when the head contains master), so nothing need be pushed to the branch when master
# moves and an approval of the head stands. It refuses unless the pull request is open, not a draft and based on
# master; it merges with origin/master without a conflict (GitHub's mergeable isn't CONFLICTING and the local merge
# succeeds); when the head lacks master, GitHub's test merge refs/pull/<n>/merge is of that master and the head and
# has M's tree (a stale one is read again for about 3 minutes, then refuses);
# GitHub's review decision is APPROVED or none; for each changed path the base's .github/CODEOWNERS covers, one of
# its owners other than the author has, as their latest review, APPROVED the head commit itself (the reviews API's
# commit_id: an approval of an earlier push doesn't count, nor the author's own; team owners never match; the changed
# paths are those M changes on master and those the head changes since its merge base, as GitHub's review reads them);
# and a passing check record (tools/check-record.sh) is there for M's tree: tools/merge-check.sh's,
# or for a pull request that changes only docs-only paths (docs_only in tools/check-record.sh) the public-tree
# check, which this script runs and records itself. When the head's tree has no merge-check record at all, a passing
# merge-check record of an earlier tree stands for it if that tree is the tree of one of the head's first-parent
# ancestors (the walk stops at the first whose tree differs in any other way), or the record's head line names the
# head or one of its own first-parent ancestors not on master, and its base line a commit on master
# (tools/pr-check-prep.sh's check of master merged with it), and that tree differs
# from M's only in docs-only plain files (docs_delta in tools/check-record.sh); of the records found the newest counts (a
# FAIL wins a tie; a record with no well-formed time or result line refuses). Such a delta also needs the public-tree
# check on the head, as a docs-only pull request does: the docs-only files it adds were never checked. A FAIL record
# on M's own tree still refuses. Submodules are compared whatever .gitmodules says. Then `gh pr merge <n> --merge --match-head-commit <head>`; then
# it checks the merge commit's tree is the checked tree and prints the authors. GitHub makes the merge commit, so its
# author is the merging account's GitHub noreply address: that is expected, not a wrong identity.
# Exit 0 merged, 1 refused or failed, 2 usage. It changes no file of the checkout it runs in.
set -uo pipefail
die() { echo "pr-merge: $*" >&2; exit 1; }
n=${1:-}
[ $# -eq 1 ] && [[ $n =~ ^[1-9][0-9]*$ ]] || { echo "usage: tools/pr-merge.sh <number>" >&2; exit 2; }
ROOT=$(cd "$(dirname "$0")/.." && pwd -P) && cd "$ROOT" || exit 2
. tools/check-record.sh
tmp=$(mktemp -d "${TMPDIR:-/tmp}/pr-merge.XXXXXX") || die "no temporary folder"
trap 'rm -rf "${tmp:?}"' EXIT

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

info=$(gh pr view "$n" --json state,isDraft,baseRefName,headRefOid,reviewDecision,url,author,mergeable \
  --jq '[.state, (.isDraft | tostring), .baseRefName, .headRefOid, (if (.reviewDecision // "") == "" then "NONE" else .reviewDecision end), .url, .author.login, (if (.mergeable // "") == "" then "UNKNOWN" else .mergeable end)] | @tsv') ||
  die "gh pr view $n failed"
IFS=$'\t' read -r state draft base sha review url author mergeable <<<"$info"
[ -n "$author" ] || die "#$n: no author in gh's answer"
[ "$state" = OPEN ] || die "#$n is $state, not open"
[ "$draft" = false ] || die "#$n is a draft: mark it ready first (gh pr ready $n)"
[ "$base" = master ] || die "#$n is based on $base, not master"
[[ $sha =~ ^[0-9a-f]{40}$ ]] || die "#$n: no head commit in gh's answer"
[ "$mergeable" != CONFLICTING ] || die "#$n conflicts with master (GitHub's mergeable): merge master into the branch and push"
git fetch -q origin master "+refs/pull/$n/head:refs/remotes/origin/pr/$n" || die "fetch of master and #$n failed"
[ "$(git rev-parse "refs/remotes/origin/pr/$n")" = "$sha" ] || die "#$n's head moved while it was read: run it again"
master=$(git rev-parse refs/remotes/origin/master)
# M's tree: what the merge puts on master (the head's own tree when the head contains master)
tree=$(git merge-tree --write-tree "$master" "$sha" 2>/dev/null) && [[ $tree =~ ^[0-9a-f]{40}$ ]] ||
  die "#$n's head ${sha:0:8} doesn't merge cleanly with origin/master ${master:0:8}: merge master into the branch and push"
[ "$tree" != "$(git rev-parse "$master^{tree}")" ] || die "#$n changes nothing against master"
# GitHub's test merge refs/pull/<n>/merge. When the head lacks master, GitHub's merge is a three-way merge by its own
# engine, so before anything merges its test merge must be of this master and the head, with M's tree. It is often
# of an older master (stale), and asking for mergeable makes GitHub rebuild it: up to OPENPMR_TM_TRIES reads
# (default 18), OPENPMR_TM_STEP seconds apart (default 10: about 3 minutes), then it refuses. When the head contains
# master, M is the head's own tree whatever engine merges, and the test merge is only a cross-check.
if git merge-base --is-ancestor "$master" "$sha"; then lacks=; else lacks=1; fi
tries=${OPENPMR_TM_TRIES:-18} step=${OPENPMR_TM_STEP:-10}
[[ $tries =~ ^[1-9][0-9]{0,2}$ && $step =~ ^[0-9]{1,3}$ ]] || die "OPENPMR_TM_TRIES and OPENPMR_TM_STEP must be small whole numbers"
gt= i=0
while :; do
  i=$((i + 1)) gm=
  git update-ref -d "refs/remotes/origin/pr-merge/$n" 2>/dev/null
  if git fetch -q origin "+refs/pull/$n/merge:refs/remotes/origin/pr-merge/$n" 2>/dev/null &&
    gm=$(git rev-parse -q --verify "refs/remotes/origin/pr-merge/$n^{commit}") &&
    [ "$(git rev-list --parents -n 1 "$gm" | cut -d' ' -f2-)" = "$master $sha" ]; then
    gt=$(git rev-parse "$gm^{tree}") || die "can't read the tree of GitHub's test merge ${gm:0:8}"
    break
  fi
  [ -n "$lacks" ] || break
  [ $i -lt "$tries" ] ||
    die "#$n's head ${sha:0:8} lacks master ${master:0:8}, and GitHub's test merge ${gm:-(none)} is still not of them after $i reads. GitHub often leaves an open pull request's test merge on an older master: close and reopen the pull request (a person does it, not a script), check that its head is still ${sha:0:8} and its approvals still stand, then run this again; or merge master into the branch and push"
  sleep "$step"
  mg=$(gh pr view "$n" --json mergeable --jq '.mergeable // "UNKNOWN"') || die "gh pr view $n failed"
  [ "$mg" != CONFLICTING ] || die "#$n conflicts with master (GitHub's mergeable): merge master into the branch and push"
done
if [ -n "$gt" ]; then
  [ "$gt" = "$tree" ] || die "GitHub's test merge ${gm:0:8} of #$n has tree ${gt:0:8}, the local merge of master and the head ${tree:0:8}: they disagree"
  echo "#$n: GitHub's test merge ${gm:0:8} has the local merge's tree ${tree:0:8}"
else
  echo "#$n: the head contains master, so the merged tree is the head's own; GitHub's test merge is stale or missing (only a cross-check here)"
fi
# cc: a commit of M's tree for the public-tree check (the head itself when it has that tree; never pushed)
if [ "$tree" = "$(git rev-parse "$sha^{tree}")" ]; then cc=$sha
else cc=$(git commit-tree "$tree" -p "$master" -p "$sha" -m "check: #$n") || die "can't make a commit of #$n's merge tree"; fi
mb=$(git merge-base "$master" "$sha") || die "#$n has no merge base with master"

# the changed paths: each list is read in full or the script refuses, as an empty list would read as docs-only
pd() { git -c core.quotePath=false diff -z --name-only --no-renames --ignore-submodules=none "$1" "$2"; }
pd "$master" "$tree" >"$tmp/mp" && pd "$mb" "$sha" >"$tmp/hp" || die "the changed paths of #$n can't be read (git diff failed)"
LC_ALL=C sort -zu "$tmp/mp" "$tmp/hp" >"$tmp/all" || die "can't sort the changed paths of #$n"
[ -s "$tmp/all" ] || die "#$n: no changed path read, though its merge changes master's tree"
docs=1 owned=()
while IFS= read -r -d '' p; do
  mode=$(git ls-tree "$tree" -- "$p" | awk '{ print $1 }')
  { docs_only "$p" && { [ -z "$mode" ] || [ "$mode" = 100644 ]; }; } || docs=0
  o=$(owners_of "$p" "$master") && owned+=("$p"$'\t'"$o")
done <"$tmp/all"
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
# a code-owned path that both the head and master changed since their merge base: no review saw the merged file, so
# the head must contain master (then master changed nothing since the merge base, and this list is empty)
pd "$mb" "$master" >"$tmp/bp" && LC_ALL=C sort -zu "$tmp/hp" >"$tmp/hs" && LC_ALL=C sort -zu "$tmp/bp" >"$tmp/bs" &&
  LC_ALL=C comm -z -12 "$tmp/hs" "$tmp/bs" >"$tmp/both" || die "the paths both #$n and master changed can't be read"
while IFS= read -r -d '' p; do
  o=$(owners_of "$p" "$master") &&
    die "#$n's head ${sha:0:8} and master ${master:0:8} both changed the code-owned path $p (CODEOWNERS: $o) since their merge base ${mb:0:8}, so no review saw the merged file: merge master into the branch and push, for a new approval"
done <"$tmp/both"

# pubcheck: unless a passing docs-check record is there for the head's tree, run the public-tree check on the head
# and record it
pubcheck() {
  if ! rec_pass docs-check "$tree"; then
    if tools/source-archive.sh "$cc" "$tmp/src" >"$tmp/log" 2>&1 && mkdir "$tmp/pub" &&
      tar -xzf "$tmp"/src/*.tar.gz -C "$tmp/pub" --strip-components=1 && tools/public-tree-check.sh "$cc" "$tmp/pub" >>"$tmp/log" 2>&1; then
      r=pass
    else
      r="FAIL: $(tail -1 "$tmp/log" | cut -c1-160)"
    fi
    rec_write docs-check "$cc" "$tree" "$r" || die "can't write the record"
    echo "public-tree check on ${cc:0:8}: $r"
  fi
}
kind=merge-check
if [ $docs = 1 ] && ! rec_pass merge-check "$tree"; then
  kind=docs-check
  pubcheck
fi
rtree=$tree delta=
if [ $kind = merge-check ] && [ ! -e "$(rec_dir)/$tree.merge-check" ]; then
  # an earlier tree's record: trees of the head's first-parent history (a tree id names its content: the same id is
  # the same files, whichever commit holds it), and records whose head line names one of the head's own commits (not
  # on master) and whose base line is on master: tools/pr-check-prep.sh's checks of an earlier master merged with them
  bt= btime= bpaths=
  consider() { # FILE TREE PATHS: keep the newest well-formed record (a FAIL wins a tie)
    local tm
    grep -qx "tree $2" "$1" && grep -qx "kind merge-check" "$1" || return 0
    tm=$(awk '$1 == "time" { print $2 }' "$1")
    [[ $tm =~ ^[0-9]{4}-[0-9]{2}-[0-9]{2}T[0-9]{2}:[0-9]{2}:[0-9]{2}Z$ ]] && grep -qE '^result (pass$|FAIL)' "$1" ||
      die "the merge-check record of tree ${2:0:8} for #$n's history has no well-formed time or result line: run tools/pr-check-prep.sh $n and its merge check"
    if [ -z "$bt" ] || [[ $tm > $btime ]] || { [ "$tm" = "$btime" ] && ! grep -qx 'result pass' "$1"; }; then
      bt=$2 btime=$tm bpaths=$3
    fi
  }
  anc=$(git rev-list --first-parent --max-count=300 "$sha") || die "can't list #$n's history"
  own=$(git rev-list --first-parent --max-count=300 "$sha" --not "$master") || die "can't list #$n's own commits"
  for c in $anc; do
    t=$(git rev-parse "$c^{tree}") || break
    [ "$t" = "$tree" ] && continue
    paths=$(docs_delta "$t" "$tree") || break
    f="$(rec_dir)/$t.merge-check"
    [ -f "$f" ] && consider "$f" "$t" "$paths"
  done
  while IFS= read -r f; do
    t=$(awk '$1 == "tree" { print $2; exit }' "$f") b=$(awk '$1 == "base" { print $2; exit }' "$f")
    [[ $t =~ ^[0-9a-f]{40}$ && $b =~ ^[0-9a-f]{40}$ ]] && [ "$t" != "$tree" ] && git merge-base --is-ancestor "$b" "$master" 2>/dev/null &&
      paths=$(docs_delta "$t" "$tree") || continue
    consider "$f" "$t" "$paths"
  done < <(rec_by_head merge-check $own)
  if [ -n "$bt" ] && rec_pass merge-check "$bt"; then
    rtree=$bt delta=1
    echo "#$n: the head's tree ${tree:0:8} has no merge-check record; the passing record of earlier tree ${bt:0:8} stands, as the trees differ only in these docs-only paths:"
    printf '%s\n' "$bpaths" | head -40 | sed 's/^/  /'
    pubcheck
    rec_pass docs-check "$tree" || die "#$n's docs-only delta from earlier tree ${bt:0:8} failed the public-tree check on its head ${sha:0:8}"
  elif [ -n "$bt" ]; then
    die "the newest merge-check record of #$n's history within docs-only changes, tree ${bt:0:8}, is a FAIL: run tools/pr-check-prep.sh $n and its merge check"
  fi
fi
rec_pass "$kind" "$rtree" ||
  die "no passing $kind record for #$n's merge tree ${tree:0:8} (master ${master:0:8} merged with head ${sha:0:8}): run tools/pr-check-prep.sh $n and its merge check"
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
[ "$(git rev-parse "$m^1")" = "$master" ] && echo "#$n: the merge's first parent is master ${master:0:8}, as checked" ||
  echo "#$n: master moved from ${master:0:8} before GitHub's merge, to the same tree as checked"
echo "merged #$n as ${m:0:8}, tree ${tree:0:8} as checked ($kind${delta:+ of earlier tree ${rtree:0:8}, docs-only delta})"
git log -1 --format="  %h %an <%ae>: GitHub's merge commit (the merging account's noreply address)" "$m"
echo "  the branch's commits, by author:"
git log --format='%an <%ae>' "$m^1..$m^2" | sort | uniq -c | sed 's/^ */    /'
