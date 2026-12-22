#!/usr/bin/env bash
# Test of tools/daily-release.sh --dry-run under $CLAUDE_JOB_DIR/tmp/r2-daily, in a throwaway clone of this
# repository, uhsdr/ inside (committed state only): 4 passes, 10 refusals (the previous notes naming an unknown commit counts as one). Never builds; never a real run.
set -u
ROOT=$(cd "$(dirname "$0")/.." && pwd -P)
T="${CLAUDE_JOB_DIR:?}/tmp/r2-daily"; rm -rf "${T:?}"; mkdir -p "$T/o"
git clone -q --local "$ROOT" "$T/m" || { echo "clone failed"; exit 9; }
M=$T/m; S=$M/tools/daily-release.sh
mh=$(git -C "$M" rev-parse HEAD)
# the record's lines as tools/merge-check.sh writes them: the lock, the start, the checked commit, ..., result, record, DONE
mc() { local h=${2:-$mh}; mkdir -p "$M/build"; printf 'builds outside the check wait for it: yes\nstart 06:00Z %s subject\nchecked commit %s tree %s\nflash free\nresult %s\nrecord x\nDONE 06:09Z\n' "${h:0:8}" "$h" "$(printf 'b%.0s' {1..40})" "${1:-pass}" > "$M/build/merge-check.txt"; }
pass=0; fail=0; ck() { if [ "$1" = ok ]; then pass=$((pass+1)); else fail=$((fail+1)); echo "FAIL: $2"; fi; }
run() { "$S" --dry-run "$@" 2>&1; }
mc; out=$(run 1.0-beta1 "$T/o"); rc=$?
[ $rc = 0 ] && [ "$(grep -c '^would run: tools/' <<<"$out")" = 4 ] && grep -q '^NOT DONE' <<<"$out" && grep -q '^  D3' <<<"$out" && grep -q '^  D4' <<<"$out" && ck ok || ck no "dry run pass ($rc)"
[ ! -e "$T/o/1.0-beta1" ] && ck ok || ck no "dry run wrote OUTROOT/NAME"
# previous notes: the newest names its commits; the range starts at the parent of the newest merge
mm=$(git -C "$M" log --merges -1 --format=%H); pm=$(git -C "$M" rev-parse "$mm^1"); sub=$(git -C "$M" log -1 --format=%s "$mm")
mkdir -p "$T/o/prev"; printf -- '- main %s\n' "$pm" > "$T/o/prev/notes.md"
out=$(run 1.0-beta2 "$T/o"); grep -qF -- "- $sub: tried on the radio | not tried" <<<"$out" && ck ok || ck no "notes since the last daily"
printf -- '- main %s\n' "$mh" > "$T/o/prev/notes.md"; out=$(run 1.0-beta2 "$T/o"); grep -q '^- (none)' <<<"$out" && ck ok || ck no "no merges since"
printf -- '- main %s\n' "$(printf '0%.0s' {1..40})" > "$T/o/prev/notes.md"
out=$(run 1.0-beta2 "$T/o"); [ $? = 2 ] && grep -q 'names a main commit' <<<"$out" && ck ok || ck no "unknown previous commit"
rm -rf "${T:?}/o/prev"
refuse() { out=$("$S" --dry-run "$@" 2>&1); [ $? = 2 ] && grep -q "^refused: .*$EXP" <<<"$out" && ck ok || ck no "refusal: $EXP"; }
EXP="bad name"; refuse 1.0-final "$T/o"
mkdir "$T/o/1.0-beta3"; EXP="exists"; refuse 1.0-beta3 "$T/o"
EXP="inside a repository"; refuse 1.0-beta4 "$M/rt-out"
mc FAIL; EXP="did not pass"; refuse 1.0-beta4 "$T/o"
mc; sed -i '$d' "$M/build/merge-check.txt"; EXP="not finished"; refuse 1.0-beta4 "$T/o"
mc pass "$(printf 'a%.0s' {1..40})"; EXP="names main"; refuse 1.0-beta4 "$T/o"
mc; rm "$M/build/merge-check.txt"; EXP="no .*merge-check.txt"; refuse 1.0-beta4 "$T/o"
mc; echo x >> "$M/uhsdr/README.md"; EXP="uncommitted"; refuse 1.0-beta4 "$T/o"; git -C "$M" checkout -q -- uhsdr/README.md
git -C "$M" -c user.name=t -c user.email=t@t commit -q --allow-empty -m local; mh=$(git -C "$M" rev-parse HEAD); mc
EXP="not pushed"; refuse 1.0-beta4 "$T/o"
echo "daily-release tests: $pass passed, $fail failed"; rm -rf "${T:?}"; [ "$fail" = 0 ]
