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
cp "$ROOT"/tools/{pr-merge,doc-pr,check-record,merge-push-guard,source-archive,public-tree-check}.sh "$M/tools/"
git -C "$M" config user.name t; git -C "$M" config user.email t@t
mkdir -p "$T/tmpd"; export OPENPMR_CHECKS=$T/rec PATH="$T/bin:$PATH" FAKE=$T/gh O TMPDIR=$T/tmpd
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
  "pr view") out "$FAKE/pr-$3.json" ;;
  "pr merge")
    n=$3; sha=$(jq -r .headRefOid "$FAKE/pr-$n.json")
    [[ " $* " == *" --merge "* && " $* " == *" --match-head-commit $sha "* ]] || { echo "fake: bad merge args" >&2; exit 1; }
    [ "$(git -C "$O" rev-parse "refs/pull/$n/head")" = "$sha" ] || { echo "fake: head moved" >&2; exit 1; }
    if [ -s "$FAKE/move-master" ]; then   # another pull request merged first: master moves to the commit named there
      git -C "$O" update-ref refs/heads/master "$(cat "$FAKE/move-master")" || exit 1
    fi
    t=$(git -C "$O" merge-tree --write-tree master "$sha") || exit 1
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
    '{state: $s, isDraft: $d, baseRefName: $b, headRefOid: $h, reviewDecision: (if $r == "null" then null else $r end),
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
run 2 && ck no "head without master merged" || { grep -q "doesn't contain origin/master" "$T/out" && ck ok || ck no "stale head: $(tail -1 "$T/out")"; }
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
