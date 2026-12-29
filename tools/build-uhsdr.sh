#!/usr/bin/env bash
# Build stock upstream UHSDR for the OVI40 H7 target (STM32H743), with the
# exact flags upstream CI used (uhsdr/.travis.yml), and print a summary.
# Usage: tools/build-uhsdr.sh [bootloader|firmware|both|firmware-pmr171|firmware-pmr171-rx|firmware-pmr171-protect|firmware-pmr171-crash|firmware-pmr171-unknown|firmware-pmr171-devbias|firmware-pmr171-vubench|firmware-pmr171-boot]   (default: both)
# firmware-pmr171: the firmware with -DPMR171_CAT (the PMR-171 CAT protocol, firmware/cat and firmware/channel)
# and -DPMR171_BOARD (the PMR-171 flash layout) and -DPMR171_TUNER_RELAYS (the tuner's relays driven,
# pmr171_tuner_glue.c; the other images keep them held): first the flash guard's host test, then the build,
# then tools/check-pmr171-layout.sh and tools/check-pmr171-eeprom.sh on its ELF, and the EEPROM
# check's negative tests (it must fail on the upstream build/uhsdr/fw-i40h7.elf, when there is one,
# and on tools/eeprom-negtest/tail_writer.c, a writer named as the tail of a longer symbol).
# With PMR171_DEV_PEEK=1, firmware-pmr171 is a development image instead, build/uhsdr/fw-i40h7-pmr171-devpeek.elf and
# .bin: PEEK (docs/protocol.md) reads its RAM over USB. Never for a release: publish-firmware.sh refuses it.
# firmware-pmr171-rx: the same with -DPMR171_RX_ONLY (every TX request refused), the same
# checks but the saicheck, and the pin check with --rx (no TX-side pin touched anywhere).
# firmware-pmr171-protect: the test-only image of tx-plan 3 F, the receive-only image with
# -DPMR171_PROTECT_FORCED (PA 71 degC, PA at PA TEMP LIMIT, 5.50 V, 18.01 V, model unset, one per press;
# firmware/txprotect/txpforce.h), the receive-only image's checks (tx-protect device row 1).
# firmware-pmr171-crash: the test-only image of boot-rescue: firmware-pmr171's flags, but start-up ends at stage
# PMR171_CRASH_AT (pmr171_fault.h's PMR171_HB_STAGE_*, 0x11-0x18, default 0x14, audio) in a fault, or with
# PMR171_CRASH_HANG=1 a hang the watchdog ends: the main loop, and so TX, is never reached. The
# layout check fails every other target's image that has the crash in it.
# firmware-pmr171-unknown: the test-only image of test row A9: firmware-pmr171's flags and -DPMR171_TEST_UNKNOWN_BOARD, so
# the board check (firmware/rfpath/rfp_board.c) finds no board whatever the radio is, and all else is the release's code:
# receive only. Its version is "unknown-board-<commit>"; the update tools and the release scripts refuse the file.
# firmware-pmr171-vubench: the bench-only image that may key FM on 2 m and 70 cm (firmware/vubench, docs/reports/vu-bench.md):
# firmware-pmr171's flags and -DPMR171_VU_BENCH=1 -DPMR171_VU_BENCH_IMAGE, its checks, and tools/test-vubench-refused.sh on
# the image itself. Its version is "V/UHF bench <commit>". Installed by probe, on the bench radio only, with the owner's yes.
# firmware-pmr171-devbias: the bench image of bias-offset: firmware-pmr171's flags and -DPMR171_DEV_BIAS, which adds the
# settings row "10 and 17 m bias". Its version is "dev-bias-<commit>"; the release scripts refuse the file.
# firmware-pmr171-boot: the boot test image (-DPMR171_BOARD -DPMR171_BOOT_TEST, TX compiled
# out), then the layout check with --no-flash-writes and tools/check-pmr171-pins.py on its ELF.
# Full logs go to build/uhsdr-*.log (gitignored); only counts and errors print.
set -u
ROOT=$(cd "$(dirname "$0")/.." && pwd)
SRC="$ROOT/uhsdr/mchf-eclipse"
OUT="$ROOT/build/uhsdr"
what=${1:-both}
[ -d "$SRC" ] || { echo "missing $SRC: uhsdr/ is part of this repository (issue #2); check out a commit that has it"; exit 2; }
command -v arm-none-eabi-gcc >/dev/null || { echo "arm-none-eabi-gcc not found"; exit 2; }
mkdir -p "$OUT"
# Reproducible builds: GCC takes __DATE__ and __TIME__ (UHSDR_BUILD_DAT) from SOURCE_DATE_EPOCH, set
# here to the commit's time unless the caller set it, so two builds of one commit match.
export SOURCE_DATE_EPOCH="${SOURCE_DATE_EPOCH:-$(git -C "$ROOT" log -1 --format=%ct)}"
export TZ=UTC
# One build at a time on this machine, from any worktree, held for the whole run (30 Nov 2026:
# two builds in one tree deleted each other's objects mid-link). The busy check below only paces.
exec 9>"${XDG_RUNTIME_DIR:-/tmp}/pmr171-build.lock"
# The wait is capped (PMR171_BUILD_WAIT seconds, 25 min by default); merge checks wait longer, as their builds queue
# behind other jobs' builds and host tests.
w=${PMR171_BUILD_WAIT:-1500}
# A merge check goes first (mcq-speed-4, 17 Dec 2026): tools/merge-check.sh holds this lock for its whole run, and a
# build outside it waits for its end before taking the build lock, both waits within the one cap above. The
# check's own builds have PMR171_MERGE_CHECK set and go straight to the build lock. A lock file that can't be
# opened doesn't stop a build: it builds as before.
mclock=${PMR171_MC_LOCK:-${XDG_RUNTIME_DIR:-/tmp}/pmr171-merge-check.lock}
mc_wait() {  # $1: seconds at most; rc 1 when a merge check still ran at the end of them
  [ -n "${PMR171_MERGE_CHECK:-}" ] && return 0
  { exec 8>>"$mclock"; } 2>/dev/null || return 0
  if ! flock -n -s 8; then
    echo "waiting: a merge check is running (at most $(($1 / 60)) min)"
    flock -w "$1" -s 8 || { exec 8>&-; echo "gave up: a merge check ran for $(($1 / 60)) min"; return 1; }
  fi
  exec 8>&-; return 0
}
t0=$SECONDS; mc_wait "$w" || exit 3; left=$((w - (SECONDS - t0))); [ "$left" -ge 1 ] || left=1
flock -w "$left" 9 || { echo "gave up: another build held the lock for $((w / 60)) min"; exit 3; }
# One heavy build at a time on this machine, which other projects share: wait while the
# machine is busy (half the CPU time or more in use over 2 s, or under 4 GB available) or
# another build of this project runs, capped at 20 minutes; then build at low priority.
# CPU time, not the load average: the load counts tasks waiting on disk, so a backup or a
# large copy reads as busy while the CPU is idle. PMR171_BUILD_CPU_WAIT=0 skips the CPU test only: tools/merge-check.sh
# sets it for its own builds, whose CPU load is its own test lanes beside them; every other build waits as before.
cpu_ticks() { awk '/^cpu / { print $2+$3+$4+$7+$8+$9, $5+$6 }' /proc/stat; }
busy() {
  local avail b0 i0 b1 i1 pct
  read -r b0 i0 < <(cpu_ticks); sleep 2; read -r b1 i1 < <(cpu_ticks)
  pct=$(( (b1 - b0) * 100 / ((b1 - b0) + (i1 - i0) + 1) ))
  avail=$(awk '/MemAvailable/ {print int($2/1048576)}' /proc/meminfo)
  [ "${PMR171_BUILD_CPU_WAIT:-1}" != 0 ] && [ "$pct" -ge 50 ] && { why="CPU ${pct}% in use"; return 0; }
  [ "$avail" -lt 4 ] && { why="${avail} GB available"; return 0; }
  pgrep -f "[m]ake .*-C [^ ]*/(pmr171-open-source|pmr171-wt)/" >/dev/null && { why="another build of this project"; return 0; }
  return 1
}
for i in $(seq 1 120); do
  busy || break
  [ "$i" -eq 120 ] && { echo "gave up: machine still busy after 20 min ($why)"; exit 3; }
  [ "$i" -eq 1 ] && echo "waiting: $why (at most 20 min)"
  sleep 10
done
renice -n 10 $$ >/dev/null 2>&1
ionice -c2 -n7 -p $$ >/dev/null 2>&1
common=(BUILDFOR=H7 TRX_ID=i40h7 TRX_NAME=OVI40H7)
BOOTFLAGS="-DUI_BRD_OVI40 -DRF_BRD_MCHF -DRF_BRD_OVI40 -DPMR171_BOARD -DPMR171_BOOT_TEST"
PY=${PY:-${OPENPMR_VENV:-$HOME/Work/.venv}/bin/python}

one() {  # one <target> <configflags> [label]
  local target=$1 flags=$2 label=${3:-$1} t0 rc
  local log="$OUT/$label.log"
  make -s -C "$SRC" "${common[@]}" CONFIGFLAGS="$flags" clean >/dev/null 2>&1
  t0=$(date +%s)
  make -C "$SRC" -j"$(nproc)" "${common[@]}" CONFIGFLAGS="$flags" "$target" >"$log" 2>&1
  rc=$?
  printf '%-15s rc=%d %3ds warnings=%d errors=%d\n' "$label" "$rc" $(( $(date +%s) - t0 )) \
    "$(grep -c 'warning:' "$log")" "$(grep -cE 'error:|undefined reference' "$log")"
  if [ "$rc" -ne 0 ]; then
    grep -m6 -E 'error:|undefined reference|Error [0-9]' "$log" | cut -c1-200
    return "$rc"
  fi
  local name dest; [ "$target" = bootloader ] && name=bl-i40h7 || name=fw-i40h7
  dest=$name; [ "$label" != "$target" ] && dest=$name-${label#*-}
  cp "$SRC/$name.elf" "$OUT/$dest.elf"; cp "$SRC/$name.bin" "$OUT/$dest.bin"
  w="$SRC/drivers/pmr171/fwprog/fwprog.elf"; rm -f "$OUT/$dest-fwprog.elf"   # the serial update's writer, for the layout check
  [ "$w" -nt "$SRC/$name.elf" ] || [ ! -f "$w" ] || cp "$w" "$OUT/$dest-fwprog.elf"
  # the sum over the whole image (tools/image_sum.py, put in by the Makefile): right in the ELF and the .bin alike
  case $label in firmware-pmr171-boot) ;; firmware-pmr171*) "$PY" -I "$ROOT/tools/image_sum.py" --check "$OUT/$dest.elf" "$OUT/$dest.bin" || return 1 ;; esac
  arm-none-eabi-size "$OUT/$dest.elf" | tail -1
  # first word of the vector table = initial stack pointer, second = reset handler
  od -An -tx4 -N8 "$OUT/$dest.bin" | awk '{print "  vectors: sp=0x"$1" reset=0x"$2}'
}

norneg() {  # the NOR check must fail a write command in the guard list, a writer's name and an ungated select function
  local e="$OUT/nor-neg.elf" r="$OUT/nor-neg.txt"
  arm-none-eabi-gcc -mcpu=cortex-m7 -mthumb -g -O1 -nostdlib -Wl,--entry=Pmr171Nor_Xfer \
    "$ROOT/tools/nor-negtest/rogue_nor.c" -o "$e" || { echo "nor check negative test FAIL: no test ELF"; return 1; }
  if "$ROOT/tools/check-pmr171-nor.sh" "$e" > "$r"; then
    echo "nor check negative test FAIL: it passes the rogue image"; return 1
  fi
  if ! grep -q 'norflash_guard' "$r" || ! grep -q 'norflash_sector_erase' "$r" || ! grep -q 'Pmr171Nor_Xfer' "$r"; then
    echo "nor check negative test FAIL: it misses the guard list, the writer or the ungated select"; return 1
  fi
  echo "nor check negative test ok: names a write command in the list, norflash_sector_erase and an ungated Pmr171Nor_Xfer"
}

legacyneg() {  # the legacy symbol check must fail on a test object holding a listed global and a listed static
  local o="$OUT/legacy-neg.o" r="$OUT/legacy-neg.txt"
  arm-none-eabi-gcc -mcpu=cortex-m7 -mthumb -O1 -c "$ROOT/tools/legacy-negtest/listed.c" -o "$o" ||
    { echo "legacy check negative test FAIL: no test object"; return 1; }
  if "$ROOT/tools/check-legacy-symbols.sh" "$o" > "$r"; then
    echo "legacy check negative test FAIL: it passes a listed symbol"; return 1
  fi
  if ! grep -qx '  Si570_Init' "$r" || ! grep -qx '  UiDriver_HandleTouchScreen' "$r" || ! grep -qx '  UiSpectrum_DrawWaterfall' "$r" || ! grep -qx '  hi2c1' "$r"; then
    echo "legacy check negative test FAIL: it misses Si570_Init, hi2c1 (globals), UiDriver_HandleTouchScreen or UiSpectrum_DrawWaterfall (statics)"; return 1
  fi
  if PMR171_CHECK_NM=false "$ROOT/tools/check-legacy-symbols.sh" "$o" > "$r" 2>&1; then
    echo "legacy check negative test FAIL: it passes when nm fails"; return 1
  fi
  # libm.c linked with the C library: double pow, log, log10 and strtod named, the float ones not
  local m d
  for d in DOUBLES FLOAT_ONLY; do
    m="$OUT/legacy-neg-$d.elf"
    arm-none-eabi-gcc -mcpu=cortex-m7 -mfloat-abi=hard -mfpu=fpv5-d16 -mthumb -O1 -D$d -nostartfiles -Wl,--entry=Reset -Wl,--gc-sections \
      --specs=nosys.specs --specs=nano.specs "$ROOT/tools/legacy-negtest/libm.c" -o "$m" -lm >/dev/null 2>&1 ||
      { echo "legacy check negative test FAIL: no $d ELF"; return 1; }
    "$ROOT/tools/check-legacy-symbols.sh" "$m" > "$r"
    case $?:$d in 1:DOUBLES|0:FLOAT_ONLY) ;; *) echo "legacy check negative test FAIL: $d: $(head -1 "$r")"; return 1 ;; esac
    [ $d = FLOAT_ONLY ] || [ "$(grep -cxE '  (strtod|_strtod_l|pow|__pow_log_data|log|__log_data|log10)' "$r")" -eq 7 ] ||
      { echo "legacy check negative test FAIL: it misses strtod, pow, log or log10"; return 1; }
  done
  echo "legacy check negative test ok: names a listed global and two listed statics (one D7s), strtod, pow, log and log10, not the float ones, fails when nm fails"
}

guardtest() {  # host test of the PMR-171 flash guard (uhsdr misc/v_eprom/pmr171_flash_guard.h)
  local v="$SRC/misc/v_eprom"
  cc -std=c99 -Wall -Wextra -Werror -I"$v" "$v/pmr171_flash_guard_test.c" -o "$OUT/pmr171_flash_guard_test" &&
    "$OUT/pmr171_flash_guard_test"
}

layoutneg() {  # check 4 of the layout check must name a direct HAL erase call and an inlined one
  local e="$OUT/layout-neg.elf" r="$OUT/layout-neg.txt"
  arm-none-eabi-gcc -mcpu=cortex-m7 -mthumb -O1 -nostdlib -Wl,--entry=Flash_Erase \
    "$ROOT/tools/layout-negtest/rogue_erase.c" -o "$e" || { echo "layout check negative test FAIL: no test ELF"; return 1; }
  "$ROOT/tools/check-pmr171-layout.sh" "$e" > "$r"
  if ! grep -q 'outside Flash_Erase and Flash_Program: Rogue_Direct Rogue_Inline$' "$r"; then
    echo "layout check negative test FAIL: check 4 misses a direct or inlined HAL erase"; return 1
  fi
  echo "layout check negative test ok: names Rogue_Direct (a call) and Rogue_Inline (inlined)"
}

boolorder() {  # uhsdr_types.h must stop a PMR-171 file that brings <stdbool.h> in before it
  local r="$OUT/bool-order.txt"
  printf '#include <stdbool.h>\n#include "uhsdr_types.h"\n' |
    arm-none-eabi-gcc -mcpu=cortex-m7 -mthumb -std=gnu11 -fsyntax-only -DPMR171_BOARD -I"$SRC/hardware" -x c - > "$r" 2>&1
  if ! grep -q 'stdbool.h> before uhsdr_types.h' "$r"; then
    echo "bool order negative test FAIL: <stdbool.h> first compiles past uhsdr_types.h"; return 1
  fi
  echo "bool order negative test ok: <stdbool.h> before uhsdr_types.h stops the build"
}

ft817guard() {  # ft817guard [object]: the shipped FT-817 CAT driver has the EEPROM write guard (ft817-ee-guard)
  # pmr171_ft817.c holds cat_driver.c: with PMR171_BOARD and PMR171_CAT its 0xBC case calls Pmr171Cat_EeWrite, without
  # them the raw ConfigStorage_WriteVariable or nothing. nm -u on the object (an LTO object: nm lists its references)
  # must name the read of the value in use, so nm sees the driver's store calls, and the guard, and not the raw write or
  # the raw read, which could send a value kept for a later version (later-store). Before the clean.
  local o=${1:-$SRC/drivers/pmr171/pmr171_ft817.o} u n
  u=$(${PMR171_CHECK_NM:-arm-none-eabi-nm} -u "$o" 2>&1) || { echo "ft817 write guard check FAIL: nm failed on $o"; return 1; }
  for n in UiConfiguration_ReadInUse Pmr171Cat_EeWrite; do
    grep -qw "$n" <<<"$u" || { echo "ft817 write guard check FAIL: $(basename "$o") doesn't name $n"; return 1; }
  done
  if grep -qw ConfigStorage_WriteVariable <<<"$u"; then
    echo "ft817 write guard check FAIL: $(basename "$o") calls ConfigStorage_WriteVariable (the CAT store write is unguarded)"; return 1
  fi
  if grep -qw ConfigStorage_ReadVariable <<<"$u"; then
    echo "ft817 write guard check FAIL: $(basename "$o") calls ConfigStorage_ReadVariable (a value kept for a later version could be sent)"; return 1
  fi
  echo "ft817 write guard check ok: $(basename "$o") calls Pmr171Cat_EeWrite and UiConfiguration_ReadInUse, never the raw store"
}

ft817neg() {  # the check above must fail an object built without either flag, or with neither store call seen
  local o="$OUT/ft817-neg.o" r="$OUT/ft817-neg.txt" f want
  for f in "" "-DGUARD -DRAW" "-DGUARD" "-DGUARD -DREAD"; do
    arm-none-eabi-gcc -mcpu=cortex-m7 -mthumb -O1 $f -c "$ROOT/tools/ft817-negtest/writer.c" -o "$o" ||
      { echo "ft817 write guard negative test FAIL: no test object"; return 1; }
    want=1; [ "$f" = "-DGUARD -DREAD" ] && want=0
    ft817guard "$o" > "$r"; [ $? = $want ] || { echo "ft817 write guard negative test FAIL: '$f' gave $(cat "$r")"; return 1; }
  done
  arm-none-eabi-gcc -mcpu=cortex-m7 -mthumb -O1 -DGUARD -DREAD -DRAW -c "$ROOT/tools/ft817-negtest/writer.c" -o "$o"
  if ft817guard "$o" > "$r" || ! grep -q 'calls ConfigStorage_WriteVariable' "$r"; then
    echo "ft817 write guard negative test FAIL: a raw write beside the guard passes"; return 1
  fi
  arm-none-eabi-gcc -mcpu=cortex-m7 -mthumb -O1 -DGUARD -DREAD -DRAWREAD -c "$ROOT/tools/ft817-negtest/writer.c" -o "$o"
  if ft817guard "$o" > "$r" || ! grep -q 'calls ConfigStorage_ReadVariable' "$r"; then
    echo "ft817 write guard negative test FAIL: a raw read beside the guard passes"; return 1
  fi
  if PMR171_CHECK_NM=false ft817guard "$o" > "$r"; then
    echo "ft817 write guard negative test FAIL: it passes when nm fails"; return 1
  fi
  echo "ft817 write guard negative test ok: fails without the guard, with the raw write or read, and when nm fails"
}

boolscan() {  # boolscan <configflags>: no PMR-171 file reads a UHSDR header after <stdbool.h> (gcc -H), and its negative case
  "$PY" -I "$ROOT/tools/check-boolorder.py" "$SRC" "$OUT" -- "${common[@]}" CONFIGFLAGS="$1" firmware
}

eepromtail() {  # check 2 must find a writer whose name the linker keeps only as a longer name's tail
  local e="$OUT/eeprom-tail.elf" r="$OUT/eeprom-tail.txt"
  arm-none-eabi-gcc -mcpu=cortex-m7 -mthumb -g -O1 -nostdlib -Wl,--entry=X_SerialEEPROM_Detect \
    "$ROOT/tools/eeprom-negtest/tail_writer.c" -o "$e" || { echo "eeprom check tail test FAIL: no test ELF"; return 1; }
  if ! "$PY" -I -c 'import sys; sys.exit(b"\0SerialEEPROM_Detect\0" in open(sys.argv[1], "rb").read())' "$e"; then
    echo "eeprom check tail test FAIL: the test ELF holds the name whole, not as a tail"; return 1
  fi
  if "$ROOT/tools/check-pmr171-eeprom.sh" "$e" > "$r"; then
    echo "eeprom check tail test FAIL: it passes a writer named as a tail"; return 1
  elif ! grep -q 'EEPROM writers in the image: SerialEEPROM_Detect$' "$r"; then
    echo "eeprom check tail test FAIL: check 2 misses a writer named as a tail"; return 1
  fi
  echo "eeprom check tail test ok: finds SerialEEPROM_Detect kept only as the tail of X_SerialEEPROM_Detect"
  local t   # check 2 must fail when nm fails (false) or gives no names (true)
  for t in false true; do
    if PMR171_CHECK_NM=$t "$ROOT/tools/check-pmr171-eeprom.sh" "$e" > "$r" 2>&1; then
      echo "eeprom check tool test FAIL: it passes with nm=$t"; return 1
    elif ! grep -q 'check 2 could not read the names' "$r"; then
      echo "eeprom check tool test FAIL: nm=$t not caught as a tool failure"; return 1
    fi
  done
  echo "eeprom check tool test ok: a failing nm and an empty name set both fail check 2"
}

case $what in
  bootloader|firmware|both|firmware-pmr171|firmware-pmr171-boot|firmware-pmr171-negtest|firmware-pmr171-rx|firmware-pmr171-protect|firmware-pmr171-crash|firmware-pmr171-unknown|firmware-pmr171-devbias|firmware-pmr171-vubench) ;;
  *) echo "usage: $0 [bootloader|firmware|both|firmware-pmr171|firmware-pmr171-boot|firmware-pmr171-negtest|firmware-pmr171-rx|firmware-pmr171-protect|firmware-pmr171-crash|firmware-pmr171-unknown|firmware-pmr171-devbias|firmware-pmr171-vubench]"; exit 2 ;;
esac
rc=0
case $what in
  bootloader|both) one bootloader "-DUI_BRD_OVI40" || rc=1 ;;&
  firmware|both)   one firmware   "-DUI_BRD_OVI40 -DRF_BRD_MCHF -DRF_BRD_OVI40" || rc=1 ;;
  firmware-pmr171) guardtest || rc=1
                   # PMR171_SCOPE_OLD=1: UHSDR's scope and waterfall drawing back in, for the frame-time count (scope-out);
                   # the legacy check then skips the list's D7s lines, the symbols that build links on purpose
                   legacylist="$ROOT/tools/legacy-symbols.txt"
                   peek=; [ "${PMR171_DEV_PEEK:-}" = 1 ] && peek=-devpeek   # its own file name, so no release step picks it up
                   if [ -n "${PMR171_SCOPE_OLD:-}" ]; then
                     mkdir -p "$OUT"; legacylist="$OUT/legacy-symbols-scope-old.txt"
                     grep -vE '[[:space:]]D7s$' "$ROOT/tools/legacy-symbols.txt" > "$legacylist"
                   fi
                   one firmware "-DUI_BRD_OVI40 -DRF_BRD_MCHF -DRF_BRD_OVI40 -DPMR171_CAT -DPMR171_BOARD -DPMR171_TUNER_RELAYS${PMR171_SCOPE_OLD:+ -DPMR171_SCOPE_OLD}${peek:+ -DPMR171_DEV_PEEK}" "firmware-pmr171$peek" &&
                     "$ROOT/tools/check-pmr171-layout.sh" "$OUT/fw-i40h7-pmr171$peek.elf" &&
                     { [ -z "$peek" ] || "$ROOT/tools/layout-negtest/devpeek-negtest.sh"; } &&
                     "$ROOT/tools/check-legacy-symbols.sh" "$OUT/fw-i40h7-pmr171$peek.elf" "$legacylist" &&
                     "$ROOT/tools/check-pmr171-eeprom.sh" "$OUT/fw-i40h7-pmr171$peek.elf" &&
                     "$ROOT/tools/check-pmr171-nor.sh" "$OUT/fw-i40h7-pmr171$peek.elf" &&
                     ft817guard &&
                     "$PY" -I "$ROOT/tools/check-pmr171-pins.py" --full "$OUT/fw-i40h7-pmr171$peek.elf" &&
                     "$PY" -I "$ROOT/tools/saicheck/check.py" || rc=1
                   if [ -r "$OUT/fw-i40h7.elf" ]; then
                     if "$ROOT/tools/check-pmr171-eeprom.sh" "$OUT/fw-i40h7.elf" >/dev/null; then
                       echo "eeprom check FAIL: it passes the upstream fw-i40h7.elf"; rc=1
                     else echo "eeprom check negative test ok: fails on the upstream fw-i40h7.elf"; fi
                     if "$PY" -I "$ROOT/tools/check-pmr171-pins.py" --full "$OUT/fw-i40h7.elf" >/dev/null; then
                       echo "pins check FAIL: it passes the upstream fw-i40h7.elf"; rc=1
                     else echo "pins check negative test ok: fails on the upstream fw-i40h7.elf"; fi
                   fi
                   eepromtail || rc=1; norneg || rc=1; legacyneg || rc=1; ft817neg || rc=1; boolorder || rc=1
                   boolscan "-DUI_BRD_OVI40 -DRF_BRD_MCHF -DRF_BRD_OVI40 -DPMR171_CAT -DPMR171_BOARD -DPMR171_TUNER_RELAYS" || rc=1 ;;
  firmware-pmr171-negtest)  # the full image with the OVI40 touch start-up put back and PD4 an output: the pin check must fail it
                   one firmware "-DUI_BRD_OVI40 -DRF_BRD_MCHF -DRF_BRD_OVI40 -DPMR171_CAT -DPMR171_BOARD -DPMR171_FULL_PINS_NEGTEST" firmware-pmr171-negtest || rc=1
                   layoutneg || rc=1
                   if [ "$rc" -eq 0 ]; then
                     if "$PY" -I "$ROOT/tools/check-pmr171-pins.py" --full "$OUT/fw-i40h7-pmr171-negtest.elf" > "$OUT/pins-negtest.txt"; then
                       echo "pins check FAIL: it passes the image with the touch start-up"; rc=1
                     elif ! grep -q 'FAIL: PD4 ' "$OUT/pins-negtest.txt"; then
                       echo "pins check FAIL: it misses PD4 set up as an output"; rc=1
                     elif ! grep -q 'FAIL: PB13 ' "$OUT/pins-negtest.txt"; then
                       echo "pins check FAIL: it misses PB13 written low outside the BK4819 driver"; rc=1
                     elif ! grep -q 'FAIL: PB13 .* in Pmr171NegTest_PtrLow' "$OUT/pins-negtest.txt"; then
                       echo "pins check FAIL: it misses PB13 written low in a function reached only through a pointer"; rc=1
                     elif ! grep -q 'FAIL: clock DAC12 enabled' "$OUT/pins-negtest.txt"; then
                       echo "pins check FAIL: it misses the DAC clock enabled outside the DAC set-up"; rc=1
                     elif ! grep -q 'FAIL: PA5 (TX-side, DAC1) set up outside the DAC set-up' "$OUT/pins-negtest.txt"; then
                       echo "pins check FAIL: it misses PA5 set up outside the DAC set-up"; rc=1
                     else echo "pins check negative test ok: $(grep -c 'FAIL: P' "$OUT/pins-negtest.txt") pin problems, $(grep -cE 'FAIL: (PA9|PG4) ' "$OUT/pins-negtest.txt") on PA9/PG4, $(grep -c 'FAIL: PD4 ' "$OUT/pins-negtest.txt") on PD4, $(grep -c 'FAIL: PB13 ' "$OUT/pins-negtest.txt") on PB13"; fi
                   fi ;;
  firmware-pmr171-rx)  # the full image, receive only (-DPMR171_RX_ONLY): every TX request refused
                   guardtest || rc=1
                   one firmware "-DUI_BRD_OVI40 -DRF_BRD_MCHF -DRF_BRD_OVI40 -DPMR171_CAT -DPMR171_BOARD -DPMR171_RX_ONLY" firmware-pmr171-rx &&
                     "$ROOT/tools/check-pmr171-layout.sh" "$OUT/fw-i40h7-pmr171-rx.elf" &&
                     "$ROOT/tools/check-legacy-symbols.sh" "$OUT/fw-i40h7-pmr171-rx.elf" &&
                     "$ROOT/tools/check-pmr171-eeprom.sh" "$OUT/fw-i40h7-pmr171-rx.elf" &&
                     ft817guard &&
                     "$PY" -I "$ROOT/tools/check-pmr171-pins.py" --full --rx "$OUT/fw-i40h7-pmr171-rx.elf" || rc=1 ;;
  firmware-pmr171-protect)  # tx-plan 3 F: receive only, each refusal forced in turn; never keys (PMR171_RX_ONLY)
                   guardtest || rc=1
                   one firmware "-DUI_BRD_OVI40 -DRF_BRD_MCHF -DRF_BRD_OVI40 -DPMR171_CAT -DPMR171_BOARD -DPMR171_RX_ONLY -DPMR171_PROTECT_FORCED" firmware-pmr171-protect &&
                     "$ROOT/tools/check-pmr171-layout.sh" "$OUT/fw-i40h7-pmr171-protect.elf" &&
                     "$ROOT/tools/check-legacy-symbols.sh" "$OUT/fw-i40h7-pmr171-protect.elf" &&
                     "$ROOT/tools/check-pmr171-eeprom.sh" "$OUT/fw-i40h7-pmr171-protect.elf" &&
                     "$PY" -I "$ROOT/tools/check-pmr171-pins.py" --full --rx "$OUT/fw-i40h7-pmr171-protect.elf" || rc=1 ;;
  firmware-pmr171-crash)  # boot-rescue: start-up that ends in a fault or a hang on purpose, before the main loop
                   one firmware "-DUI_BRD_OVI40 -DRF_BRD_MCHF -DRF_BRD_OVI40 -DPMR171_CAT -DPMR171_BOARD -DPMR171_TUNER_RELAYS -DPMR171_CRASH_AT=${PMR171_CRASH_AT:-0x14}${PMR171_CRASH_HANG:+ -DPMR171_CRASH_HANG}" firmware-pmr171-crash &&
                     "$ROOT/tools/check-pmr171-layout.sh" "$OUT/fw-i40h7-pmr171-crash.elf" --crash-test || rc=1 ;;
  firmware-pmr171-devbias)  # bias-offset: the release's flags and the developer row for the bias on 10 and 17 m
                   guardtest || rc=1
                   one firmware "-DUI_BRD_OVI40 -DRF_BRD_MCHF -DRF_BRD_OVI40 -DPMR171_CAT -DPMR171_BOARD -DPMR171_TUNER_RELAYS -DPMR171_DEV_BIAS" firmware-pmr171-devbias &&
                     "$ROOT/tools/check-pmr171-layout.sh" "$OUT/fw-i40h7-pmr171-devbias.elf" --dev-bias-test &&
                     "$ROOT/tools/check-legacy-symbols.sh" "$OUT/fw-i40h7-pmr171-devbias.elf" &&
                     "$ROOT/tools/check-pmr171-eeprom.sh" "$OUT/fw-i40h7-pmr171-devbias.elf" &&
                     "$ROOT/tools/check-pmr171-nor.sh" "$OUT/fw-i40h7-pmr171-devbias.elf" &&
                     ft817guard &&
                     "$PY" -I "$ROOT/tools/check-pmr171-pins.py" --full "$OUT/fw-i40h7-pmr171-devbias.elf" || rc=1
                   if [ "$rc" -eq 0 ] && "$ROOT/tools/check-pmr171-layout.sh" "$OUT/fw-i40h7-pmr171-devbias.elf" >/dev/null; then
                     echo "dev-bias refusal FAIL: the layout check passes it as a release"; rc=1
                   fi ;;
  firmware-pmr171-unknown)  # test row A9: the release's flags, the board check forced to unknown
                   guardtest || rc=1
                   one firmware "-DUI_BRD_OVI40 -DRF_BRD_MCHF -DRF_BRD_OVI40 -DPMR171_CAT -DPMR171_BOARD -DPMR171_TUNER_RELAYS -DPMR171_TEST_UNKNOWN_BOARD" firmware-pmr171-unknown &&
                     "$ROOT/tools/check-pmr171-layout.sh" "$OUT/fw-i40h7-pmr171-unknown.elf" --unknown-board-test &&
                     "$ROOT/tools/check-legacy-symbols.sh" "$OUT/fw-i40h7-pmr171-unknown.elf" &&
                     "$ROOT/tools/check-pmr171-eeprom.sh" "$OUT/fw-i40h7-pmr171-unknown.elf" &&
                     "$ROOT/tools/check-pmr171-nor.sh" "$OUT/fw-i40h7-pmr171-unknown.elf" &&
                     ft817guard &&
                     "$PY" -I "$ROOT/tools/check-pmr171-pins.py" --full "$OUT/fw-i40h7-pmr171-unknown.elf" || rc=1
                   if [ "$rc" -eq 0 ]; then   # the refusals, on the real file: as a release's ELF, and as a stick's file
                     if "$ROOT/tools/check-pmr171-layout.sh" "$OUT/fw-i40h7-pmr171-unknown.elf" >/dev/null; then
                       echo "unknown-board refusal FAIL: the layout check passes it as a release"; rc=1
                     elif "$PY" -I "$ROOT/tools/make-update.py" "$OUT/fw-i40h7-pmr171-unknown.bin" "$OUT/unknown-refused.bin" 2>&1 | grep -q 'unknown-board test image' && [ ! -e "$OUT/unknown-refused.bin" ]; then
                       echo "unknown-board refusal ok: the layout check and make-update.py refuse the image"
                     else echo "unknown-board refusal FAIL: make-update.py takes it"; rc=1; fi
                   fi ;;
  firmware-pmr171-vubench)  # the bench-only V/UHF image: the release's flags and checks, and firmware/vubench switched on
                   guardtest || rc=1
                   one firmware "-DUI_BRD_OVI40 -DRF_BRD_MCHF -DRF_BRD_OVI40 -DPMR171_CAT -DPMR171_BOARD -DPMR171_TUNER_RELAYS -DPMR171_VU_BENCH=1 -DPMR171_VU_BENCH_IMAGE" firmware-pmr171-vubench &&
                     "$ROOT/tools/check-pmr171-layout.sh" "$OUT/fw-i40h7-pmr171-vubench.elf" --vu-bench-test &&
                     "$ROOT/tools/check-legacy-symbols.sh" "$OUT/fw-i40h7-pmr171-vubench.elf" &&
                     "$ROOT/tools/check-pmr171-eeprom.sh" "$OUT/fw-i40h7-pmr171-vubench.elf" &&
                     "$ROOT/tools/check-pmr171-nor.sh" "$OUT/fw-i40h7-pmr171-vubench.elf" &&
                     ft817guard &&
                     "$PY" -I "$ROOT/tools/check-pmr171-pins.py" --full "$OUT/fw-i40h7-pmr171-vubench.elf" &&
                     "$PY" -I "$ROOT/tools/saicheck/check.py" &&
                     "$ROOT/tools/test-vubench-refused.sh" "$OUT/fw-i40h7-pmr171-vubench" || rc=1 ;;
  firmware-pmr171-boot)
                   one firmware "$BOOTFLAGS" firmware-pmr171-boot &&
                     "$ROOT/tools/check-pmr171-layout.sh" "$OUT/fw-i40h7-pmr171-boot.elf" --no-flash-writes &&
                     "$PY" -I "$ROOT/tools/check-pmr171-pins.py" "$OUT/fw-i40h7-pmr171-boot.elf" || rc=1 ;;
esac
make -s -C "$SRC" "${common[@]}" clean >/dev/null 2>&1
# the PMR171_CAT objects sit next to their sources in firmware/: clean them too
make -s -C "$SRC" "${common[@]}" CONFIGFLAGS=-DPMR171_CAT clean-firmware >/dev/null 2>&1
# and the boot test's own objects (drivers/pmr171, the ST7789V driver)
make -s -C "$SRC" "${common[@]}" CONFIGFLAGS="$BOOTFLAGS" clean >/dev/null 2>&1
exit $rc
