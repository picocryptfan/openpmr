#!/usr/bin/env bash
# Usage: tools/toolchain-check.sh [FILE]      compare this machine with the pin (default tools/toolchain.txt)
#        tools/toolchain-check.sh --write FILE   write the pin from this machine (refuses an existing FILE)
# Gap E of docs/release-checklist.md (RELEASE.md §4). The pin: "pkg NAME VERSION" for arm-none-eabi-gcc,
# -binutils and -newlib, and "sha256 HASH LABEL" for the programs the build runs (gcc, g++, cc1, cc1plus, lto1,
# lto-wrapper, collect2, as, ld) and the libraries it links for the H7 flags of uhsdr/mchf-eclipse/Makefile
# with --specs=nosys.specs --specs=nano.specs (libgcc.a, libc_nano.a, libg_nano.a, libm.a, libnosys.a,
# libstdc++_nano.a, libsupc++_nano.a). Names each difference, prints "toolchain: ok" or "toolchain: N differences"
# as its last line, exit 1 on any difference, 2 on a usage error.
set -uo pipefail
die() { echo "$1" >&2; exit 2; }
G=arm-none-eabi-gcc
FLAGS=(-mcpu=cortex-m7 -mfloat-abi=hard -mfpu=fpv5-d16 -mthumb)
progs() { # label path
  for p in cc1 cc1plus lto1 lto-wrapper collect2 as ld; do
    printf '%s %s\n' "$p" "$("$G" "${FLAGS[@]}" -print-prog-name=$p 2>/dev/null)"; done
  printf 'gcc %s\ng++ %s\n' "$(command -v $G)" "$(command -v arm-none-eabi-g++)"
  for l in libgcc.a libc_nano.a libg_nano.a libm.a libnosys.a libstdc++_nano.a libsupc++_nano.a; do
    printf '%s %s\n' "$l" "$("$G" "${FLAGS[@]}" -print-file-name=$l 2>/dev/null)"; done
}
hash_of() { f=$(realpath -e -- "$1" 2>/dev/null) && [ -f "$f" ] && sha256sum < "$f" | cut -d' ' -f1 || echo MISSING; }
now() { # the pin's lines, from this machine
  for p in arm-none-eabi-gcc arm-none-eabi-binutils arm-none-eabi-newlib; do
    v=$(pacman -Q "$p" 2>/dev/null | cut -d' ' -f2); echo "pkg $p ${v:-MISSING}"; done
  progs | while read -r label path; do
    case "$path" in "$label"|"") echo "sha256 MISSING $label";; *) echo "sha256 $(hash_of "$path") $label";; esac; done
}
if [ "${1:-}" = --write ]; then
  [ $# -eq 2 ] || die "usage: $0 --write FILE"
  [ ! -e "$2" ] || die "refused: $2 exists"
  now > "$2"; grep -q MISSING "$2" && { echo "refused: something is missing on this machine" >&2; rm -f "$2"; exit 2; }
  echo "wrote $2"; exit 0
fi
[ $# -le 1 ] || die "usage: $0 [FILE]"
ROOT=$(cd "$(dirname "$0")/.." && pwd -P)
pin=${1:-$ROOT/tools/toolchain.txt}
[ -f "$pin" ] || die "no pin file: $pin"
cur=$(now); n=0
while read -r kind a b; do
  case "$kind" in
    pkg) have=$(printf '%s\n' "$cur" | awk -v k="$a" '$1=="pkg" && $2==k {print $3}')
         [ "$have" = "$b" ] || { echo "differs: package $a: pinned $b, here ${have:-absent}"; n=$((n+1)); } ;;
    sha256) have=$(printf '%s\n' "$cur" | awk -v k="$b" '$1=="sha256" && $3==k {print $2}')
         [ "$have" = "$a" ] || { echo "differs: $b: pinned ${a:0:12}, here ${have:0:12}"; n=$((n+1)); } ;;
    ""|\#*) ;;
    *) echo "bad line in $pin: $kind"; n=$((n+1)) ;;
  esac
done < "$pin"
# anything here that the pin lacks counts too
while read -r kind a b; do
  case "$kind" in
    pkg) grep -q "^pkg $a " "$pin" || { echo "differs: package $a not in the pin"; n=$((n+1)); } ;;
    sha256) grep -q " $b\$" "$pin" || { echo "differs: $b not in the pin"; n=$((n+1)); } ;;
  esac
done <<< "$cur"
if [ "$n" = 0 ]; then echo "toolchain: ok ($(grep -c . "$pin") entries)"; exit 0; fi
echo "toolchain: $n differences"; exit 1
