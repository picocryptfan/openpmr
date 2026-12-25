#!/bin/bash
# pwr_old.sh NAME COMMIT HARNESS OUT INCLUDES-AND-SOURCES...: test_pwr_b11.c over an older build's own code (watts-power,
# watts-fix). COMMIT is unpacked from git into build/old-NAME; HARNESS is the commit whose test_pwrfloor_glue.c and
# Makefile cut the code out and stand in for the rest: COMMIT itself, or a later one where its own cut less (test.13).
# Run from firmware/ by the Makefile; CC_FLAGS is its CFLAGS.
set -euo pipefail
name=$1 commit=$2 harness=$3 out=$PWD/$4
shift 4
d=$PWD/build/old-$name here=$PWD
rm -rf "${d:?}"
mkdir -p "$d"
(cd .. && git archive "$commit" firmware uhsdr/mchf-eclipse/drivers/pmr171 uhsdr/mchf-eclipse/drivers/ui tools/ccdep.sh) | tar x -C "$d"
if [ "$harness" != "$commit" ]; then
  for f in firmware/Makefile firmware/test/test_pwrfloor_glue.c; do git show "$harness:$f" > "$d/$f"; done
  # a name only the harness's own main calls, which the older tuner glue does not have
  grep -q "Pmr171Tuner_SweepStep" "$d/uhsdr/mchf-eclipse/drivers/pmr171/pmr171_tuner_glue.c" ||
    echo "uint8_t Pmr171Tuner_SweepStep(uint32_t lo, uint32_t hi) { (void)lo; (void)hi; return 1; }" >> "$d/firmware/test/test_pwrfloor_glue.c"
fi
[ "$harness" = "$commit" ] || CC_FLAGS="$CC_FLAGS -Wno-unused-function"
make -s -C "$d/firmware" CFLAGS="$CC_FLAGS" build/test_pwrfloor_glue 2>build/old.err || { grep -m5 -E "error:|undefined" build/old.err; exit 1; }
grep -q DEMOD_SAM "$d/firmware/test/test_pwrfloor_glue.c" || CC_FLAGS="$CC_FLAGS -DDEMOD_SAM=99"   # any mode with no kind of its own
ui=$d/uhsdr/mchf-eclipse/drivers/ui/ui_configuration.c
awk '/ UiReadSettingEEPROM_UInt16\(uint16_t addr/{p=1} p{print} p&&/^}/{exit}' "$ui" > "$d/read.c"
sed -n 's/^ *\({ ConfigEntry_UInt16, EEPROM_PMR171_PWR_W, .*}\),.*/\1/p' "$ui" > "$d/row.c"
[ "$(wc -l < "$d/row.c")" = 1 ] || { echo "pwr $name: the power's row not found"; exit 1; }
cd "$d/firmware"
# shellcheck disable=SC2086
cc $CC_FLAGS -Ituner -DOLD_NAME="\"$name\"" -DB11_TEST="\"$PWD/test/test_pwrfloor_glue.c\"" -DB11_READ="\"$d/read.c\"" -DB11_ROW="\"$d/row.c\"" \
  -DWFLOOR_FNS="\"$PWD/build/wfloor_fns.c\"" -DRMSTEPS="\"$PWD/build/wfloor_rm.c\"" -DTUNFNS="\"$PWD/build/wfloor_tun.c\"" \
  "$here/test/test_pwr_b11.c" "$@" -o "$out" -lm
