#!/usr/bin/env bash
# Check that a PMR-171 firmware ELF can't write the serial EEPROM, which holds the
# unit's factory calibration (docs/reports/calib-format.md). With -DPMR171_BOARD the
# fork compiles out every EEPROM writer (uhsdr misc/serial_eeprom.c, config_storage.c).
# Fails unless:
# 1. the pmr171_eeprom_guard table is in the image ('EEro', then 0 write paths);
# 2. no EEPROM writer's name is anywhere in the image: not as a symbol, and not in
#    the debug info, which names functions that LTO inlined into their callers too.
# 3. the pmr171_softi2c_guard table is in the image ('SI2r', the refused range
#    0x50-0x57, at most 2 address bytes on a read), and so are the names of the
#    expander bus's calls and its refusal (firmware/softi2c: softi2c_refused, which
#    both calls run before touching the bus), so the bus the EEPROM sits on has the
#    refusal at the bus itself.
# So it needs an ELF built with debug info (the fork builds with -g3).
# Negative test: it fails on the upstream OVI40 ELF (build/uhsdr/fw-i40h7.elf).
# Usage: tools/check-pmr171-eeprom.sh <elf>
set -u
elf=${1:?usage: $0 <elf>}
[ -r "$elf" ] || { echo "eeprom: cannot read $elf"; exit 2; }
OBJDUMP=arm-none-eabi-objdump NM=arm-none-eabi-nm
command -v $OBJDUMP >/dev/null || { echo "eeprom: $OBJDUMP not found"; exit 2; }
WRITERS="SerialEEPROM_24Cxx_Write SerialEEPROM_24Cxx_WriteBulk SerialEEPROM_WriteVariable
 SerialEEPROM_UpdateVariable SerialEEPROM_Set_UseStateInSignature SerialEEPROM_Detect
 SerialEEPROM_24Cxx_DetectProbeHardware SerialEEPROM_Clear_Variable SerialEEPROM_Clear_AllVariables
 SerialEEPROM_Clear_Signature ConfigStorage_CopyFlash2Serial ConfigStorage_CopyRAMCache2Serial
 ConfigStorage_CopyArray2Serial"
fail=0
bad() { echo "eeprom FAIL: $*"; fail=1; }

# 1. the guard table: its symbol, 8 bytes, 'EEro' and 0
g=$($NM -S "$elf" | awk '$4 == "pmr171_eeprom_guard" { print $1, $2 }')
if [ -z "$g" ]; then
  bad "no pmr171_eeprom_guard table (built without -DPMR171_BOARD?)"
else
  read -r addr sz <<<"$g"
  w=$($OBJDUMP -s --start-address=$((0x$addr)) --stop-address=$((0x$addr + 8)) "$elf" 2>/dev/null |
      awk '/^ [0-9a-f]+ / { print $2 $3 }')
  [ $((0x$sz)) -eq 8 ] && [ "$w" = "4545726f00000000" ] || bad "pmr171_eeprom_guard is not 'EEro', 0 write paths"
fi

# 2. no writer's name in the symbols or the debug info
$OBJDUMP -h "$elf" | grep -q ' \.debug_info ' || bad "no debug info: inlined writers can't be ruled out"
found=$(python3 -I - "$elf" $WRITERS <<'PY'
import sys
data = open(sys.argv[1], "rb").read()
print(" ".join(n for n in sys.argv[2:] if b"\0" + n.encode() + b"\0" in data))
PY
)
[ -z "$found" ] || bad "EEPROM writers in the image: $found"

# 3. the soft I2C refusal: its table and its names
g=$($NM -S "$elf" | awk '$4 == "pmr171_softi2c_guard" { print $1, $2 }')
if [ -z "$g" ]; then
  bad "no pmr171_softi2c_guard table (no expander bus?)"
else
  read -r addr sz <<<"$g"
  w=$($OBJDUMP -s --start-address=$((0x$addr)) --stop-address=$((0x$addr + 8)) "$elf" 2>/dev/null |
      awk '/^ [0-9a-f]+ / { print $2 $3 }')
  [ $((0x$sz)) -eq 8 ] && [ "$w" = "5349327250570200" ] || bad "pmr171_softi2c_guard is not 'SI2r', 0x50-0x57, 2"
fi
BUSCALLS="softi2c_refused softi2c_write softi2c_write_read"
missing=$(python3 -I - "$elf" $BUSCALLS <<'PY'
import sys
data = open(sys.argv[1], "rb").read()
print(" ".join(n for n in sys.argv[2:] if b"\0" + n.encode() + b"\0" not in data))
PY
)
[ -z "$missing" ] || bad "soft I2C refusal not in the image: $missing"

[ $fail -eq 0 ] && echo "eeprom ok: guard table in place, none of $(echo $WRITERS | wc -w) EEPROM writers in the symbols or debug info, soft I2C refusal in place"
exit $fail
