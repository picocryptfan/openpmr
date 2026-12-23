#!/usr/bin/env bash
# Negative tests of tools/devpeek-secrets.py (layout check 8's list of what PEEK refuses): small images from devpeek.c,
# linked with the firmware's own linker script (arm-none-eabi-gcc only, no firmware build). Each case must give its line
# and exit 1; the positive case "ok". tools/build-uhsdr.sh runs it with a development image.
# Usage: tools/layout-negtest/devpeek-negtest.sh
set -u
here=$(cd "$(dirname "$0")" && pwd) root=$(cd "$here/../.." && pwd)
tmp=$(mktemp -d) || exit 2
trap 'rm -rf "${tmp:?}"' EXIT
command -v arm-none-eabi-gcc >/dev/null || { echo "devpeek negtest: arm-none-eabi-gcc not found"; exit 2; }
n=0 fails=0
printf '%s\n' '# the test' 'type inner' 'static devpeek.c plain' 'file devpeek.c' 'open devpeek.c spectrum the test' >"$tmp/names.txt"
# one <defines or -> <the line expected, or ok> [a line more in the names file] [the linker script's line to leave out]
one() {
  local d=$1 want=$2 more=${3:-} cut=${4:-} e out rc ld="$tmp/link.ld" script="$root/uhsdr/mchf-eclipse/linker/arm-gcc-link_h7_pmr171.ld"
  local lines=1; [ -z "$cut" ] || lines=2   # with the list gone, both of its statics are named
  n=$((n + 1)) e="$tmp/$n.elf"; [ "$d" = - ] && d=
  { cat "$tmp/names.txt"; [ -z "$more" ] || echo "$more"; } >"$tmp/n.txt"
  if [ -n "$cut" ]; then grep -vF -- "$cut" "$script" >"$ld"; else cp "$script" "$ld"; fi
  arm-none-eabi-gcc -mcpu=cortex-m7 -mthumb -O2 -g3 -flto -Wall -Wextra -Werror -ffunction-sections -fdata-sections -ffreestanding \
    -nostdlib -nostartfiles ${d:+-D$d} -I"$root/firmware/devpeek" "$here/devpeek.c" -o "$e" -T"$ld" -Wl,-e,Reset_Handler \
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
one NEW_BYTES "passphrase in devpeek.c (char[24]) can be read: refuse it, or name it open with the reason"
one NEW_GRID "slots in devpeek.c (uint8_t[4][8]) can be read: refuse it, or name it open with the reason"
one NEW_PIXELS "pixels in devpeek.c (64 bytes) can be read" "static devpeek.c pixels"
one PART "16 bytes is no whole static"
one - "gone in devpeek.c: not in the image" "static devpeek.c gone"
one - "open gone in devpeek.c: not in the image" "open devpeek.c gone a reason"
one - "type gone: no static of it in the image" "type gone"
one - "file gone.c: not in the image" "file gone.c"
one - "n.txt line 6: nonsense" "nonsense"
one - "plain in devpeek.c (32 bytes) can be read" "" "KEEP(*(.dpk_no))"
[ $fails -eq 0 ] && echo "devpeek negtest: $n of $n ok" || echo "devpeek negtest: $fails of $n FAILED"
exit $((fails > 0))
