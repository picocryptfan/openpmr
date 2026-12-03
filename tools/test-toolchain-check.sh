#!/usr/bin/env bash
# Test of tools/toolchain-check.sh under $CLAUDE_JOB_DIR/tmp/r2-tc: 1 pass, 5 refusals or differences. Never edits the real pin.
set -u
ROOT=$(cd "$(dirname "$0")/.." && pwd -P)
T="${CLAUDE_JOB_DIR:?}/tmp/r2-tc"; rm -rf "${T:?}"; mkdir -p "$T"
S="$ROOT/tools/toolchain-check.sh"; P="$ROOT/tools/toolchain.txt"
pass=0; fail=0; ck() { if [ "$1" = ok ]; then pass=$((pass+1)); else fail=$((fail+1)); echo "FAIL: $2"; fi; }
"$S" 2>&1 | tail -n1 | grep -q '^toolchain: ok' && ck ok || ck no "pass"
sed '5s/^\(sha256 \)./\1X/' "$P" > "$T/h.txt"
out=$("$S" "$T/h.txt" 2>&1); rc=$?; [ $rc = 1 ] && printf '%s\n' "$out" | grep -q '^differs: cc1plus' && ck ok || ck no "one hash changed"
sed '2s/ .*/ arm-none-eabi-binutils 1.0-1/;2s/^pkg arm-none-eabi-binutils arm/pkg arm/' "$P" > "$T/v.txt"
out=$("$S" "$T/v.txt" 2>&1); rc=$?; [ $rc = 1 ] && printf '%s\n' "$out" | grep -q '^differs: package' && ck ok || ck no "version changed"
grep -v ' lto1$' "$P" > "$T/m.txt"; out=$("$S" "$T/m.txt" 2>&1); rc=$?; [ $rc = 1 ] && printf '%s\n' "$out" | grep -q 'lto1 not in the pin' && ck ok || ck no "entry missing from pin"
"$S" "$T/none.txt" >/dev/null 2>&1; [ $? = 2 ] && ck ok || ck no "missing pin file"
"$S" --write "$P" >/dev/null 2>&1; [ $? = 2 ] && ck ok || ck no "--write over the real pin"
echo "toolchain-check tests: $pass passed, $fail failed"; rm -rf "${T:?}"; [ "$fail" = 0 ]
