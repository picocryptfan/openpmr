#!/usr/bin/env bash
# Build stock upstream UHSDR for the OVI40 H7 target (STM32H743), with the
# exact flags upstream CI used (uhsdr/.travis.yml), and print a summary.
# Usage: tools/build-uhsdr.sh [bootloader|firmware|both]   (default: both)
# Full logs go to build/uhsdr-*.log (gitignored); only counts and errors print.
set -u
ROOT=$(cd "$(dirname "$0")/.." && pwd)
SRC="$ROOT/uhsdr/mchf-eclipse"
OUT="$ROOT/build/uhsdr"
what=${1:-both}
[ -d "$SRC" ] || { echo "missing $SRC: git clone --filter=blob:none https://github.com/df8oe/UHSDR uhsdr"; exit 2; }
command -v arm-none-eabi-gcc >/dev/null || { echo "arm-none-eabi-gcc not found"; exit 2; }
mkdir -p "$OUT"
common=(BUILDFOR=H7 TRX_ID=i40h7 TRX_NAME=OVI40H7)

one() {  # one <target> <configflags>
  local target=$1 flags=$2 log="$OUT/$1.log" t0 rc
  make -s -C "$SRC" "${common[@]}" clean >/dev/null 2>&1
  t0=$(date +%s)
  make -C "$SRC" -j"$(nproc)" "${common[@]}" CONFIGFLAGS="$flags" "$target" >"$log" 2>&1
  rc=$?
  printf '%-10s rc=%d %3ds warnings=%d errors=%d\n' "$target" "$rc" $(( $(date +%s) - t0 )) \
    "$(grep -c 'warning:' "$log")" "$(grep -cE 'error:|undefined reference' "$log")"
  if [ "$rc" -ne 0 ]; then
    grep -m6 -E 'error:|undefined reference|Error [0-9]' "$log" | cut -c1-200
    return "$rc"
  fi
  local name; [ "$target" = bootloader ] && name=bl-i40h7 || name=fw-i40h7
  cp "$SRC/$name.elf" "$SRC/$name.bin" "$OUT/"
  arm-none-eabi-size "$OUT/$name.elf" | tail -1
  # first word of the vector table = initial stack pointer, second = reset handler
  od -An -tx4 -N8 "$OUT/$name.bin" | awk '{print "  vectors: sp=0x"$1" reset=0x"$2}'
}

rc=0
case $what in
  bootloader|both) one bootloader "-DUI_BRD_OVI40" || rc=1 ;;&
  firmware|both)   one firmware   "-DUI_BRD_OVI40 -DRF_BRD_MCHF -DRF_BRD_OVI40" || rc=1 ;;
  bootloader) ;;
  *) echo "usage: $0 [bootloader|firmware|both]"; exit 2 ;;
esac
make -s -C "$SRC" "${common[@]}" clean >/dev/null 2>&1
exit $rc
