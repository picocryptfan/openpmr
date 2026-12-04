#!/usr/bin/env bash
# Test of tools/release-version.sh in throwaway clones under $CLAUDE_JOB_DIR/tmp/rt-version.
set -u
ROOT=$(cd "$(dirname "$0")/.." && pwd -P)
T="${CLAUDE_JOB_DIR:?}/tmp/rt-version"; rm -rf "${T:?}"; mkdir -p "$T"
git clone -q --local "$ROOT" "$T/m" && git clone -q --local "$ROOT/uhsdr" "$T/m/uhsdr" || exit 9
cp "$ROOT/tools/release-version.sh" "$T/m/tools/"
for r in "$T/m" "$T/m/uhsdr"; do git -C "$r" config user.name t; git -C "$r" config user.email t@t; done
S="$T/m/tools/release-version.sh"; H="$T/m/uhsdr/mchf-eclipse/drivers/pmr171/pmr171_release.h"
pass=0; fail=0; ck() { if [ "$1" = ok ]; then pass=$((pass+1)); else fail=$((fail+1)); echo "FAIL: $2"; fi; }
for bad in "1" "1.0-" "v1.0-beta1" "1.0-beta1;x" "1.0-beta1-test" "" "1.0-beta1 x"; do
  "$S" "$bad" >/dev/null 2>&1 && ck no "bad name accepted: '$bad'" || ck ok; done
[ ! -e "$T/m/CHANGELOG.md" ] && ! grep -q 'beta1' "$H" && ck ok || ck no "refusals wrote files"
"$S" 1.0-beta1 >/dev/null 2>&1 && ck ok || ck no "good name refused"
grep -q '#define PMR171_RELEASE_NAME "1.0-beta1"' "$H" && ck ok || ck no "define"
grep -q '^#define PMR171_FIRMWARE_TITLE ' "$H" && grep -q '^#define PMR171_PROJECT_URL ' "$H" && ck ok || ck no "the title and link lines kept"
head -n1 "$T/m/CHANGELOG.md" | grep -qx '# Changelog' && sed -n 3p "$T/m/CHANGELOG.md" | grep -qx "## 1.0-beta1 - $(date -u +%Y-%m-%d)" && ck ok || ck no "entry head"
grep -q '^- Merge ' "$T/m/CHANGELOG.md" && ck ok || ck no "no merge subjects"
"$S" 1.0-beta1 >/dev/null 2>&1 && ck no "repeat accepted" || ck ok
"$S" 1.0-beta2 nosuchref >/dev/null 2>&1 && ck no "bad since accepted" || ck ok
git -C "$T/m" tag t0 HEAD~3; git -C "$T/m/uhsdr" tag t0 HEAD~3
"$S" 1.0-beta1-test.2 >/dev/null 2>&1 && ck ok || ck no "test name with tag"
sed -n 3,6p "$T/m/CHANGELOG.md" | grep -q 'since t0' && sed -n 3p "$T/m/CHANGELOG.md" | grep -q 'test.2' && ck ok || ck no "default since = last tag"
grep -c '^## ' "$T/m/CHANGELOG.md" | grep -qx 2 && ck ok || ck no "two entries"
echo "release-version tests: $pass passed, $fail failed"; rm -rf "${T:?}"; [ "$fail" = 0 ]
