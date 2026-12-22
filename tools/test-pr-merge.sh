#!/usr/bin/env bash
# Tests of tools/pr-merge.sh, tools/doc-pr.sh, tools/merge-push-guard.sh and tools/check-record.sh, with gh faked:
# a bare clone of this repository stands in for GitHub, and a fake gh answers from files and merges there as
# GitHub would (a merge commit by a noreply author). Never touches the real remote. Two cases run the public-tree
# check on the whole tree (about a minute together). Folder: $PR_TEST_DIR, default $CLAUDE_JOB_DIR/tmp/chg-pr-merge.
set -u
ROOT=$(cd "$(dirname "$0")/.." && pwd -P)
T="${PR_TEST_DIR:-${CLAUDE_JOB_DIR:-${TMPDIR:-/tmp}}/tmp/chg-pr-merge}"
rm -rf "${T:?}"; mkdir -p "$T/bin" "$T/gh" "$T/rec"
pass=0; fail=0
ck() { if [ "$1" = ok ]; then pass=$((pass + 1)); else fail=$((fail + 1)); echo "FAIL: $2"; fi; }
O=$T/o.git M=$T/m
git clone -q --bare --local "$ROOT" "$O" || exit 9
git -C "$O" update-ref refs/heads/master "$(git -C "$ROOT" rev-parse HEAD)" && git -C "$O" symbolic-ref HEAD refs/heads/master
git clone -q --no-checkout "$O" "$M" && git -C "$M" checkout -q master -- tools .github STATUS.md || exit 9
cp "$ROOT"/tools/{pr-merge,pr-check-prep,doc-pr,check-record,merge-push-guard,source-archive,public-tree-check}.sh "$M/tools/"
git -C "$M" config user.name t; git -C "$M" config user.email t@t
mkdir -p "$T/tmpd"; export OPENPMR_CHECKS=$T/rec PATH="$T/bin:$PATH" FAKE=$T/gh O TMPDIR=$T/tmpd OPENPMR_TM_TRIES=3 OPENPMR_TM_STEP=0
cat >"$T/bin/gh" <<'GH'
#!/usr/bin/env bash
# fake gh: pr view, pr merge, pr create and api repos/{owner}/{repo}/pulls/N/reviews, answering from JSON in $FAKE
# (pr-N.json, reviews-N.json) and honouring --json (only the fields named) and --jq (run by jq -r) as gh does
echo "$*" >>"$FAKE/calls"
fields= jqx=; a=("$@")
for ((i = 0; i < ${#a[@]}; i++)); do case ${a[i]} in --json) fields=${a[i+1]} ;; --jq) jqx=${a[i+1]} ;; esac; done
out() {
  local j
  if [ -n "$fields" ]; then j=$(jq -c --arg f "$fields" '. as $o | reduce ($f | split(","))[] as $k ({}; .[$k] = $o[$k])' "$1") || exit 1
  else j=$(cat "$1") || exit 1; fi
  if [ -n "$jqx" ]; then jq -r "$jqx" <<<"$j"; else echo "$j"; fi
}
case "$1 $2" in
  "pr view")   # asked, GitHub rebuilds its test merge refs/pull/N/merge: here at once, unless stale-N holds a count of
    # reads left before it does; tm-N holds a tree for it other than the merge's (GitHub's engine differing)
    n=$3; h=$(jq -r .headRefOid "$FAKE/pr-$n.json"); s=$(cat "$FAKE/stale-$n" 2>/dev/null)
    if [ "${s:-0}" -gt 0 ]; then echo $((s - 1)) >"$FAKE/stale-$n"
    elif t=$(cat "$FAKE/tm-$n" 2>/dev/null || git -C "$O" merge-tree --write-tree master "$h" 2>/dev/null) &&
      c=$(GIT_AUTHOR_NAME=gh GIT_AUTHOR_EMAIL=1+gh@users.noreply.github.com GIT_COMMITTER_NAME=GitHub GIT_COMMITTER_EMAIL=noreply@github.com \
        git -C "$O" commit-tree "$t" -p master -p "$h" -m "test merge" 2>/dev/null); then git -C "$O" update-ref "refs/pull/$n/merge" "$c"
    else git -C "$O" update-ref -d "refs/pull/$n/merge" 2>/dev/null; fi
    out "$FAKE/pr-$n.json" ;;
  "pr merge")
    n=$3; sha=$(jq -r .headRefOid "$FAKE/pr-$n.json")
    [[ " $* " == *" --merge "* && " $* " == *" --match-head-commit $sha "* ]] || { echo "fake: bad merge args" >&2; exit 1; }
    [ "$(git -C "$O" rev-parse "refs/pull/$n/head")" = "$sha" ] || { echo "fake: head moved" >&2; exit 1; }
    if [ -s "$FAKE/move-master" ]; then   # another pull request merged first: master moves to the commit named there
      git -C "$O" update-ref refs/heads/master "$(cat "$FAKE/move-master")" || exit 1
    fi
    t=$(cat "$FAKE/gm-$n" 2>/dev/null || git -C "$O" merge-tree --write-tree master "$sha") || exit 1   # gm-N: GitHub's merge differs
    m=$(GIT_AUTHOR_NAME=gh GIT_AUTHOR_EMAIL=1+gh@users.noreply.github.com GIT_COMMITTER_NAME=GitHub GIT_COMMITTER_EMAIL=noreply@github.com \
      git -C "$O" commit-tree "$t" -p master -p "$sha" -m "Merge pull request #$n") && git -C "$O" update-ref refs/heads/master "$m" &&
      jq --arg m "$m" '.mergeCommit = {oid: $m}' "$FAKE/pr-$n.json" >"$FAKE/next.json" && mv "$FAKE/next.json" "$FAKE/pr-$n.json" ;;
  "pr create")
    head=""; while [ $# -gt 0 ]; do [ "$1" = --head ] && head=$2; shift; done
    n=$(( $(ls "$FAKE" | grep -c '^pr-') + 100 )); sha=$(git -C "$O" rev-parse "refs/heads/$head")
    git -C "$O" update-ref "refs/pull/$n/head" "$sha"
    jq -n --arg h "$sha" --arg n "$n" '{state: "OPEN", isDraft: false, baseRefName: "master", headRefOid: $h, reviewDecision: null,
      url: ("https://github.com/x/y/pull/" + $n), author: {login: "picocryptfan"}}' >"$FAKE/pr-$n.json"
    echo "https://github.com/x/y/pull/$n" ;;
  "api repos/{owner}/{repo}/pulls/"*/reviews)
    [[ " $* " == *" --paginate "* ]] || { echo "fake: reviews without --paginate" >&2; exit 1; }
    n=${2#repos/\{owner\}/\{repo\}/pulls/}; n=${n%/reviews}
    [ -f "$FAKE/reviews-$n.json" ] || echo '[]' >"$FAKE/reviews-$n.json"
    out "$FAKE/reviews-$n.json" ;;
  *) echo "fake gh: $*" >&2; exit 1 ;;
esac
GH
chmod +x "$T/bin/gh"
. "$M/tools/check-record.sh"
# mk BASE PATH TEXT [MODE]: a commit on BASE with PATH set to TEXT (mode 100644 unless given), made in $M with a temporary index
mk() {
  local idx=$T/idx b t; rm -f "$idx"
  GIT_INDEX_FILE=$idx git -C "$M" read-tree "$1" && b=$(printf '%s\n' "$3" | git -C "$M" hash-object -w --stdin) &&
    GIT_INDEX_FILE=$idx git -C "$M" update-index --add --cacheinfo "${4:-100644},$b,$2" && t=$(GIT_INDEX_FILE=$idx git -C "$M" write-tree) &&
    git -C "$M" commit-tree "$t" -p "$1" -m "t $2"
}
# prj N SHA [STATE DRAFT BASE REVIEW AUTHOR]: the pull request as gh shows it (REVIEW null: none; author dev1);
# pr: the same, its head pushed to refs/pull/N/head; rv N "LOGIN STATE COMMIT"...: its reviews, oldest first
prj() {
  jq -n --arg s "${3:-OPEN}" --argjson d "${4:-false}" --arg b "${5:-master}" --arg h "$2" --arg r "${6-APPROVED}" --arg a "${7:-dev1}" --arg n "$1" \
    --arg mg "${MGBL:-MERGEABLE}" '{state: $s, isDraft: $d, baseRefName: $b, headRefOid: $h, reviewDecision: (if $r == "null" then null else $r end), mergeable: $mg,
      url: ("https://github.com/x/y/pull/" + $n), author: {login: $a}}' >"$T/gh/pr-$1.json"
}
pr() { git -C "$M" push -q origin "+$2:refs/pull/$1/head" || exit 9; prj "$@"; }
rv() {
  local n=$1; shift
  printf '%s\n' "$@" | jq -Rn '[inputs | select(. != "") | split(" ") | {user: {login: .[0]}, state: .[1], commit_id: .[2]}]' >"$T/gh/reviews-$n.json"
}
tr_() { git -C "$M" rev-parse "$1^{tree}"; }
P="$M/tools/pr-merge.sh"
run() { (cd "$M" && "$P" "$@") >"$T/out" 2>&1; }
master() { git -C "$O" rev-parse master; }
merged() { git -C "$O" merge-base --is-ancestor "$1" master; }

run; [ $? = 2 ] && ck ok || ck no "no argument not usage"
run 12x; [ $? = 2 ] && ck ok || ck no "bad number not usage"
B0=$(master)
B=$(master)
c=$(mk "$B" tools/zz-code.sh "echo 1")
pr 1 "$c"; run 1 && ck no "code without a record merged" || { ! merged "$c" && grep -q 'no passing merge-check' "$T/out" && ck ok || ck no "code without a record: $(tail -1 "$T/out")"; }
rec_write merge-check "$c" "$(git -C "$M" rev-parse "$c^{tree}")" "FAIL: x"
run 1 && ck no "failing record merged" || ck ok
for s in "CLOSED false master APPROVED" "OPEN true master APPROVED" "OPEN false main APPROVED" "OPEN false master REVIEW_REQUIRED" "OPEN false master CHANGES_REQUESTED"; do
  set -- $s; pr 1 "$c" "$1" "$2" "$3" "$4"
  rec_write merge-check "$c" "$(git -C "$M" rev-parse "$c^{tree}")" pass
  run 1 && ck no "merged with $s" || { ! merged "$c" && ck ok || ck no "merged with $s"; }
done
grep -c . "$T/gh/calls" >/dev/null; ! grep -q '^pr merge' "$T/gh/calls" && ck ok || ck no "gh pr merge called on a refusal"
pr 1 "$c"; run 1 && merged "$c" && [ "$(git -C "$O" rev-parse master^2)" = "$c" ] && ck ok || ck no "code with a record not merged: $(tail -1 "$T/out")"
grep -q "GitHub's merge commit" "$T/out" && grep -q '1 t <t@t>' "$T/out" && ck ok || ck no "authors not printed"
[ "$(git -C "$O" rev-parse 'master^{tree}')" = "$(git -C "$M" rev-parse "$c^{tree}")" ] && ck ok || ck no "merge tree differs"
B=$(master)
old=$(mk "$B^1" tools/zz-old.sh "echo 2"); pr 2 "$old"
rec_write merge-check "$old" "$(git -C "$M" rev-parse "$old^{tree}")" pass
run 2 && ck no "head without master, a record of its own tree only, merged" || { grep -q "no passing merge-check" "$T/out" && ck ok || ck no "stale head: $(tail -1 "$T/out")"; }
o=$(mk "$B" tools/merge-check.sh "# changed"); pr 3 "$o" OPEN false master NONE
rec_write merge-check "$o" "$(git -C "$M" rev-parse "$o^{tree}")" pass
run 3 && ck no "CODEOWNERS path without approval merged" || { grep -q 'CODEOWNERS' "$T/out" && ck ok || ck no "owned: $(tail -1 "$T/out")"; }
o2=$(mk "$B" uhsdr/mchf-eclipse/drivers/pmr171/pmr171_txswitch_glue.c "x"); pr 4 "$o2" OPEN false master NONE
rec_write merge-check "$o2" "$(git -C "$M" rev-parse "$o2^{tree}")" pass
run 4 && ck no "glob CODEOWNERS path without approval merged" || ck ok
# approvals: only a code owner's (not the author's) latest review, APPROVED at the head itself, counts
o3=$(mk "$B" tools/merge-check.sh "# owned"); rec_write merge-check "$o3" "$(tr_ "$o3")" pass
refused() { # N WHAT: run N must refuse for want of a code owner's approval
  run "$1" && ck no "$2 merged" || { ! merged "$3" && grep -q 'no code owner other than the author' "$T/out" && ck ok || ck no "$2: $(tail -1 "$T/out")"; }
}
pr 8 "$o3"; refused 8 "owned path with only GitHub's APPROVED" "$o3"
rv 8 "aramder APPROVED $c"; refused 8 "a stale approval (an earlier commit)" "$o3"
pr 8 "$o3" OPEN false master APPROVED aramder; rv 8 "aramder APPROVED $o3"; refused 8 "the author's own approval" "$o3"
pr 8 "$o3"; rv 8 "aramder APPROVED $o3" "aramder CHANGES_REQUESTED $o3"; refused 8 "an approval followed by changes requested" "$o3"
rv 8 "someone APPROVED $o3"; refused 8 "a non-owner's approval" "$o3"
cl=$(mk "$B" CLAUDE.md "rules"); pr 9 "$cl" OPEN false master null; refused 9 "CLAUDE.md (docs only, code-owned) with no approval" "$cl"
q=$(mk "$B" "tools/calib/zz-$(printf '\303\251') b.py" "q"); rec_write merge-check "$q" "$(tr_ "$q")" pass
pr 10 "$q" OPEN false master null; refused 10 "a non-ASCII code-owned path" "$q"
z=$(mk "$B" tools/zz-null.sh z)
for r in null ""; do   # gh's null or empty review decision reads as none: the run gets as far as the record
  pr 11 "$z" OPEN false master "$r"; run 11 && ck no "decision '$r' merged" || { grep -q 'no passing merge-check' "$T/out" && ck ok || ck no "decision '$r': $(tail -1 "$T/out")"; }
done
for m in 100755 120000; do   # a docs path with another mode is not docs only: it needs a merge check
  x=$(mk "$B" docs/reports/zz-$m.md "../STATUS.md" $m); pr 12 "$x" OPEN false master null
  run 12 && ck no "docs file mode $m merged" || { grep -q 'no passing merge-check' "$T/out" && ck ok || ck no "docs mode $m: $(tail -1 "$T/out")"; }
done
h=$(mk "$B" tools/zz-h.sh "echo h"); pr 5 "$h"; rec_write merge-check "$h" "$(git -C "$M" rev-parse "$h^{tree}")" pass
prj 5 "$c"
run 5 && ck no "moved head merged" || { grep -q 'head moved' "$T/out" && ck ok || ck no "moved head: $(tail -1 "$T/out")"; }
pr 5 "$h"; ot=$(mk "$(master)" other.txt other); git -C "$M" push -q origin "$ot:refs/heads/zz-other"; echo "$ot" >"$T/gh/move-master"
run 5 && ck no "tree change after master moved passed" || { grep -q 'not the checked tree' "$T/out" && ck ok || ck no "moved master: $(tail -1 "$T/out")"; }
rm -f "$T/gh/move-master"
B=$(master)
g=$(mk "$B" tools/merge-check.sh "# approved"); rec_write merge-check "$g" "$(tr_ "$g")" pass
pr 13 "$g" OPEN false master null; rv 13 "dev1 APPROVED $g" "Aramder COMMENTED $g" "aramder APPROVED $g"
run 13 && merged "$g" && ck ok || ck no "owned path with an owner's approval at the head not merged: $(tail -1 "$T/out")"
grep -q 'approved at .* by a code owner other than @dev1' "$T/out" && grep -q '^  where ' "$T/out" && ck ok || ck no "approval or record lines not printed"
B=$(master)
mix=$(mk "$(mk "$B" docs/reports/zz.md "r")" tools/zz-mix.sh "m"); pr 6 "$mix" OPEN false master NONE
run 6 && ck no "docs plus code merged without a merge check" || { grep -q 'no passing merge-check' "$T/out" && ck ok || ck no "mixed: $(tail -1 "$T/out")"; }
d=$(mk "$B" docs/reports/zz-report.md "a report"); pr 7 "$d" OPEN false master NONE
timeout 300 bash -c 'cd "$1" && "$2" 7' _ "$M" "$P" >"$T/out" 2>&1 && merged "$d" && grep -q 'public-tree check on .*: pass' "$T/out" && rec_pass docs-check "$(git -C "$M" rev-parse "$d^{tree}")" && ck ok || ck no "docs-only not merged: $(tail -2 "$T/out" | tr '\n' ' ')"
# an earlier tree's merge-check record stands when the head's tree differs from it only in docs-only plain files
B=$(master); refuse() { run "$1" && ck no "$2 merged" || { ! merged "$3" && grep -q "${4:-no passing merge-check}" "$T/out" && ck ok || ck no "$2: $(tail -1 "$T/out")"; }; }
k=$(mk "$B" tools/zz-k.sh k); rec_write merge-check "$k" "$(tr_ "$k")" pass
md=$(mk "$B" docs/reports/zz-md.md "master moved"); git -C "$M" push -q origin "$md:refs/heads/master"
hm=$(git -C "$M" commit-tree "$(git -C "$M" merge-tree --write-tree "$k" "$md")" -p "$k" -p "$md" -m "merge master")
pr 14 "$hm" OPEN false master null
run 14 && merged "$hm" && grep -q "earlier tree $(tr_ "$k" | cut -c1-8) stands" "$T/out" && grep -qx '  docs/reports/zz-md.md' "$T/out" &&
  grep -q "^  tree $(tr_ "$k")" "$T/out" && grep -q 'public-tree check on .*: pass' "$T/out" && ck ok ||
  ck no "docs-only delta from a checked tree not merged, or its head's public-tree check not run: $(tail -1 "$T/out")"
B=$(master); k2=$(mk "$B" tools/zz-k2.sh k2); rec_write merge-check "$k2" "$(tr_ "$k2")" pass
x=$(mk "$k2" tools/zz-k2b.sh b); pr 15 "$x" OPEN false master null; refuse 15 "a non-docs delta from a checked tree" "$x"
x=$(mk "$(mk "$k2" tools/zz-k2c.sh c)" docs/reports/zz-k2c.md r); pr 15 "$x" OPEN false master null; refuse 15 "docs on top of an unchecked code change" "$x"
x=$(mk "$k2" docs/reports/zz-k2.md r); rec_write merge-check "$x" "$(tr_ "$x")" "FAIL: x"; pr 15 "$x" OPEN false master null
refuse 15 "a FAIL on the head's tree with an earlier pass" "$x"
for m in 100755 120000; do
  x=$(mk "$k2" docs/reports/zz-k2-$m.md "../STATUS.md" $m); pr 15 "$x" OPEN false master null; refuse 15 "a docs delta of mode $m" "$x"
done
k3=$(mk "$(mk "$B" docs/reports/zz-x.md x 100755)" tools/zz-k3.sh k3); rec_write merge-check "$k3" "$(tr_ "$k3")" pass
x=$(mk "$k3" docs/reports/zz-x.md x); pr 15 "$x" OPEN false master null; refuse 15 "a docs file's mode change 100755 to 100644" "$x"
f2=$(mk "$k2" docs/reports/zz-f.md a); rec_write merge-check "$f2" "$(tr_ "$f2")" "FAIL: x"
x=$(mk "$f2" docs/reports/zz-f.md b); pr 15 "$x" OPEN false master null; refuse 15 "a newer FAIL of an earlier tree over an older pass" "$x" "is a FAIL"
u=$(mk "$B" tools/zz-u.sh u); o=$(mk "$(mk "$B" docs/reports/zz-u.md other)" tools/zz-u.sh u)
[ "$(git -C "$M" diff --name-only "$o" "$u")" = docs/reports/zz-u.md ] || ck no "unrelated branch set-up"
git -C "$M" push -q origin "$o:refs/heads/zz-unrelated"; rec_write merge-check "$o" "$(tr_ "$o")" pass
pr 15 "$u" OPEN false master null; refuse 15 "a docs-only twin's record from an unrelated branch" "$u"
# a submodule move is never docs only, even with ignore = all in .gitmodules (Aram's review of #76, point 1)
printf '[submodule "zz-sub"]\n\tpath = zz-sub\n\turl = ./zz-sub\n\tignore = all\n' >"$M/.gitmodules"
B=$(master); s1=$(mk "$B" zz-sub x 160000); rec_write merge-check "$s1" "$(tr_ "$s1")" pass
x=$(mk "$(mk "$s1" zz-sub y 160000)" docs/reports/zz-s.md r)
(cd "$M" && docs_delta "$(tr_ "$s1")" "$(tr_ "$x")") >/dev/null && ck no "docs_delta hid a submodule move (ignore = all)" || ck ok
pr 16 "$x" OPEN false master null; refuse 16 "a submodule move behind a docs-only delta (ignore = all)" "$x"
git -C "$O" update-ref refs/heads/master "$s1"
x=$(mk "$(mk "$s1" zz-sub y 160000)" docs/reports/zz-s2.md r); pr 17 "$x" OPEN false master null
refuse 17 "a submodule move in a docs-only pull request (ignore = all)" "$x"
git -C "$O" update-ref refs/heads/master "$B"; rm -f "$M/.gitmodules"
# a file added under a docs-only path after the checked tree gets the public-tree check on the head (point 2)
B=$(master); k4=$(mk "$B" tools/zz-k4.sh k4); rec_write merge-check "$k4" "$(tr_ "$k4")" pass
x=$(mk "$k4" .github/ISSUE_TEMPLATE/key.pem "not a key"); pr 18 "$x" OPEN false master null
refuse 18 "a key.pem added by a docs-only delta after a passed check" "$x" "failed the public-tree check"
# a newer record with no time line, or a cut-off one, refuses rather than losing to an older pass (follow-up)
k5=$(mk "$(master)" tools/zz-k5.sh k5); rec_write merge-check "$k5" "$(tr_ "$k5")" pass
for e in '/^time /d' 's/^time .*/time 2026-12-1/' '/^result /d'; do
  f5=$(mk "$k5" docs/reports/zz-f5.md "$e"); rec_write merge-check "$f5" "$(tr_ "$f5")" "FAIL: x"; sed -i "$e" "$T/rec/$(tr_ "$f5").merge-check"
  x=$(mk "$f5" docs/reports/zz-f5.md b); pr 19 "$x" OPEN false master null; refuse 19 "a damaged newer record ($e) over an older pass" "$x" "no well-formed time or result"
done
# merges of master and a head that lacks it (tools/pr-check-prep.sh, records with base and head lines): the approval of
# the head stands when master moves, as nothing is pushed to the branch
B=$(master); git -C "$M" fetch -q origin master
# the test clone can't fetch the submodules: update = none makes the prep's submodule update skip them
git -C "$M" show master:.gitmodules >"$T/gm" && for sm in $(git config -f "$T/gm" --name-only --get-regexp '\.path$' | sed 's/^submodule\.//; s/\.path$//'); do
  git -C "$M" config "submodule.$sm.update" none; done
mt() { git -C "$M" fetch -q origin master && git -C "$M" merge-tree --write-tree origin/master "$1"; }
prep() { (cd "$M" && OPENPMR_WT=$T/wt OPENPMR_MCQ_QUEUE=$T/q tools/pr-check-prep.sh "$1") >"$T/out" 2>&1; }
mcrec() { local w=$T/wt/check-$1   # what tools/merge-check.sh records in check-N: M's tree, its parents as base and head
  REC_BASE=$(git -C "$w" rev-parse HEAD^1) REC_HEAD=$(git -C "$w" rev-parse HEAD^2) rec_write merge-check "$(git -C "$w" rev-parse HEAD)" "$(git -C "$w" rev-parse 'HEAD^{tree}')" "${2:-pass}"; }
pmerge() { local c; c=$(git -C "$M" commit-tree "$4" -p "$2" -p "$3" -m "test merge") && git -C "$M" push -q origin "+$c:refs/pull/$1/merge"; }
h20=$(mk "$B0" tools/zz-20.sh 20); pr 20 "$h20" OPEN false master null
prep 20 && w=$T/wt/check-20 && [ "$(git -C "$w" rev-parse HEAD)" = "$(git -C "$M" rev-parse refs/openpmr/check/20)" ] &&
  [ "$(git -C "$w" rev-parse 'HEAD^{tree}')" = "$(mt "$h20")" ] && [ "$(git -C "$w" rev-parse HEAD^1) $(git -C "$w" rev-parse HEAD^2)" = "$B $h20" ] &&
  [ "$(grep -cx check-20 "$T/q")" = 1 ] && ck ok || ck no "prep: worktree, ref or queue wrong: $(tail -1 "$T/out")"
prep 20 && grep -q 'queued already' "$T/out" && [ "$(grep -cx check-20 "$T/q")" = 1 ] && ck ok || ck no "prep run twice queued twice"
echo x >"$T/wt/check-20/zz-dirty"; prep 20 && ck no "prep moved a worktree with changes" || { grep -q 'has changes' "$T/out" && ck ok || ck no "prep dirty: $(tail -1 "$T/out")"; }
rm -f "$T/wt/check-20/zz-dirty"
x=$(mk "$B0" tools/zz-k.sh "not k"); pr 21 "$x" OPEN false master null
prep 21 && ck no "prep of a conflict passed" || { grep -q "doesn't merge cleanly" "$T/out" && ! grep -qx check-21 "$T/q" && ck ok || ck no "prep conflict: $(tail -1 "$T/out")"; }
run 21 && ck no "a conflict merged" || { grep -q "doesn't merge cleanly" "$T/out" && ck ok || ck no "conflict: $(tail -1 "$T/out")"; }
y=$(mk "$B0" tools/zz-21y.sh y); rec_write merge-check "$y" "$(mt "$y")" pass; MGBL=CONFLICTING pr 21 "$y" OPEN false master null
run 21 && ck no "gh's CONFLICTING merged" || { ! merged "$y" && grep -q "conflicts with master" "$T/out" && ck ok || ck no "CONFLICTING: $(tail -1 "$T/out")"; }
# GitHub's test merge must be of this master and a head lacking master, and agree with the local merge: a stale one
# is read again (OPENPMR_TM_TRIES reads), and refuses while it stays stale
pr 21 "$y" OPEN false master null; git -C "$M" rev-parse "$(master)^{tree}" >"$T/gh/tm-21"
run 21 && ck no "a fresh test merge of another tree merged" || { ! merged "$y" && grep -q "they disagree" "$T/out" && ck ok || ck no "fresh test merge: $(tail -1 "$T/out")"; }
rm -f "$T/gh/tm-21"; pmerge 21 "$(master)^1" "$y" "$(mt "$y")"; echo 100 >"$T/gh/stale-21"
run 21 && ck no "a test merge that stays stale merged" ||
  { ! merged "$y" && grep -q 'is still not of them after 3 reads' "$T/out" && ck ok || ck no "stale test merge: $(tail -1 "$T/out")"; }
pmerge 21 "$(master)^1" "$y" "$(mt "$y")"; echo 2 >"$T/gh/stale-21"
run 21 && merged "$y" && grep -q "has the local merge's tree" "$T/out" && ck ok || ck no "a test merge rebuilt on a later read: $(tail -1 "$T/out")"
rm -f "$T/gh/stale-21"
# the check of check-20 stands after a docs-only move of master (through its head line, with the public-tree check),
# and the head's approval of a code-owned path counts though the head lacks master
prep 20 >/dev/null; mcrec 20; tm20=$(git -C "$T/wt/check-20" rev-parse 'HEAD^{tree}')
md=$(mk "$(master)" docs/reports/zz-moved.md "master moved"); git -C "$M" push -q origin "$md:refs/heads/master"
[ "$(mt "$h20")" != "$tm20" ] && ck ok || ck no "set-up: master's move didn't change the merge tree"
timeout 300 bash -c 'cd "$1" && "$2" 20' _ "$M" "$P" >"$T/out" 2>&1 && merged "$h20" && grep -q "earlier tree ${tm20:0:8} stands" "$T/out" &&
  grep -qx '  docs/reports/zz-moved.md' "$T/out" && grep -q 'public-tree check on .*: pass' "$T/out" && [ "$(git -C "$O" rev-parse master^2)" = "$h20" ] &&
  [ "$(git -C "$O" rev-parse 'master^{tree}')" = "$(git -C "$O" merge-tree --write-tree master^1 "$h20")" ] && ck ok ||
  ck no "a check of master merged with the head not kept over a docs-only move: $(tail -1 "$T/out")"
h22=$(mk "$B0" uhsdr/mchf-eclipse/drivers/pmr171/pmr171_txswitch_glue.c "x22"); pr 22 "$h22" OPEN false master null
prep 22 >/dev/null; mcrec 22; refused 22 "a code-owned path on the head side with no approval" "$h22"
rv 22 "aramder APPROVED $h22"; run 22 && merged "$h22" && ck ok || ck no "an approval of a head without master not counted: $(tail -1 "$T/out")"
# master's own changes to an owned path (tools/merge-check.sh, merged above) need no approval on a head that lacks them
[ -n "$(git -C "$M" diff --name-only "$B0" "$(master)" -- tools/merge-check.sh)" ] || ck no "set-up: master never changed an owned path"
h23=$(mk "$B0" tools/zz-23.sh 23); pr 23 "$h23" OPEN false master null; rec_write merge-check "$h23" "$(mt "$h23")" pass
run 23 && merged "$h23" && ck ok || ck no "master's owned path asked for an approval: $(tail -1 "$T/out")"
# a code move of master after the check refuses; a record of the head's own tree only refuses
h24=$(mk "$B0" tools/zz-24.sh 24); pr 24 "$h24" OPEN false master null; prep 24 >/dev/null; mcrec 24
rec_write merge-check "$h24" "$(tr_ "$h24")" pass
mc=$(mk "$(master)" tools/zz-moved.sh "code moved"); git -C "$M" push -q origin "$mc:refs/heads/master"; refuse 24 "a check of master merged with the head after a code move of master" "$h24"
# a newer FAIL through a head line wins over an older pass; a FAIL of M's own tree refuses despite a pass
h25=$(mk "$B0" tools/zz-25.sh 25); pr 25 "$h25" OPEN false master null; prep 25 >/dev/null; mcrec 25
md=$(mk "$(master)" docs/reports/zz-m25.md a); git -C "$M" push -q origin "$md:refs/heads/master"; prep 25 >/dev/null; mcrec 25 "FAIL: x"
md=$(mk "$(master)" docs/reports/zz-m25.md b); git -C "$M" push -q origin "$md:refs/heads/master"; refuse 25 "a newer FAIL through a head line" "$h25" "is a FAIL"
prep 25 >/dev/null; mcrec 25 "FAIL: y"; refuse 25 "a FAIL of the merge tree itself" "$h25"
# a path list that can't be read refuses (an empty one would read as docs-only): git diff --name-only fails under a wrapper
mkdir -p "$T/bin2"; printf '#!/bin/bash\n[[ " $* " == *" diff -z --name-only "* ]] && exit 1\nexec %q "$@"\n' "$(command -v git)" >"$T/bin2/git"; chmod +x "$T/bin2/git"
h26=$(mk "$(master)" tools/zz-26.sh 26); pr 26 "$h26" OPEN false master null
(cd "$M" && PATH="$T/bin2:$PATH" "$P" 26) >"$T/out" 2>&1 && ck no "a failed path diff merged" ||
  { ! merged "$h26" && grep -q "changed paths of #26 can't be read" "$T/out" && ck ok || ck no "a failed path diff: $(tail -1 "$T/out")"; }
# a code-owned file changed on both sides since the merge base refuses, though the merge is clean and the head
# approved, until the head contains master
F=uhsdr/mchf-eclipse/drivers/pmr171/pmr171_txswitch_glue.c
b27=$(mk "$(master)" "$F" $'a\nb\nc\nd\ne\nf\ng'); git -C "$M" push -q origin "$b27:refs/heads/master"
m27=$(mk "$b27" "$F" $'A\nb\nc\nd\ne\nf\ng'); git -C "$M" push -q origin "$m27:refs/heads/master"
h27=$(mk "$b27" "$F" $'a\nb\nc\nd\ne\nf\nG'); pr 27 "$h27" OPEN false master null; rv 27 "aramder APPROVED $h27"; rec_write merge-check "$h27" "$(mt "$h27")" pass
[ "$(git -C "$M" show "$(mt "$h27"):$F" | tr -d '\n')" = AbcdefG ] || ck no "set-up: the two sides' changes don't merge"
run 27 && ck no "a code-owned file changed on both sides merged" ||
  { ! merged "$h27" && grep -q "both changed the code-owned path $F" "$T/out" && ck ok || ck no "both sides: $(tail -1 "$T/out")"; }
x27=$(git -C "$M" commit-tree "$(mt "$h27")" -p "$h27" -p "$m27" -m "merge master"); pr 27 "$x27" OPEN false master null
rv 27 "aramder APPROVED $x27"; rec_write merge-check "$x27" "$(mt "$x27")" pass
run 27 && merged "$x27" && ck ok || ck no "both sides' file, the head containing master and approved, not merged: $(tail -1 "$T/out")"
# a record's head line counts only for the head's own commits, not master's below its branch point, and only with
# a base line on master
h28=$(mk "$B0" tools/zz-28.sh 28); pr 28 "$h28" OPEN false master null; m28=$(mt "$h28")
c28=$(git -C "$M" commit-tree "$m28" -p "$(master)" -p "$h28" -m m28); d28=$(mk "$c28" docs/reports/zz-28.md x28)
REC_BASE=$(master) REC_HEAD=$B0 rec_write merge-check "$d28" "$(tr_ "$d28")" pass
refuse 28 "a record whose head line is master's commit below the branch point" "$h28"
REC_BASE=$h28 REC_HEAD=$h28 rec_write merge-check "$d28" "$(tr_ "$d28")" pass
refuse 28 "a record whose base line is not on master" "$h28"
REC_BASE=$(master) REC_HEAD=$h28 rec_write merge-check "$d28" "$(tr_ "$d28")" pass
timeout 300 bash -c 'cd "$1" && "$2" 28' _ "$M" "$P" >"$T/out" 2>&1 && merged "$h28" && grep -q "earlier tree $(tr_ "$d28" | cut -c1-8) stands" "$T/out" && ck ok ||
  ck no "a record of the head's own commit with its base on master not kept: $(tail -1 "$T/out")"
# GitHub's merge with a tree other than the checked one (the fake merges with gm-N's tree): caught after the merge
h29=$(mk "$(master)" tools/zz-29.sh 29); pr 29 "$h29" OPEN false master null; rec_write merge-check "$h29" "$(tr_ "$h29")" pass
git -C "$O" rev-parse 'master^{tree}' >"$T/gh/gm-29"
run 29 && ck no "GitHub's merge of another tree passed" || { merged "$h29" && grep -q "tree is not the checked tree" "$T/out" && ck ok || ck no "GitHub's merge differing: $(tail -1 "$T/out")"; }
rm -f "$T/gh/gm-29"
# master moving to a commit of the same tree before GitHub's merge: merged, and said so
h30=$(mk "$(master)" tools/zz-30.sh 30); pr 30 "$h30" OPEN false master null; rec_write merge-check "$h30" "$(tr_ "$h30")" pass
e30=$(git -C "$M" commit-tree "$(git -C "$O" rev-parse 'master^{tree}')" -p "$(master)" -m same); git -C "$M" push -q origin "$e30:refs/heads/zz-e30"
echo "$e30" >"$T/gh/move-master"
run 30 && merged "$h30" && grep -q 'master moved from .* to the same tree as checked' "$T/out" && ck ok || ck no "master moved to the same tree: $(tail -1 "$T/out")"
rm -f "$T/gh/move-master"
# the changed paths are the union of master..M and merge-base..head: each half alone misses an owned path
bs=$(master); m31=$(mk "$bs" "$F" same31); git -C "$M" push -q origin "$m31:refs/heads/master"
# the head's parent gets its own date: made in the same second as m31, it would be m31 itself, and the head would contain master
h31=$(mk "$(GIT_COMMITTER_DATE="@$(( $(date +%s) + 7 )) +0000" mk "$bs" "$F" same31)" tools/zz-31.sh 31); pr 31 "$h31" OPEN false master null; rec_write merge-check "$h31" "$(mt "$h31")" pass
refused 31 "an owned path the head changed as master did (only in merge-base..head)" "$h31"
mv_() { local idx=$T/idx t; rm -f "$idx"   # mv_ BASE OLD NEW: a commit on BASE that renames OLD to NEW
  GIT_INDEX_FILE=$idx git -C "$M" read-tree "$1" && GIT_INDEX_FILE=$idx git -C "$M" update-index --add --cacheinfo "100644,$(git -C "$M" rev-parse "$1:$2"),$3" &&
    GIT_INDEX_FILE=$idx git -C "$M" update-index --force-remove "$2" && t=$(GIT_INDEX_FILE=$idx git -C "$M" write-tree) && git -C "$M" commit-tree "$t" -p "$1" -m "mv $2"; }
L=$'1\n2\n3\n4\n5\n6\n7\n8\n9\n10'
b32=$(mk "$(master)" tools/zz-32.sh "$L"); git -C "$M" push -q origin "$b32:refs/heads/master"
m32=$(mv_ "$b32" tools/zz-32.sh firmware/txswitch/zz-32.c); git -C "$M" push -q origin "$m32:refs/heads/master"
h32=$(mk "$b32" tools/zz-32.sh "${L/10/ten}"); pr 32 "$h32" OPEN false master null; rec_write merge-check "$h32" "$(mt "$h32")" pass
[ "$(git -C "$M" show "$(mt "$h32"):firmware/txswitch/zz-32.c" | tail -1)" = ten ] || ck no "set-up: master's rename didn't carry the head's change"
refused 32 "an owned path only master's rename brings in (only in master..M)" "$h32"
# doc-pr.sh
D="$M/tools/doc-pr.sh"
(cd "$M" && "$D" "Bad" tools/pr-merge.sh) >"$T/out" 2>&1 && ck no "doc-pr took a tool" || { grep -q 'not on the docs-only list' "$T/out" && ck ok || ck no "doc-pr tool: $(tail -1 "$T/out")"; }
(cd "$M" && "$D" "Nothing" STATUS.md) >"$T/out" 2>&1 && ck no "doc-pr with no change passed" || { grep -q 'no change' "$T/out" && ck ok || ck no "doc-pr no change: $(tail -1 "$T/out")"; }
# doc-pr.sh checks the files before its (public) push: a key or a NUL byte stops it, with nothing pushed or opened
nb=$(git -C "$O" for-each-ref 'refs/heads/docs-*' | grep -c .); nc=$(grep -c '^pr create' "$T/gh/calls")
for bad in key nul; do
  git -C "$M" show origin/master:STATUS.md >"$M/STATUS.md"
  if [ $bad = key ]; then printf -- '-----BEGIN OPENSSH PRIV%s KEY-----\n' ATE >>"$M/STATUS.md"; else printf 'a\000b\n' >>"$M/STATUS.md"; fi
  (cd "$M" && "$D" "Bad $bad" STATUS.md) >"$T/out" 2>&1 && ck no "doc-pr pushed a $bad" ||
    { grep -qE 'looks like a key|not UTF-8 text' "$T/out" && ! grep -q 'BEGIN' "$T/out" && [ "$(git -C "$O" for-each-ref 'refs/heads/docs-*' | grep -c .)" = "$nb" ] &&
      [ "$(grep -c '^pr create' "$T/gh/calls")" = "$nc" ] && ck ok || ck no "doc-pr $bad: $(tail -1 "$T/out" | cut -c1-100)"; }
done
git -C "$M" fetch -q origin master; git -C "$M" show origin/master:STATUS.md >"$M/STATUS.md"; echo "status line from the test" >>"$M/STATUS.md"
(cd "$M" && timeout 300 "$D" "Status: test line" STATUS.md) >"$T/out" 2>&1 && [ "$(git -C "$O" show master:STATUS.md | tail -1)" = "status line from the test" ] &&
  [ "$(git -C "$O" log -1 --format=%s master^2)" = "Status: test line" ] && git -C "$O" rev-parse -q --verify "refs/heads/$(grep -o 'docs-status-test-line-[0-9-]*' "$T/out" | head -1)" >/dev/null &&
  ck ok || ck no "doc-pr not merged: $(tail -2 "$T/out" | tr '\n' ' ')"
# merge-push-guard.sh (the pre-push hook): a push of master carrying a merge
G="$M/tools/merge-push-guard.sh"
B=$(master); a=$(mk "$B" tools/zz-a.sh a); mg=$(git -C "$M" commit-tree "$(git -C "$M" rev-parse "$a^{tree}")" -p "$B" -p "$a" -m merge)
top=$(mk "$mg" STATUS.md "after the merge")
hook() { local b=master; [ "${4:-main}" = fork ] && b=pmr171; (cd "$M" && echo "refs/heads/$b $1 refs/heads/$b $2" | OPENPMR_CHECKS=$3 "$G" "${4:-main}" origin url) >"$T/out" 2>&1; }
mkdir -p "$T/rec2"
hook "$top" "$B" "$T/rec2" && ck no "guard passed a merge with no record" || ck ok
OPENPMR_CHECKS=$T/rec2 rec_write merge-check "$mg" "$(git -C "$M" rev-parse "$mg^{tree}")" "FAIL: x"
hook "$top" "$B" "$T/rec2" && ck no "guard passed on a failing record" || ck ok
OPENPMR_CHECKS=$T/rec2 rec_write merge-check "$mg" "$(git -C "$M" rev-parse "$mg^{tree}")" pass
hook "$top" "$B" "$T/rec2" && ck ok || ck no "guard refused a checked merge: $(tail -1 "$T/out")"
hook "$a" "$B" "$T/rec2" && ck ok || ck no "guard refused a push with no merge"
hook "$top" "$B" "$T/rec2" fork && ck no "fork side passed a merge" || ck ok
mg2=$(git -C "$M" commit-tree "$(git -C "$M" rev-parse "$top^{tree}")" -p "$top" -p "$a" -m merge2)
hook "$mg2" "$B" "$T/rec2" && ck no "guard passed a merge newer than the check" || ck ok
echo "pr-merge tests: $pass passed, $fail failed"
[ "$fail" = 0 ]
