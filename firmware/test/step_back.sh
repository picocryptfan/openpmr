#!/bin/bash
# step_back.sh NAME COMMIT OUT SOURCES...: test_stepback.c over one version's own settings code and store (count-freeze).
# COMMIT is unpacked from git into build/stepb-NAME; "" is this tree. Run from firmware/ by the Makefile; CC_FLAGS is its CFLAGS.
set -euo pipefail
name=$1 commit=$2 out=$PWD/$3 here=$PWD
shift 3
d=$PWD/build/stepb-$name
rm -rf "${d:?}"
mkdir -p "$d"
tree=$here/..
if [ -n "$commit" ]; then
  tree=$d/tree
  mkdir "$tree"
  (cd .. && git archive "$commit" firmware tools/swd/storedump.c uhsdr/mchf-eclipse/drivers uhsdr/mchf-eclipse/misc uhsdr/mchf-eclipse/hardware) | tar x -C "$tree"
fi
u=$tree/uhsdr/mchf-eclipse
cfg=$u/drivers/ui/ui_configuration
# the rows of the settings that change what goes out, as they stand in the table; where a row has two forms, the PMR-171's is first
rows='TX_AUDIO_SRC|TX_POWER_LEVEL|TUNE_POWER_LEVEL|TX_AUDIO_COMPRESS|TX_DISABLE|VSWR_PROTECTION_THRESHOLD|NUMBER_OF_ENTRIES'
rows="$rows|PMR171_(TX_RANGE|REGION|WATT|TOT_TIMER|PA_TEMP_LIMIT|PWR_STEPS|PWR_W|LOW_POWER|TX_COMP|VOX_EN|TUNER_ON|SPUR_TX|ACL_MODE|TUNE_HOLD|PWR_PCT|PWR_BY)"
grep -E "^\s*\{ *ConfigEntry_[A-Za-z0-9_]+, *EEPROM_($rows) *," "$cfg.c" | awk -F, '{k = $2; gsub(/ /, "", k)} !seen[k]++' > "$d/rows.c"
n=$(wc -l < "$d/rows.c")
[ "$n" -ge 20 ] || { echo "step back, $name: only $n rows found"; exit 1; }
# their ids and limits; the first define of a name is the PMR-171's
{ grep -hE '^#define +(EEPROM_[A-Z0-9_]+|PMR171_PWR_W_STORE_MAX|PMR171_STORE_COUNT)\s' "$cfg.h"
  grep -rhE '^\s*#define\s+(TX_AUDIO_(MAX_ITEMS|DIGIQ|COMPRESSION_(MIN|MAX|DEFAULT))|PMR171_(POWER_STEPS|TX_LOCK_DEFAULT|TOT_DEFAULT|TX_COMP_MAX)|VOX_ENABLE_DEFAULT)\s' \
    "$u/drivers" "$u/hardware" "$tree/firmware/vox" --include=*.h
} | tr -d '\r' | awk '!seen[$2]++' > "$d/defs.h"
awk -f "$here/test/glue_cut.awk" -v re='^int mv_cfg_has_record[(]' "$tree/firmware/mainview/mainview.c" > "$d/load.c"
awk '/^static uint16_t UiWriteSettingEEPROM_UInt16\(uint16_t addr, uint16_t set_val\)/{p=1} p&&/^#ifdef PMR171_BOARD/{exit} p{print}' "$cfg.c" >> "$d/load.c"
if [ -n "$commit" ]; then
  awk -f "$here/test/glue_cut.awk" -v re='^static uint16_t __attribute__ [(][(]noinline[)][)] UiWriteSettingEEPROM_U?[Ii]nt32_16[(]' "$cfg.c" >> "$d/load.c"
else                                      # this version's whole save, its band and filter memories too
  awk '/^static uint16_t __attribute__ \(\(noinline\)\) UiWriteSettingEEPROM_UInt32_16/{p=1} p&&/^#if 0/{exit} p{print}' "$cfg.c" >> "$d/load.c"
  awk '/^static uint16_t UiWriteSettingEEPROM_Filter\(/{p=1} p{print} p&&/^}/{exit}' "$cfg.c" >> "$d/load.c"
fi
awk '/^#define STORE_NOT_OLD/{p=1} p&&/^#endif/{exit} p{print}' "$cfg.c" >> "$d/load.c"
awk -f "$here/test/glue_cut.awk" -v re='^(static )?(void|bool|int32_t|uint16_t) (__attribute__ [(][(]noinline[)][)] )?(UiReadSettingEEPROM_(UInt8|UInt8x2|UInt16|Int16|UInt32_16|Int32_16)|UiConfiguration_(ReadConfigEntryData|WriteConfigEntryData|ReadConfigEntries|NeedsDefaultIndex|HasRecord))[(]' "$cfg.c" >> "$d/load.c"
# the settings load itself, to the end of the power's part
awk '/^void UiConfiguration_LoadEepromValues\(/{p=1} p&&/dead-settings-2:/{print "#endif\n}"; ok=1; exit} p{print} END{exit !ok}' "$cfg.c" >> "$d/load.c"
if [ -z "$commit" ]; then
  awk '/^\/\/ save-result: a save.s result/{p=1} p&&/^#ifdef PMR171_BOARD/{exit} p{print}' "$cfg.c" >> "$d/load.c"
  awk '/^uint16_t UiConfiguration_SaveEepromValues\(/{p=1} p{print} p&&/^}/{exit}' "$cfg.c" >> "$d/load.c"
fi
cd "$tree/firmware"
f=$u/misc
# shellcheck disable=SC2086
cc $CC_FLAGS -Wno-unused -DSTM32H7 -DPMR171_BOARD -Itest/flash_stub -Itest -I"$f/v_eprom" -I"$u/drivers/pmr171" \
  -DFLASH_SRC="\"$f/v_eprom/uhsdr_flash.c\"" -DCONFIG_STORAGE_SRC="\"$f/config_storage.h\"" -DSB_FLASH_TEST="\"$PWD/test/test_flash_store.c\"" \
  -DSB_ROWS="\"$d/rows.c\"" -DSB_DEFS="\"$d/defs.h\"" -DSB_LOAD="\"$d/load.c\"" -DSB_NAME="\"$name\"" -DSB_"$name" \
  "$here/test/test_stepback.c" "$@" -o "$out" -lm
[ -z "$commit" ] || rm -rf "${tree:?}"
