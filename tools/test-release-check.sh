#!/usr/bin/env bash
# Tests of tools/release-tag-check.sh (clones, a throwaway tag) and tools/public-tree-check.sh (an
# extracted archive) under $CLAUDE_JOB_DIR/tmp/rt-check. Never tags a real repository.
set -u
ROOT=$(cd "$(dirname "$0")/.." && pwd -P)
T="${CLAUDE_JOB_DIR:?}/tmp/rt-check"; rm -rf "${T:?}"; mkdir -p "$T"
pass=0; fail=0; ck() { if [ "$1" = ok ]; then pass=$((pass+1)); else fail=$((fail+1)); echo "FAIL: $2"; fi; }
git clone -q --local "$ROOT" "$T/m" && git clone -q --local "$ROOT/uhsdr" "$T/m/uhsdr" || exit 9
cp "$ROOT"/tools/release-tag-check.sh "$T/m/tools/"
for r in "$T/m" "$T/m/uhsdr"; do git -C "$r" config user.name t; git -C "$r" config user.email t@t; done
S="$T/m/tools/release-tag-check.sh"
o=$("$S" rc-t 2>&1) && ck no "missing tag passed" || { ck ok; echo "$o" | grep -q 'git -C .*tag -a rc-t' && ck ok || ck no "commands not printed"; }
git -C "$T/m" tag rc-t; git -C "$T/m/uhsdr" tag -a rc-t -m rc-t
"$S" rc-t >/dev/null 2>&1 && ck no "lightweight tag passed" || ck ok
git -C "$T/m" tag -d rc-t >/dev/null; git -C "$T/m" tag -a rc-t -m rc-t
"$S" rc-t >/dev/null 2>&1 && ck ok || ck no "good tags refused"
echo x > "$T/m/dirty"; "$S" rc-t >/dev/null 2>&1 && ck no "dirty passed" || ck ok; rm "$T/m/dirty"
git -C "$T/m" commit -q --allow-empty -m local; "$S" rc-t >/dev/null 2>&1 && ck no "unpushed/moved passed" || ck ok
git -C "$T/m" reset -q --hard rc-t; "$S" -x >/dev/null 2>&1 && ck no "dash name passed" || ck ok
"$ROOT/tools/source-archive.sh" HEAD HEAD "$T/src" >/dev/null 2>&1 || { echo "source-archive failed"; exit 9; }
mkdir "$T/pub"; tar -xzf "$T"/src/pmr171-open-source-*.tar.gz -C "$T/pub" --strip-components=1
P="$ROOT/tools/public-tree-check.sh"
"$P" HEAD "$T/pub" >/dev/null 2>&1 && ck ok || ck no "extracted archive failed"
mkdir -p "$T/pub/.git"; echo z > "$T/pub/.git/x"; "$P" HEAD "$T/pub" >/dev/null 2>&1 && ck ok || ck no ".git not ignored"
echo y > "$T/pub/EXTRA.txt"; echo q >> "$T/pub/tools/source-archive.sh"; mkdir -p "$T/pub/docs/reports"; echo r > "$T/pub/docs/reports/leak.md"; rm "$T/pub/tools/build-uhsdr.sh"
o=$("$P" HEAD "$T/pub" 2>&1) && ck no "differences passed" || ck ok
for w in "added:   EXTRA.txt" "changed: tools/source-archive.sh" "added:   docs/reports/leak.md" "missing: tools/build-uhsdr.sh"; do echo "$o" | grep -qF "$w" && ck ok || { ck no "not listed: $w"; echo "$o"; }; done
echo "release-check tests: $pass passed, $fail failed"; rm -rf "${T:?}"; [ "$fail" = 0 ]
