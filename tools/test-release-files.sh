#!/usr/bin/env bash
# Test of tools/release-files.sh under $CLAUDE_JOB_DIR/tmp/rt-files: 1 pass, 6 refusals.
set -u
ROOT=$(cd "$(dirname "$0")/.." && pwd -P)
T="${CLAUDE_JOB_DIR:?}/tmp/rt-files"; rm -rf "${T:?}"; mkdir -p "$T"
S="$ROOT/tools/release-files.sh"
mk() { rm -rf "${T:?}/$1"; mkdir -p "$T/$1"; head -c 100000 /dev/urandom > "$T/$1/FW-NEW.bin"; cp -a "$T/src" "$T/$1/source"; }
"$ROOT/tools/source-archive.sh" HEAD HEAD "$T/src" >/dev/null 2>&1 || { echo "source-archive failed"; exit 9; }
pass=0; fail=0; ck() { if [ "$1" = ok ]; then pass=$((pass+1)); else fail=$((fail+1)); echo "FAIL: $2"; fi; }
mk good; "$S" "$T/good" >/dev/null 2>&1 && [ "$(ls "$T/good/out" | wc -l)" = 4 ] && (cd "$T/good/out" && sha256sum -c SHA256SUMS >/dev/null && [ "$(wc -l < SHA256SUMS)" = 3 ]) && ck ok || ck no "pass"
"$S" "$T/good" >/dev/null 2>&1 && ck no "out exists accepted" || ck ok
mk a; rm "$T/a/FW-NEW.bin"; "$S" "$T/a" >/dev/null 2>&1 && ck no "missing image" || ck ok
mk b; rm "$T/b/source/pmr171-uhsdr-"*.tar.gz; "$S" "$T/b" >/dev/null 2>&1 && ck no "missing archive" || ck ok
mk c; echo x > "$T/c/source/extra.txt"; "$S" "$T/c" >/dev/null 2>&1 && ck no "extra file" || ck ok
mk d; head -c 1703936 /dev/zero > "$T/d/FW-NEW.bin"; "$S" "$T/d" >/dev/null 2>&1 && ck no "oversize" || ck ok
[ ! -e "$T/d/out" ] && ck ok || ck no "refusal left out/"
"$S" "$ROOT/rt-inside-repo" >/dev/null 2>&1 && ck no "inside repo accepted" || ck ok
mk e; head -c 1703935 /dev/zero > "$T/e/FW-NEW.bin"; "$S" "$T/e" >/dev/null 2>&1 && ck ok || ck no "1703935 refused"
echo "release-files tests: $pass passed, $fail failed"; rm -rf "${T:?}"; [ "$fail" = 0 ]
