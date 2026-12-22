#!/bin/sh
# fix-6-1 1: UiConfiguration_SaveEepromValues keeps Pmr171Flash_SaveEnd's error on the PMR-171: no
# "retval = HAL_OK" after the SaveEnd call (one showed a failed save as "Saving settings finished").
f=${1:-../uhsdr/mchf-eclipse/drivers/ui/ui_configuration.c}
body=$(awk '/^uint16_t UiConfiguration_SaveEepromValues\(void\)/{on=1} on{print} on&&/^}/{exit}' "$f")
echo "$body" | grep -q 'Pmr171Flash_SaveEnd()' || { echo "save_result: no SaveEnd call in $f"; exit 1; }
if echo "$body" | sed -n '/Pmr171Flash_SaveEnd()/,$p' | grep -Eq 'retval[[:space:]]*=[[:space:]]*HAL_OK'; then
    echo "save_result: retval = HAL_OK after SaveEnd hides a failed save"; exit 1
fi
echo "save_result: ok"
