#!/usr/bin/env bash
# Test of tools/release-files.sh under $CLAUDE_JOB_DIR/tmp/rt-files: 2 passes, 10 refusals, and 2 refusals writing nothing.
set -u
ROOT=$(cd "$(dirname "$0")/.." && pwd -P)
T="${CLAUDE_JOB_DIR:?}/tmp/rt-files"; rm -rf "${T:?}"; mkdir -p "$T"
S="$ROOT/tools/release-files.sh"
mk() { rm -rf "${T:?}/$1"; mkdir -p "$T/$1"; head -c 100000 /dev/urandom > "$T/$1/FW-NEW.bin"; cp -a "$T/src" "$T/$1/source"; }
"$ROOT/tools/source-archive.sh" HEAD "$T/src" >/dev/null 2>&1 || { echo "source-archive failed"; exit 9; }
pass=0; fail=0; ck() { if [ "$1" = ok ]; then pass=$((pass+1)); else fail=$((fail+1)); echo "FAIL: $2"; fi; }
mk good; "$S" "$T/good" >/dev/null 2>&1 && [ "$(ls "$T/good/out" | wc -l)" = 3 ] && (cd "$T/good/out" && sha256sum -c SHA256SUMS >/dev/null && [ "$(wc -l < SHA256SUMS)" = 2 ]) && ck ok || ck no "pass"
"$S" "$T/good" >/dev/null 2>&1 && ck no "out exists accepted" || ck ok
mk a; rm "$T/a/FW-NEW.bin"; "$S" "$T/a" >/dev/null 2>&1 && ck no "missing image" || ck ok
mk b; rm "$T/b/source/pmr171-open-source-"*.tar.gz; "$S" "$T/b" >/dev/null 2>&1 && ck no "missing archive" || ck ok
mk c; echo x > "$T/c/source/extra.txt"; "$S" "$T/c" >/dev/null 2>&1 && ck no "extra file" || ck ok
mk f; cp "$T/f/source/pmr171-open-source-"*.tar.gz "$T/f/source/pmr171-uhsdr-0123456789.tar.gz"; "$S" "$T/f" >/dev/null 2>&1 && ck no "a separate fork archive accepted" || ck ok
mk d; head -c 1441793 /dev/zero > "$T/d/FW-NEW.bin"; "$S" --past-9 "$T/d" >/dev/null 2>&1 && ck no "oversize" || ck ok
[ ! -e "$T/d/out" ] && ck ok || ck no "refusal left out/"
"$S" "$ROOT/rt-inside-repo" >/dev/null 2>&1 && ck no "inside repo accepted" || ck ok
mk h; printf 'PMR171 UNKNOWN BOARD TEST IMAGE\0' >> "$T/h/FW-NEW.bin"; "$S" "$T/h" 2>&1 | grep -q 'unknown-board test image' && [ ! -e "$T/h/out" ] && ck ok || ck no "the unknown-board test image accepted"
mk i; printf 'PMR171 VUHF BENCH TEST IMAGE\0' >> "$T/i/FW-NEW.bin"; "$S" "$T/i" 2>&1 | grep -q 'V/UHF bench image' && [ ! -e "$T/i/out" ] && ck ok || ck no "the V/UHF bench image accepted"
mk g; head -c 1179649 /dev/zero > "$T/g/FW-NEW.bin"; o=$("$S" "$T/g" 2>&1) && ck no "past sector 9 without --past-9" || { grep -q "past sector 9" <<<"$o" && ck ok || ck no "past sector 9: another reason"; }
[ ! -e "$T/g/out" ] && ck ok || ck no "the sector-9 refusal left out/"
mk e; head -c 1441792 /dev/zero > "$T/e/FW-NEW.bin"; o=$("$S" --past-9 "$T/e" 2>&1) && grep -q "needs the release that moves its settings first" <<<"$o" && ck ok || ck no "1441792 refused, or no word on old settings"
echo "release-files tests: $pass passed, $fail failed"; rm -rf "${T:?}"; [ "$fail" = 0 ]
