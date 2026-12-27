#!/usr/bin/env bash
# Test of tools/release-files.sh under $CLAUDE_JOB_DIR/tmp/rt-files: 3 passes, 9 refusals and one for each test image, and 2 refusals writing nothing.
set -u
ROOT=$(cd "$(dirname "$0")/.." && pwd -P)
T="${CLAUDE_JOB_DIR:?}/tmp/rt-files"; rm -rf "${T:?}"; mkdir -p "$T"
S="$ROOT/tools/release-files.sh"
rel=$(sed -n 's/^#define PMR171_RELEASE_NAME "\(.*\)"$/\1/p' "$ROOT/uhsdr/mchf-eclipse/drivers/pmr171/pmr171_release.h")
mk() { rm -rf "${T:?}/$1"; mkdir -p "$T/$1"; { head -c 100000 /dev/urandom; printf '\0%s\0' "$rel"; } > "$T/$1/FW-NEW.bin"; cp -a "$T/src" "$T/$1/source"; }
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
while IFS=$'\t' read -r text what; do case $text in ''|'#'*) continue ;; esac
  mk h; printf '%s\0' "$text" >> "$T/h/FW-NEW.bin"; "$S" "$T/h" 2>&1 | grep -qF "refused: FW-NEW.bin is $what" && [ ! -e "$T/h/out" ] && ck ok || ck no "$text accepted"
done < "$ROOT/tools/test-images.txt"
mk j; head -c 100000 /dev/zero > "$T/j/FW-NEW.bin"; printf 'dev-%s-x\0' "$rel" >> "$T/j/FW-NEW.bin"; "$S" "$T/j" 2>&1 | grep -qF "doesn't hold the release name $rel" && [ ! -e "$T/j/out" ] && ck ok || ck no "an image without the release name accepted"
mk g; head -c 1179649 /dev/zero > "$T/g/FW-NEW.bin"; o=$("$S" "$T/g" 2>&1) && ck no "past sector 9 without --past-9" || { grep -q "past sector 9, and has no OpenPMR model mark" <<<"$o" && ck ok || ck no "past sector 9: another reason"; }
[ ! -e "$T/g/out" ] && ck ok || ck no "the sector-9 refusal left out/"
# our own image (the mark in vector word 7) goes without the flag, but not from a tree with PAST_9=0
mk i; { head -c 28 /dev/zero; printf '\100OPM\0%s\0' "$rel"; head -c 1179617 /dev/zero; } > "$T/i/FW-NEW.bin"
mkdir "$T/tools"; cp "$S" "$T/tools/"; sed 's/^PAST_9=1$/PAST_9=0/' "$ROOT/tools/check-pmr171-layout.sh" > "$T/tools/check-pmr171-layout.sh"
o=$("$T/tools/release-files.sh" "$T/i" 2>&1) && ck no "PAST_9=0 took an image past sector 9" || { grep -q "no image of this tree may go" <<<"$o" && [ ! -e "$T/i/out" ] && ck ok || ck no "PAST_9=0: another reason"; }
o=$("$S" "$T/i" 2>&1) && grep -q "1.0-beta1-test.15 or later" <<<"$o" && ck ok || ck no "our image past sector 9 refused without --past-9"
mk e; { printf '%s\0' "$rel"; head -c 1441792 /dev/zero; } | head -c 1441792 > "$T/e/FW-NEW.bin"; o=$("$S" --past-9 "$T/e" 2>&1) && grep -q "needs the release that moves its settings first (1.0-beta1-test.14 or test.15)" <<<"$o" && ck ok || ck no "1441792 refused, or no word on old settings"
echo "release-files tests: $pass passed, $fail failed"; rm -rf "${T:?}"; [ "$fail" = 0 ]
