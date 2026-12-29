#!/usr/bin/env bash
# Negative tests of tools/devpeek-secrets.py (layout check 9's list of what PEEK refuses): small images from devpeek.c,
# linked with the firmware's own linker script (arm-none-eabi-gcc only, no firmware build). Each case must give its line
# and exit 1; the positive case "ok". tools/build-uhsdr.sh runs it with a development image.
# Usage: tools/layout-negtest/devpeek-negtest.sh
set -u
here=$(cd "$(dirname "$0")" && pwd) root=$(cd "$here/../.." && pwd)
tmp=$(mktemp -d) || exit 2
trap 'rm -rf "${tmp:?}"' EXIT
command -v arm-none-eabi-gcc >/dev/null || { echo "devpeek negtest: arm-none-eabi-gcc not found"; exit 2; }
n=0 fails=0
printf '%s\n' '# the test' 'type inner' 'static devpeek.c plain' 'file devpeek.c the test' \
  'open devpeek.c spectrum,fine,in,sink the test' >"$tmp/names.txt"
# the sources in a folder of their own: the check reads what they include, there and in the folders beside
mkdir "$tmp/src" && cp "$here/devpeek.c" "$tmp/src/"
printf '#include "leads.h"\n__attribute__((used)) int fresh_file(int x) { return x + 1; }\n' >"$tmp/src/new.c"
printf 'static volatile int kept; int with_vars(void); __attribute__((used)) int with_vars(void) { return ++kept; }\n' >"$tmp/src/vars.c"
echo '#include "secret.h"' >"$tmp/src/leads.h"; echo 'int fresh_file(int x);' >"$tmp/src/secret.h"
# one <defines or -> <the line expected, or ok> [lines more in the names file] [the linker script's line to leave out]
# [the names file's line to leave out]. NEW_FILE compiles new.c in too, NEW_VARS vars.c.
one() {
  local d=$1 want=$2 more=${3:-} cut=${4:-} less=${5:-} e out rc ld="$tmp/link.ld" script="$root/uhsdr/mchf-eclipse/linker/arm-gcc-link_h7_pmr171.ld"
  local lines=1; [ -z "$cut" ] || lines=2   # with the list gone, both of its statics are named
  n=$((n + 1)) e="$tmp/$n.elf"; [ "$d" = - ] && d=
  local src=("$tmp/src/devpeek.c"); case $d in NEW_FILE) src+=("$tmp/src/new.c") ;; NEW_VARS) src+=("$tmp/src/vars.c") ;; esac
  { if [ -n "$less" ]; then grep -vF -- "$less" "$tmp/names.txt"; else cat "$tmp/names.txt"; fi; [ -z "$more" ] || echo "$more"; } >"$tmp/n.txt"
  if [ -n "$cut" ]; then grep -vF -- "$cut" "$script" >"$ld"; else cp "$script" "$ld"; fi
  arm-none-eabi-gcc -mcpu=cortex-m7 -mthumb -O2 -g3 -flto -Wall -Wextra -Werror -ffunction-sections -fdata-sections -ffreestanding \
    -nostdlib -nostartfiles ${d:+-D$d} -I"$root/firmware/devpeek" "${src[@]}" -o "$e" -T"$ld" -Wl,-e,Reset_Handler \
    -Wl,--gc-sections 2>"$tmp/cc.txt" || { echo "FAIL ${d:-positive}: no ELF: $(grep -m1 -i error "$tmp/cc.txt")"; fails=$((fails + 1)); return; }
  out=$(python3 -I "$root/tools/devpeek-secrets.py" "$e" --names "$tmp/n.txt" 2>&1); rc=$?
  if [ "$want" = ok ]; then [ $rc -eq 0 ] && grep -q 'ok, 2 statics refused' <<<"$out"
  else [ $rc -ne 0 ] && grep -qF -- "$want" <<<"$out" && [ "$(wc -l <<<"$out")" -eq $lines ]; fi ||
    { echo "FAIL ${d:-positive} ${more:-$cut}: rc $rc, not \"$want\": $out"; fails=$((fails + 1)); return; }
  echo "ok ${d:-positive} ${more:-$cut} ($want)"
}
one - ok
one NO_ENTRY_TYPE "held in devpeek.c (struct secret, 68 bytes) holds inner and can be read"
one NO_ENTRY_BYTES "plain in devpeek.c (32 bytes) can be read"
one NEW_TYPED "fresh in devpeek.c (struct secret, 68 bytes) holds inner and can be read"
one OPEN_TYPED "fine in devpeek.c (struct {}, 88 bytes) holds inner and can be read"
one NEW_BYTES "passphrase in devpeek.c (char[24], 24 bytes) can be read: refuse it, or name it open with the reason"
one NEW_GRID "slots in devpeek.c (uint8_t[4][8], 32 bytes) can be read: refuse it, or name it open with the reason"
one NEW_WORDS "master in devpeek.c (uint32_t[8], 32 bytes) can be read: refuse it, or name it open with the reason"
one NEW_STRUCT "held2 in devpeek.c (struct other, 36 bytes) can be read: refuse it, or name it open with the reason"
one NEW_SHORT "nonce in devpeek.c (uint8_t[12], 12 bytes) can be read: refuse it, or name it open with the reason"
one NEW_ONE "last in devpeek.c (uint8_t, 1 bytes) can be read: refuse it, or name it open with the reason"
one NEW_SAME_NAME "open spectrum in devpeek.c: 2 can be read, the names file says 1"
one NO_DEBUG "hid: 1 with no debug information can be read, the names file says 0"
one NO_DEBUG ok "nodebug hid the test"
one NEW_FILE "new.c includes leads.h, a key or cipher header or one that leads to it, and isn't in the names file" "header secret.h"
one NEW_FILE ok $'header secret.h\nuses new.c the test'
one NEW_FILE ok $'header secret.h\nfile new.c the test'
one - "uses devpeek.c: it includes no key or cipher header" $'header secret.h\nuses devpeek.c the test' "" 'file devpeek.c'
one - "header gone.h: not in the sources" "header gone.h"
one NEW_VARS "vars.c has variables in RAM and isn't in the names file"
one NEW_VARS ok "plain vars.c the test"
one NEW_VARS "kept in vars.c (int, 4 bytes) can be read: refuse it, or name it open with the reason" "file vars.c the test"
one - "plain gone.c: not in the image" "plain gone.c the test"
one - "plain devpeek.c: it has a file or uses line too" "plain devpeek.c the test"
one NEW_PIXELS "pixels in devpeek.c (64 bytes) can be read" "static devpeek.c pixels"
one PART "16 bytes is no whole static" "open devpeek.c words the test"
one - "open plain in devpeek.c: 0 can be read, the names file says 1" "open devpeek.c plain the test"
one - "gone in devpeek.c: not in the image" "static devpeek.c gone"
one - "open gone in devpeek.c: not in the image" "open devpeek.c gone a reason"
one - "type gone: no static of it in the image" "type gone"
one - "file gone.c: not in the image" "file gone.c the test"
one - "n.txt line 6: nonsense" "nonsense"
one - "plain in devpeek.c (32 bytes) can be read" "" "KEEP(*(.dpk_no))"
[ $fails -eq 0 ] && echo "devpeek negtest: $n of $n ok" || echo "devpeek negtest: $fails of $n FAILED"
exit $((fails > 0))
