#!/usr/bin/env bash
# Test of tools/release-version.sh in throwaway clones under $CLAUDE_JOB_DIR/tmp/rt-version.
set -u
ROOT=$(cd "$(dirname "$0")/.." && pwd -P)
T="${CLAUDE_JOB_DIR:?}/tmp/rt-version"; rm -rf "${T:?}"; mkdir -p "$T"
git clone -q --local "$ROOT" "$T/m" || exit 9
cp "$ROOT/tools/release-version.sh" "$T/m/tools/"
git -C "$T/m" config user.name t; git -C "$T/m" config user.email t@t
S="$T/m/tools/release-version.sh"; H="$T/m/uhsdr/mchf-eclipse/drivers/pmr171/pmr171_release.h"
pass=0; fail=0; ck() { if [ "$1" = ok ]; then pass=$((pass+1)); else fail=$((fail+1)); echo "FAIL: $2"; fi; }
# a fixture, not the live changelog and name: no CHANGELOG.md, a name the tests never use
rm -f "$T/m/CHANGELOG.md"; sed -i 's/^#define PMR171_RELEASE_NAME "[^"]*"$/#define PMR171_RELEASE_NAME "0.0"/' "$H"
for bad in "1" "1.0-" "v1.0-beta1" "1.0-beta1;x" "1.0-beta1-test" "" "1.0-beta1 x"; do
  "$S" "$bad" >/dev/null 2>&1 && ck no "bad name accepted: '$bad'" || ck ok; done
[ ! -e "$T/m/CHANGELOG.md" ] && ! grep -q 'beta1' "$H" && ck ok || ck no "refusals wrote files"
"$S" 1.0-beta1 >/dev/null 2>&1 && ck ok || ck no "good name refused"
grep -q '#define PMR171_RELEASE_NAME "1.0-beta1"' "$H" && ck ok || ck no "define"
grep -q '^#define PMR171_TX_LOCK_DEFAULT 0 ' "$H" && ck ok || ck no "TX Lock off by default in a release"
grep -q '^#define PMR171_FIRMWARE_TITLE ' "$H" && grep -q '^#define PMR171_PROJECT_URL ' "$H" && ck ok || ck no "the title and link lines kept"
head -n1 "$T/m/CHANGELOG.md" | grep -qx '# Changelog' && sed -n 3p "$T/m/CHANGELOG.md" | grep -qx "## 1.0-beta1 - $(date -u +%Y-%m-%d)" && ck ok || ck no "entry head"
grep -q '^- Merge ' "$T/m/CHANGELOG.md" && ck ok || ck no "no merge subjects"
"$S" 1.0-beta1 >/dev/null 2>&1 && ck no "repeat accepted" || ck ok
"$S" 1.0-beta2 nosuchref >/dev/null 2>&1 && ck no "bad since accepted" || ck ok
git -C "$T/m" tag t0 HEAD~3
"$S" 1.0-beta1-test.2 >/dev/null 2>&1 && ck ok || ck no "test name with tag"
grep -q '^#define PMR171_TX_LOCK_DEFAULT 1 ' "$H" && ck ok || ck no "TX Lock on by default in a test build"
sed -n 3,6p "$T/m/CHANGELOG.md" | grep -q 'since t0' && sed -n 3p "$T/m/CHANGELOG.md" | grep -q 'test.2' && ck ok || ck no "default since = last tag"
grep -c '^## ' "$T/m/CHANGELOG.md" | grep -qx 2 && ck ok || ck no "two entries"
# a "Not released yet" section becomes the entry and keeps its text
printf '# Changelog\n\n## Not released yet\n\n- a waiting change\n\n## 0.9 - 2026-01-01\n\n- old\n' > "$T/m/CHANGELOG.md"
"$S" 0.9-rc1 >/dev/null 2>&1 && ck ok || ck no "name refused with a waiting section"
sed -n 3p "$T/m/CHANGELOG.md" | grep -qx "## 0.9-rc1 - $(date -u +%Y-%m-%d)" && ! grep -q '^## Not released yet' "$T/m/CHANGELOG.md" && ck ok || ck no "waiting section heading replaced"
awk '/^## 0.9-rc1/{a=NR} /^- a waiting change$/{b=NR} /^## 0.9 -/{c=NR} END{exit !(a && a<b && b<c)}' "$T/m/CHANGELOG.md" && ck ok || ck no "waiting text kept in the entry"
grep -c '^## ' "$T/m/CHANGELOG.md" | grep -qx 2 && ck ok || ck no "waiting: two entries"
# first parent: a branch's own merge of master is left out of the list
g() { git -C "$T/m" "$@" >/dev/null 2>&1; }
base=$(git -C "$T/m" rev-parse HEAD); main=$(git -C "$T/m" symbolic-ref --short HEAD)
g checkout -b side && g commit --allow-empty -m s1 && g checkout "$main" && g commit --allow-empty -m m1 \
  && g checkout side && g merge --no-ff -m "Merge master into side" "$main" && g checkout "$main" \
  && g merge --no-ff -m "Merge pull request #1 from x/side" side && ck ok || ck no "first-parent fixture"
printf '# Changelog\n' > "$T/m/CHANGELOG.md"
"$S" 0.9-rc2 "$base" >/dev/null 2>&1 && ck ok || ck no "name refused (first parent)"
grep -qx -- '- Merge pull request #1 from x/side' "$T/m/CHANGELOG.md" && ! grep -q 'Merge master into side' "$T/m/CHANGELOG.md" && ck ok || ck no "first-parent list"
echo "release-version tests: $pass passed, $fail failed"; rm -rf "${T:?}"; [ "$fail" = 0 ]
