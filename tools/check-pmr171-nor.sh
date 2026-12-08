#!/usr/bin/env bash
# Check that a PMR-171 firmware ELF can only read the board's SPI NOR flash (SPI2, select PG3;
# docs/reports/nor-flash.md). Its use by the stock firmware is not fully known, so no
# program, erase or write-enable command may be reachable. Fails unless:
# 1. norflash_guard (firmware/norflash) is in the image: 10 bytes, 'NFro' then 03 05 9F 5A AB 90,
#    the read, status, JEDEC ID and SFDP commands, and nothing else;
# 2. no NOR writer's name is in the symbols (nm, suffixes cut) or the debug info
#    (DW_AT_name, which names inlined functions too);
# 3. Pmr171Nor_Xfer, the one function that lowers PG3 (tools/check-pmr171-pins.py holds it
#    to that), gates on the list: it calls norflash_cmd_ok or loads norflash_guard's address.
# Every command byte goes through Pmr171Nor_Xfer, so with 1 and 3 nothing but the four
# read commands can reach the chip. Needs an ELF with debug info (the fork builds -g3).
# Negative test: tools/nor-negtest/rogue_nor.c fails all three (tools/build-uhsdr.sh norneg).
# Usage: tools/check-pmr171-nor.sh <elf>
set -u
elf=${1:?usage: $0 <elf>}
[ -r "$elf" ] || { echo "nor: cannot read $elf"; exit 2; }
OBJDUMP=arm-none-eabi-objdump NM=arm-none-eabi-nm
WRITERS="norflash_write norflash_program norflash_page_program norflash_erase norflash_sector_erase
 norflash_block_erase norflash_chip_erase norflash_write_enable norflash_write_status
 Pmr171Nor_Write Pmr171Nor_Erase Pmr171Nor_Program W25QXX_Write W25QXX_Write_NoCheck W25QXX_Write_Page
 W25QXX_Erase_Sector W25QXX_Erase_Chip W25QXX_Write_Enable W25QXX_Write_SR"
fail=0
bad() { echo "nor FAIL: $*"; fail=1; }
syms=$($NM -S --defined-only "$elf") || { echo "nor: nm failed"; exit 2; }

# 1. the guard list
g=$(awk '$4 == "norflash_guard" { print $1, $2 }' <<<"$syms")
gaddr=
if [ -z "$g" ]; then
  bad "no norflash_guard list in the image"
else
  read -r gaddr sz <<<"$g"
  w=$($OBJDUMP -s --start-address=$((0x$gaddr)) --stop-address=$((0x$gaddr + 10)) "$elf" 2>/dev/null |
      awk '/^ [0-9a-f]+ / { for (i = 2; i <= 5 && i <= NF; i++) if (length($i) <= 8 && $i ~ /^[0-9a-f]+$/) s = s $i }
           END { print substr(s, 1, 20) }')
  [ $((0x$sz)) -eq 10 ] && [ "$w" = "4e46726f03059f5aab90" ] ||
    bad "norflash_guard is not 'NFro' 03 05 9F 5A AB 90 (found $w): a write command could pass the gate"
fi

# 2. no writer's name
$OBJDUMP -h "$elf" | grep -q ' \.debug_info ' || bad "no debug info: inlined writers can't be ruled out"
names=$( { awk 'NF >= 3 { split($NF, a, "."); print a[1] }' <<<"$syms"
           $OBJDUMP --dwarf=info "$elf" 2>/dev/null | awk '/DW_AT_(name|linkage_name)/ { print $NF }'; } | sort -u)
for wr in $WRITERS; do
  grep -qx "$wr" <<<"$names" && bad "a NOR writer is in the image: $wr"
done

# 3. the select function gates on the list
x=$(awk '$4 == "Pmr171Nor_Xfer" { print $1, $2 }' <<<"$syms")
if [ -z "$x" ]; then
  bad "no Pmr171Nor_Xfer (the NOR select function) in the image"
else
  read -r xaddr xsz <<<"$x"
  d=$($OBJDUMP -d --start-address=$((0x$xaddr & ~1)) --stop-address=$(( (0x$xaddr & ~1) + 0x$xsz )) "$elf")
  if ! grep -q '<norflash_cmd_ok>' <<<"$d" && ! { [ -n "$gaddr" ] && grep -qi "\.word[[:space:]]*0x0*${gaddr#0}\b" <<<"$d"; }; then
    bad "Pmr171Nor_Xfer neither calls norflash_cmd_ok nor loads norflash_guard: its select is not gated"
  fi
fi

[ $fail -eq 0 ] && echo "nor ok: guard list 03 05 9F 5A AB 90, no writer, Pmr171Nor_Xfer gated"
exit $fail
