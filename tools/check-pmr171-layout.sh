#!/usr/bin/env bash
# Check that a firmware ELF fits the PMR-171 flash layout (128 KB sectors):
# sector 0 stock bootloader, 1-11 the app (0x08020000-0x0817FFFF, layout-11),
# 12-13 the store (0x08180000-0x081BFFFF), 14-15 the unit's calibration.
# Fails unless every loadable section lies in sectors 1-11, the vector table sits
# at 0x08020000 (where the stock bootloader jumps) with its reset vector inside
# the app, and the config store and the flash guard's window (the
# pmr171_flash_layout table, uhsdr misc/v_eprom/uhsdr_flash.c) lie in 12-13.
# With --no-flash-writes (the boot test image) the image must instead hold no flash
# writer at all: no pmr171_flash_layout table, no Flash_Erase, Flash_Program or
# HAL_FLASH_Program/HAL_FLASHEx_Erase.
# Usage: tools/check-pmr171-layout.sh <elf> [--no-flash-writes]
set -u
elf=${1:?usage: $0 <elf> [--no-flash-writes|--crash-test|--unknown-board-test|--dev-bias-test|--vu-bench-test]}
noflash=0 crash=0 unknown=0 devbias=0 vubench=0
case ${2:-} in
  '') ;;
  --no-flash-writes) noflash=1 ;;
  --crash-test) crash=1 ;;
  --unknown-board-test) unknown=1 ;;
  --vu-bench-test) vubench=1 ;;
  --dev-bias-test) devbias=1 ;;
  *) echo "usage: $0 <elf> [--no-flash-writes|--crash-test|--unknown-board-test|--dev-bias-test|--vu-bench-test]"; exit 2 ;;
esac
[ -r "$elf" ] || { echo "layout: cannot read $elf"; exit 2; }
OBJDUMP=arm-none-eabi-objdump NM=arm-none-eabi-nm
command -v $OBJDUMP >/dev/null || { echo "layout: $OBJDUMP not found"; exit 2; }
APP_LO=$((0x08020000)) APP_HI=$((0x08180000)) CFG_LO=$((0x08180000)) CFG_HI=$((0x081C0000))
fail=0
bad() { echo "layout FAIL: $*"; fail=1; }
hex() { printf '0x%08x' "$1"; }

# words <addr> <count>: little-endian 32-bit words from the image at addr
words() {
  local a=$1 n=$2
  $OBJDUMP -s --start-address="$a" --stop-address=$((a + 4 * n)) "$elf" 2>/dev/null |
    awk '/^ [0-9a-f]+ / { for (i = 2; i <= 5 && $i ~ /^[0-9a-f]+$/; i++) s = s $i } END { print s }' |
    fold -w8 | head -n "$n" |
    while read -r w; do [ ${#w} -eq 8 ] && echo $((0x${w:6:2}${w:4:2}${w:2:2}${w:0:2})); done
}

# 1. every loadable section (by load address) in sectors 1-11
lowest=$((0xFFFFFFFF)) n=0
while read -r name size lma; do
  size=$((0x$size)) lma=$((0x$lma)); [ "$size" -eq 0 ] && continue
  n=$((n + 1)); [ "$lma" -lt "$lowest" ] && lowest=$lma
  if [ "$lma" -lt $APP_LO ] || [ $((lma + size)) -gt $APP_HI ]; then
    bad "section $name $(hex $lma)-$(hex $((lma + size - 1))) outside $(hex $APP_LO)-$(hex $((APP_HI - 1)))"
  fi
done < <($OBJDUMP -h "$elf" | awk '/^ *[0-9]+ / { name = $2; size = $3; lma = $5; next }
                                   /LOAD/ && name != "" { print name, size, lma; name = "" }')
[ "$n" -gt 0 ] || bad "no loadable sections"

# 2. vector table at the app base, reset vector inside the app, VTOR source matches
[ "$lowest" -eq $APP_LO ] || bad "lowest load address $(hex $lowest), not $(hex $APP_LO)"
mapfile -t vec < <(words $APP_LO 8)
if [ "${#vec[@]}" -lt 2 ]; then
  bad "no vector table at $(hex $APP_LO)"
else
  reset=$(( vec[1] & ~1 ))
  { [ "$reset" -ge $APP_LO ] && [ "$reset" -lt $APP_HI ]; } || bad "reset vector $(hex "${vec[1]}") outside the app"
  # word 7: the models the image is for (firmware/fwwriter/fw_mark.h), the PMR-171's bit; the boot test image has none
  [ "$noflash" -eq 1 ] || [ "${vec[7]:-0}" -eq $((0x4D504F40)) ] ||
    bad "no model mark: vector word 7 is $(hex "${vec[7]:-0}"), not 0x4d504f40"
fi
isr=$($NM "$elf" | awk '$3 == "_linker_isr_loc" { print $1 }')
[ "${isr:+0x$isr}" = "$(printf '0x%08x' $APP_LO)" ] || bad "_linker_isr_loc (VTOR) is ${isr:-missing}, not $(hex $APP_LO)"

# 6. the startup code copies .data from _sidata: it must be .data's load address and the copied
# length .data's size, or the RAM image starts as erased flash (image R, 2 Dec 2026: _sidata
# pointed past .bank2_ro and the first call through .init_array jumped to 0xfffffffe)
read -r dsz dlma < <($OBJDUMP -h "$elf" | awk '$2 == ".data" { print $3, $5 }')
sym() { $NM "$elf" | awk -v n="$1" '$3 == n { print $1 }'; }
sid=$(sym _sidata) sda=$(sym _sdata) eda=$(sym _edata)
if [ -z "${dlma:-}" ] || [ -z "$sid" ] || [ -z "$sda" ] || [ -z "$eda" ]; then
  bad "no .data section or no _sidata/_sdata/_edata"
else
  [ $((0x$sid)) -eq $((0x$dlma)) ] || bad "_sidata 0x$sid is not .data's load address 0x$dlma"
  [ $((0x$eda - 0x$sda)) -eq $((0x$dsz)) ] || bad "_edata - _sdata is $((0x$eda - 0x$sda)), .data is $((0x$dsz)) bytes"
fi

# 3. config store and guard window in sectors 12-13 (or, with --no-flash-writes, no writer)
# the mode arena (0x30008000-0x30047fff: SRAM1 from 32k, SRAM2, SRAM3) holds pmr171_fx_arena alone
AR_LO=$((0x30008000)) AR_HI=$((0x30048000)) ar=""
while read -r a _ s; do
  [ ${#a} -eq 8 ] || continue
  v=$((0x$a)); [ $v -ge $AR_LO ] && [ $v -lt $AR_HI ] || continue
  case $s in pmr171_fx_arena|_sfxarena|_efxarena) ;; *) ar="$ar$s " ;; esac
done < <($NM "$elf")
[ -z "$ar" ] || bad "statics in the mode arena $(hex $AR_LO)-$(hex $((AR_HI - 1))): ${ar% }"
while read -r _ sn sz vma _; do
  [ "$sn" = .fxarena ] && continue
  lo=$((0x$vma)) hi=$((0x$vma + 0x$sz)); [ $((0x$sz)) -gt 0 ] && [ $lo -lt $AR_HI ] && [ $hi -gt $AR_LO ] && ar="$ar$sn "
done < <($OBJDUMP -h "$elf" | awk '$1 ~ /^[0-9]+$/')
[ -z "$ar" ] || bad "in the mode arena $(hex $AR_LO)-$(hex $((AR_HI - 1))): ${ar% }"
# 5. flash sectors 8-11 (bank 2, 0x08100000-0x0817ffff) hold read-only tables (.bank2_ro in the
# linker script) and main-loop-only code (.bank2_text, BANK2_CODE in firmware/include/bank2.h):
# no other code there, at least B1_MIN_FREE free in bank 1 (0x08020000-0x080fffff) and 4 KB in sectors 8-9 (8-11 with PAST_9), and no bank-2 read,
# no bank-2 function and no store write (Flash_Erase, Flash_Program, the HAL's erase and program)
# reachable from an interrupt handler (*_Handler, *_IRQHandler, but Reset_Handler, and the HAL's DMA
# callbacks, *_DMA*Cplt and *_DMA*Error, which the DMA handler calls through pointers: the audio
# interrupt's work hangs from SAI_DMARxCplt and SAI_DMARxHalfCplt) by direct calls and branches. With no threads, bank 2 is then read and run only in the main loop, and so never
# while the store erases or programs there. A bank-2 function's address may be taken (a code
# literal, a movw/movt pair into one register, a word in a data section; odd, a Thumb function
# pointer: an even one is data, such as the end of .bank2_ro that crt's frame_dummy holds) only where
# tools/bank2-addr-allow.txt lists it, reviewed by hand: a call through a pointer is not followed.
# A word that lies whole in a table of tools/bank2-plain-tables.txt is no address: each is an array of 8- or
# 16-bit integers, which tools/check-bank2plain.py proves from its header at every run.
# No bank-2 function reaches a store write by direct calls, and Flash_Erase and Flash_Program
# reach no bank-2 function. The channel manager calls the channel store through its backend's
# pointers, so its writers (CHAN_STORE: every function of firmware/channel/channel_manager.c that
# calls s_be.store*, and what calls write_rec; tools/layout-negtest checks the list against the
# source) count as store writes for a bank-2 caller; its reads (chan_get) don't. chanui_tx_off, which
# the TX check asks, is not in bank 2 and reaches no bank-2 function. A function that reaches a store
# write may not have its address in bank 2 either (a callback table among a moved file's read-only data,
# or a pointer a bank-2 function builds): bank-2 code could call it there. An interrupt that gets to bank 2 through a pointer in an
# object is found by tools/check-bank2ptr.py, run here too. Misses other calls through a
# pointer (a callback table in RAM, a pointer a caller passes in), a CHAN_STORE function inlined into a bank-2 one (LTO: chanui.c and chansets.c are built
# without it), a pointer built otherwise (movw and
# movt into different registers, arithmetic), and a data word not 4-byte aligned.
CHAN_STORE="chan_write_wire|write_rec|chan_write_record|chan_write_record_ext|chan_set_ext"
B2_LO=$((0x08100000)) B2_HI=$((0x08180000)) B2_MIN_FREE=4096
# Bank 1's floor is room for the next round of merges (docs/flash-design.md, 5): 64 KB. It was 24 KB for one release, 1.0-beta1-test.15,
# the last that ends in sector 9 (PAST_9 0).
# layout-11: the image ends in sector 9 until a release whose writer takes sectors 1-11 is out: no older radio can write a
# longer one over the cable, and by USB stick a longer one erases the settings a release up to 1.0-beta1-test.13 keeps in 10-11
# (docs/reports/layout-11.md). PAST_9=1: the release after 1.0-beta1-test.15, whose writer is the first to take them, uses
# sectors 10-11, and the 4 KB floor is at the end of 11. 0 closes them again. tools/make-update.py and tools/release-files.sh read
# this line, so it stays "PAST_9=" and one digit. Nothing in the environment changes it; the negative tests run a copy with 0.
PAST_9=1
B2_END=$B2_HI B1_MIN_FREE=65536
if [ "$PAST_9" != 1 ]; then B2_END=$((0x08140000)) B1_MIN_FREE=24576; fi
[ $vubench -eq 0 ] || [ $B1_MIN_FREE -le 49152 ] || B1_MIN_FREE=49152   # the bench image is merged into nothing: less room kept
end1=$APP_LO end2=$B2_LO b2=0
while read -r name size lma; do
  size=$((0x$size)) lma=$((0x$lma)); [ "$size" -eq 0 ] && continue
  if [ "$lma" -lt $B2_LO ]; then [ $((lma + size)) -gt $end1 ] && end1=$((lma + size))
  elif [ "$lma" -lt $B2_HI ]; then b2=$((b2 + size)); [ $((lma + size)) -gt $end2 ] && end2=$((lma + size)); fi
done < <($OBJDUMP -h "$elf" | awk '/^ *[0-9]+ / { name = $2; size = $3; lma = $5; next }
                                   /LOAD/ && name != "" { print name, size, lma; name = "" }')
echo "layout: bank 1 $((end1 - APP_LO)) B used, $((B2_LO - end1)) B free; sectors 8-$(((B2_END - 0x08000000) / 0x20000 - 1)) $b2 B, $((B2_END - end2)) B free"
[ $((B2_LO - end1)) -ge $B1_MIN_FREE ] ||
  bad "$((B2_LO - end1)) B free in bank 1 (image ends at $(hex $end1)), under $B1_MIN_FREE"
[ $((B2_END - end2)) -ge $B2_MIN_FREE ] ||
  bad "$((B2_END - end2)) B free in bank 2 up to $(hex $((B2_END - 1))) (the image ends at $(hex $end2)), under $B2_MIN_FREE"
# the firmware reads the old settings pages, and answers FLASH_READ, by _ebank2 (the linker script): it must be the real end,
# or a section linked after .bank2_text would be taken for a page's room
eb2=$($NM "$elf" | awk '$3 == "_ebank2" { print $1 }')
if [ -z "$eb2" ]; then bad "no _ebank2: the firmware can't tell where its image ends"
elif [ $((0x$eb2)) -ne $end2 ]; then bad "_ebank2 is $(hex $((0x$eb2))), but the image ends at $(hex $end2)"; fi
code=$($OBJDUMP -h "$elf" | awk -v lo=$B2_LO -v hi=$B2_HI '
  function h(s,  i, n, c) { n = 0; s = tolower(s)
    for (i = 1; i <= length(s); i++) { c = index("0123456789abcdef", substr(s, i, 1)); if (!c) break; n = n * 16 + c - 1 }
    return n }
  /^ *[0-9]+ / { name = $2; size = h($3); vma = h($4); lma = h($5); next }
  /CODE/ && name != "" && name != ".bank2_text" && size > 0 && ((vma < hi && vma + size > lo) || (lma < hi && lma + size > lo)) { print name }
  { name = "" }' | tr '\n' ' ')
code=$code$($OBJDUMP -t "$elf" | awk -v lo=$B2_LO -v hi=$B2_HI '
  function h(s,  i, n, c) { n = 0; s = tolower(s)
    for (i = 1; i <= length(s); i++) { c = index("0123456789abcdef", substr(s, i, 1)); if (!c) break; n = n * 16 + c - 1 }
    return n }
  $1 ~ /^[0-9a-f]+$/ && substr($0, 16, 1) == "F" && $0 !~ /[ \t]\.bank2_text[ \t]/ { a = h($1); if (a >= lo && a < hi) print $NF }' | tr '\n' ' ')
[ -z "$code" ] || bad "code in bank 2 (sectors 8-11): ${code% }"
while IFS=$'\t' read -r what path; do
  bad "$what reachable from an interrupt: ${path//>/ > }"
done < <($OBJDUMP -d --no-show-raw-insn "$elf" | awk -v lo=$B2_LO -v hi=$B2_HI '
  function h(s,  i, n, c) { n = 0; s = tolower(s); sub(/^0x/, "", s)
    for (i = 1; i <= length(s); i++) { c = index("0123456789abcdef", substr(s, i, 1)); if (!c) break; n = n * 16 + c - 1 }
    return n }
  # a function is its start address: two static functions of one name (LTO keeps both) are two nodes
  /^[0-9a-f]+ <.*>:$/ { f = $1; sub(/^0+/, "", f); if (f == "") f = "0"; nm[f] = substr($2, 2, length($2) - 3); a = h($1); if (a >= lo && a < hi) b2[f] = 1; next }
  f == "" { next }
  /\t\.word\t0x/ { v = h($NF); if (v >= lo && v < hi) rd[f] = 1 }
  /\tmovt\t/ && /@ 0x/ { v = h($NF); if (v >= int(lo / 65536) && v < int(hi / 65536)) rd[f] = 1 }
  /\t(b[a-z.]*|cbn?z)\t.*<[^>]+>/ {
    t = $0; sub(/.*</, "", t); sub(/>.*/, "", t); o = ""; if ((i = index(t, "+0x")) > 0) { o = substr(t, i + 3); t = substr(t, 1, i - 1) }
    if (o != "" && t == nm[f]) next   # a branch inside the function
    a = $0; sub(/ <[^<]*$/, "", a); sub(/.*[ \t]/, "", a); if (o != "") a = sprintf("%x", h(a) - h(o))
    if (a != f) e[f] = e[f] " " a }
  END {
    n = 0
    for (g in nm) if (nm[g] ~ /(_(IRQ)?Handler|_DMA[A-Za-z]*(Cplt|Error))(\.|$)/ && nm[g] !~ /^Reset_Handler(\.|$)/) { q[n++] = g; seen[g] = 1; via[g] = nm[g] }
    for (i = 0; i < n; i++) {
      g = q[i]
      if (rd[g]) print "bank-2-read\t" via[g]
      if (b2[g]) print "bank-2-code\t" via[g]
      if (nm[g] ~ /^(Flash_Erase|Flash_Program|HAL_FLASHEx_Erase|HAL_FLASH_Program|FLASH_Erase_Sector)(\.|$)/) print "store-write\t" via[g]
      m = split(e[g], c, " ")
      for (j = 1; j <= m; j++) if (!(c[j] in seen)) { seen[c[j]] = 1; via[c[j]] = via[g] ">" ((c[j] in nm) ? nm[c[j]] : c[j]); q[n++] = c[j] }
    }
  }' | sort -u | sed 's/^bank-2-read/a bank-2 read/; s/^bank-2-code/bank-2 code/; s/^store-write/a store write/' | head -20)
# the same through a pointer in an object a handler names, as the image first sets it (check-bank2ptr.py says what it misses)
ptr=$(python3 -I "$(dirname "${BASH_SOURCE[0]}")/check-bank2ptr.py" "$elf"); rc=$?
while read -r text; do [ -z "$text" ] || bad "an interrupt reaches bank 2 through a pointer: $text"; done <<<"$ptr"
[ $rc -eq 0 ] || [ $rc -eq 3 ] || bad "check-bank2ptr.py did not run (exit $rc)"
allow=${BANK2_ALLOW:-$(dirname "${BASH_SOURCE[0]}")/bank2-addr-allow.txt}
[ -r "$allow" ] || bad "no bank-2 address allowlist $allow"
tools=$(dirname "${BASH_SOURCE[0]}") plain=""
tables=$(python3 -I "$tools/check-bank2plain.py" "${BANK2_PLAIN:-$tools/bank2-plain-tables.txt}" <($NM -S "$elf") "${BANK2_ROOT:-$tools/..}"); rc=$?
[ $rc -eq 0 ] || [ $rc -eq 3 ] || bad "check-bank2plain.py did not run (exit $rc)"
while read -r what text; do
  case $what in at) plain="$plain $text" ;; bad) bad "a table that may hold an address in the plain list: $text" ;; esac
done <<<"$tables"
while IFS=$'\t' read -r what text; do
  case $what in
    addr) bad "a bank-2 function's address taken off ${allow##*/}: $text" ;;
    store) bad "bank-2 code on the store's path: ${text//>/ > }" ;;
    storeptr) bad "a store writer's address in bank 2: ${text//>/ > }" ;;
    txoff) bad "bank-2 code in the TX check's chanui_tx_off: ${text//>/ > }" ;;
  esac
done < <(awk -v lo=$B2_LO -v hi=$B2_HI -v allow="$allow" -v chan="$CHAN_STORE" '
  function h(s,  i, n, c) { n = 0; s = tolower(s); sub(/^0x/, "", s)
    for (i = 1; i <= length(s); i++) { c = index("0123456789abcdef", substr(s, i, 1)); if (!c) break; n = n * 16 + c - 1 }
    return n }
  function base(s) { sub(/\..*/, "", s); return s }
  # from s by direct calls: the first path to a function matching re (mode 1) or in bank 2 (mode 2)
  function walk(s, re, mode,   q, seen, via, n, i, g, m, j, c) {
    n = 0; q[n++] = s; seen[s] = 1; via[s] = s
    for (i = 0; i < n; i++) {
      g = q[i]
      if (i > 0 && ((mode == 1 && g ~ re) || (mode == 2 && (g in b2)))) return via[g]
      m = split(e[g], c, " ")
      for (j = 1; j <= m; j++) if (!(c[j] in seen)) { seen[c[j]] = 1; via[c[j]] = via[g] ">" c[j]; q[n++] = c[j] }
    }
    return ""
  }
  BEGIN { while ((getline l < allow) > 0) { sub(/#.*/, "", l); gsub(/[ \t]/, "", l); if (l != "") ok[l] = 1 } }
  FNR == 1 { file++ }
  file == 1 { if ($1 >= lo) dsec[$1] = $2; else tab[$1] = $2; next }
  /^Disassembly of section / { sec = $4; sub(/:$/, "", sec); next }
  /^[0-9a-f]+ <.*>:$/ { f = substr($2, 2, length($2) - 3); fn[f] = 1; all[h($1)] = f; if (sec == ".bank2_text") { b2[f] = 1; at[h($1)] = f }
                        delete wl; next }
  f == "" { next }
  /\t\.word\t0x/ { v = h($NF); if (v >= lo && v < hi) lit[f] = lit[f] " " v; else if (f in b2) tab[v] = f }
  /\tmovw\t[a-z0-9]+, #[0-9]+/ { r = $0; sub(/.*\tmovw\t/, "", r); i = r; sub(/,.*/, "", r); sub(/^[^#]*#/, "", i); sub(/[^0-9].*/, "", i); wl[r] = i + 0 }
  /\tmovt\t/ && /@ 0x/ { r = $0; sub(/.*\tmovt\t/, "", r); sub(/,.*/, "", r)
                         if (r in wl) { v = h($NF) * 65536 + wl[r]; if (v >= lo && v < hi) lit[f] = lit[f] " " v; else if (f in b2) tab[v] = f } }
  /\t(b[a-z.]*|cbn?z)\t.*<[^>]+>/ { t = $0; sub(/.*</, "", t); sub(/[+>].*/, "", t); if (t != f) e[f] = e[f] " " t }
  END {
    for (f in lit) { m = split(lit[f], lv, " ")
      for (j = 1; j <= m; j++) { x = lv[j] - 1; if (lv[j] % 2 == 1 && (x in at) && !(base(at[x]) in ok)) print "addr\t" at[x] " in " f } }
    for (x in at) { y = x + 1; if ((y in dsec) && !(base(at[x]) in ok)) print "addr\t" at[x] " in " dsec[y] }
    sr = "^(Flash_Erase|Flash_Program|HAL_FLASHEx_Erase|HAL_FLASH_Program|FLASH_Erase_Sector|" chan ")(\\.|$)"
    for (g in b2) { if (g ~ sr) print "store\t" g; else { p = walk(g, sr, 1); if (p != "") print "store\t" p } }
    for (x in tab) { y = x - 1; if (x % 2 == 1 && (y in all)) { g = all[y]; p = (g ~ sr) ? g : walk(g, sr, 1); if (p != "") print "storeptr\t" p " in " tab[x] } }
    for (g in fn) if (g ~ /^(Flash_Erase|Flash_Program)(\.|$)/) { p = walk(g, "", 2); if (p != "") print "store\t" p }
    for (g in fn) if (g ~ /^chanui_tx_off(\.|$)/) { p = (g in b2) ? g : walk(g, "", 2); if (p != "") print "txoff\t" p }
  }' <(for s in $($OBJDUMP -h "$elf" | awk '/^ *[0-9]+ / { name = $2; next }
                                         name != "" { if (/LOAD/ && /CONTENTS/ && !/CODE/) print name; name = "" }'); do
       $OBJDUMP -s -j "$s" "$elf" | awk -v s="$s" -v lo=$B2_LO -v hi=$B2_HI -v b1=$APP_LO -v plain="$plain" '
         function h(s,  i, n) { n = 0; for (i = 1; i <= length(s); i++) n = n * 16 + index("0123456789abcdef", substr(s, i, 1)) - 1; return n }
         function in_plain(a,  i) { for (i = 1; i < np; i += 2) if (a >= pl[i] + 0 && a + 4 <= pl[i + 1] + 0) return 1; return 0 }
         BEGIN { np = split(plain, pl, " ") }
         /^ [0-9a-f]+ / { for (i = 2; i <= 5; i++) if (length($i) == 8 && $i ~ /^[0-9a-f]+$/) {
             w = substr($i, 7, 2) substr($i, 5, 2) substr($i, 3, 2) substr($i, 1, 2); v = 0
             for (k = 1; k <= 8; k++) v = v * 16 + index("0123456789abcdef", substr(w, k, 1)) - 1
             if (v % 2 == 1 && v < hi && (v >= lo || (s ~ /^\.bank2/ && v >= b1)) && !in_plain(h($1) + 4 * (i - 2))) print v, s } }'
     done; echo) <($OBJDUMP -d --no-show-raw-insn "$elf") | sort -u | head -20)

if [ $noflash -eq 1 ]; then
  w=$($NM "$elf" | awk '$3 ~ /^(pmr171_flash_layout|Flash_Erase|Flash_Program|HAL_FLASH_Program|HAL_FLASHEx_Erase)$/ { print $3 }' | sort -u | tr '\n' ' ')
  [ -z "$w" ] || bad "flash writer in an image built without one: $w"
  if [ $fail -eq 0 ]; then
    echo "layout ok: $n sections in $(hex $APP_LO)-$(hex $((APP_HI - 1))), reset $(hex "${vec[1]}"), no flash writer"
  fi
  exit $fail
fi
# 4. only Flash_Erase and Flash_Program erase or program: every HAL erase and program takes
# the HAL's state pFlash, so a function holding its address (a literal or movw/movt) runs one,
# called or inlined by LTO; and only they branch to the HAL's erase and program. The HAL's
# own functions (HAL_FLASH*, FLASH_*) are allowed. Misses a call through a pointer.
pf=$($NM -S "$elf" | awk '$4 ~ /^pFlash(\.|$)/ { print $1, $2; exit }')
if [ -z "$pf" ]; then
  bad "no pFlash (the HAL's flash state): can't see who erases and programs"
else
  read -r pa ps <<<"$pf"
  rogue=$($OBJDUMP -d --no-show-raw-insn "$elf" | awk -v lo=$((0x$pa)) -v hi=$((0x$pa + 0x$ps)) '
    function h(s,  i, n, c) { n = 0; s = tolower(s); sub(/^0x/, "", s)
      for (i = 1; i <= length(s); i++) { c = index("0123456789abcdef", substr(s, i, 1)); if (!c) break; n = n * 16 + c - 1 }
      return n }
    function done() { if (f != "" && (hit || (mt == int(lo / 65536) && ml >= lo % 65536 && ml < lo % 65536 + hi - lo))) use[f] = 1 }
    /^[0-9a-f]+ <.*>:$/ { done(); f = substr($2, 2, length($2) - 3); hit = 0; mt = -1; ml = -1; next }
    /\t\.word\t0x/ { v = h($NF); if (v >= lo && v < hi) hit = 1 }
    /\tmovt\t/ && /@ 0x/ { mt = h($NF) }
    /\tmovw\t/ && /@ 0x/ { v = h($NF); if (v >= lo % 65536 && v < lo % 65536 + hi - lo) ml = v }
    /\tb[a-z.]*\t[0-9a-f]+ <(HAL_FLASHEx_Erase|HAL_FLASH_Program|FLASH_Erase_Sector)[.>]/ { use[f] = 1 }
    END { done(); for (g in use) if (g !~ /^(Flash_Erase|Flash_Program)(\.|$)/ && g !~ /^(HAL_FLASH|FLASH_)/) print g }' | sort | tr '\n' ' ')
  [ -z "$rogue" ] || bad "HAL flash erase or program outside Flash_Erase and Flash_Program: ${rogue% }"
fi
lay=$($NM -S "$elf" | awk '$4 == "pmr171_flash_layout" { print $1, $2 }')
if [ -z "$lay" ]; then
  bad "no pmr171_flash_layout table (built without -DPMR171_BOARD?)"
else
  read -r addr sz <<<"$lay"
  mapfile -t L < <(words $((0x$addr)) 4)
  if [ $((0x$sz)) -ne 16 ] || [ "${#L[@]}" -ne 4 ]; then
    bad "pmr171_flash_layout unreadable"
  else
    { [ "${L[0]}" -ge $CFG_LO ] && [ "${L[1]}" -le $CFG_HI ] && [ "${L[0]}" -lt "${L[1]}" ]; } ||
      bad "config store $(hex "${L[0]}")-$(hex $((L[1] - 1))) outside sectors 12-13"
    { [ "${L[2]}" -eq $CFG_LO ] && [ "${L[3]}" -eq $CFG_HI ]; } ||
      bad "flash guard window $(hex "${L[2]}")-$(hex $((L[3] - 1))) is not sectors 12-13"
  fi
fi

# 7. the serial update's writer (drivers/pmr171/fwprog), carried as pmr171_fwprog_blob in sectors 8-9 and
# linked on its own: every section in ITCM (0x00000000, 64 KB) or DTCM after the handoff block
# and below the words a reset must keep (0x20001000-0x2001fbff), no undefined symbol, the flash registers (0x52002000-0x520023ff) only in
# fw_flash_* functions, never OPTKEYR's keys, and the blob the writer's image byte for byte. The writer's
# ELF is the image's name with -fwprog (tools/build-uhsdr.sh copies it) or $FWPROG_ELF.
# With --no-flash-writes the image carries no writer.
# boot-rescue: an image that crashes at start-up on purpose is only ever the crash test image
crashfn=$($NM "$elf" | awk '$3 ~ /^Pmr171Crash_TestImage/ { print $3 }')
[ -z "$crashfn" ] || [ $crash -eq 1 ] || bad "a crash test image (Pmr171Crash_TestImage): never a release"
[ -n "$crashfn" ] || [ $crash -eq 0 ] || bad "--crash-test, but the image has no Pmr171Crash_TestImage"
# test row A9: an image whose board check is forced to unknown is only ever the unknown-board test image
unkfn=$($NM "$elf" | awk '$3 ~ /^Pmr171UnknownBoard_TestImage/ { print $3 }')
[ -z "$unkfn" ] || [ $unknown -eq 1 ] || bad "an unknown-board test image (Pmr171UnknownBoard_TestImage): never a release"
[ -n "$unkfn" ] || [ $unknown -eq 0 ] || bad "--unknown-board-test, but the image has no Pmr171UnknownBoard_TestImage"
# vu-bench: an image that may key 2 m and 70 cm for the bench is only ever the V/UHF bench image
vubfn=$($NM "$elf" | awk '$3 ~ /^Pmr171VuBench_/ { print $3 }' | head -1)
vubimg=$($NM "$elf" | awk '$3 ~ /^Pmr171VuBench_TestImage/ { print $3 }')
[ -z "$vubfn" ] || [ $vubench -eq 1 ] || bad "the V/UHF bench image ($vubfn): never a release"
[ -n "$vubimg" ] || [ $vubench -eq 0 ] || bad "--vu-bench-test, but the image has no Pmr171VuBench_TestImage"
# bias-offset: an image with the developer row for the bias on 10 and 17 m is only ever the bench image
dbfn=$($NM "$elf" | awk '$3 ~ /^(Pmr171DevBias_TestImage|pmr171_dev_bias)/ { print $3 }' | sort | tr '\n' ' ')
[ -z "$dbfn" ] || [ $devbias -eq 1 ] || bad "a bias test image (${dbfn% }): never a release"
case $dbfn in *Pmr171DevBias_TestImage*) ;; *) [ $devbias -eq 0 ] || bad "--dev-bias-test, but the image has no Pmr171DevBias_TestImage" ;; esac
blob=$($NM "$elf" | awk '$3 == "pmr171_fwprog_blob" { print $1 }')
blobend=$($NM "$elf" | awk '$3 == "pmr171_fwprog_blob_end" { print $1 }')
if [ $noflash -eq 1 ]; then
  [ -z "$blob" ] || bad "the --no-flash-writes image carries the writer (pmr171_fwprog_blob)"
elif [ -n "$blob" ]; then
  w=${FWPROG_ELF:-${elf%.elf}-fwprog.elf} wbin=${elf%.elf}-fwprog.bin
  if [ ! -f "$w" ]; then bad "no writer ELF $w beside the image"; else
    dtcm=0 wsz=$((16#$blobend - 16#$blob))
    while read -r _ name size vma lma _; do
      read -r flags
      case $flags in *ALLOC*) ;; *) continue ;; esac
      s=$((16#$size)) v=$((16#$vma)) l=$((16#$lma))
      [ $s -eq 0 ] && continue
      as=$v; case $flags in *LOAD*) as="$v $l" ;; esac
      for a in $as; do
        { [ $((a + s)) -le $((0x10000)) ] || { [ $a -ge $((0x20001000)) ] && [ $((a + s)) -le $((0x2001fc00)) ]; }; } ||
          bad "writer section $name at $(hex $a) (+$s B) outside ITCM and DTCM"
      done
      [ $v -ge $((0x20000000)) ] && dtcm=$((dtcm + s))
    done < <($OBJDUMP -h "$w" | awk '/^ *[0-9]+ \./ { print; getline; print }')
    u=$($NM -u "$w" | awk '{ print $2 }' | tr '\n' ' ')
    [ -z "$u" ] || bad "writer has undefined symbols: $u"
    fr=$($OBJDUMP -d "$w" | awk '/^[0-9a-f]+ <.*>:$/ { f = $2; gsub(/[<>:]/, "", f) }
      (/\.word\t0x52002[0-3]/ || /movt.*0x5200$/) && f !~ /^fw_flash_/ { print f }' | sort -u | tr '\n' ' ')
    [ -z "$fr" ] || bad "flash registers outside fw_flash_* in the writer: $fr"
    arm-none-eabi-objcopy -O binary "$w" "$wbin"
    od -An -tx1 -v "$wbin" | tr -d ' \n' | grep -q '3b2a1908\|7f6e5d4c' && bad "the writer holds an option-byte key (OPTKEYR)"
    b2=$($OBJDUMP -h "$elf" | awk '$2 == ".bank2_ro" { print $4 }')
    # to a file, never /dev/stdout: objcopy opens its output for reading too, and on a pipe it waited
    # forever, holding the build lock (5 Dec 2026, twice)
    arm-none-eabi-objcopy -O binary --only-section=.bank2_ro "$elf" "$wbin.b2"
    if [ "$(stat -c %s "$wbin")" -ne "$wsz" ] ||
       ! cmp -s -n "$wsz" "$wbin" <(tail -c +$((16#$blob - 16#$b2 + 1)) "$wbin.b2"); then
      bad "the blob in sectors 8-9 is not the writer's image ($wsz B, $(stat -c %s "$wbin") B built)"
    fi
    ebss=$($NM "$w" | awk '$3 == "_ebss" { print $1 }')
    echo "writer: ITCM $wsz B of 65536, DTCM $dtcm B of 125952 (stack $((0x2001fc00 - 16#$ebss)) B), blob at $(hex $((16#$blob)))"
    rm -f "$wbin" "$wbin.b2"
  fi
fi

# 8. the constant tables kept in RAM (.romtab): main builds them, after the start is counted, and nothing reads one
# sooner (tools/check-romtab.py says how it looks; silent for an image without them)
while read -r l; do bad "$l"; done < <(python3 -I "$(dirname "${BASH_SOURCE[0]}")/check-romtab.py" "$elf" 2>&1 || [ $? -eq 3 ] || echo "the tables in RAM: tools/check-romtab.py failed")

# 9. PEEK (firmware/devpeek: RAM read over USB) is in a development image, an ELF named *-devpeek.elf, and in no other:
# its functions and the list it refuses by (dpk_*), its glue (Pmr171DevPeek_*) and the mark in the image (pmr171_dpk_mark).
# In a development image the list must hold every key, link buffer, message and calibration static: devpeek-secrets.py.
peek=$($NM "$elf" | awk '$3 ~ /^(dpk_|pmr171_dpk_|Pmr171DevPeek_)/ { print $3 }' | sort -u | tr '\n' ' ')
$OBJDUMP -s -j .text -j .rodata "$elf" 2>/dev/null | awk '/^ [0-9a-f]+ / { for (i = 2; i <= 5 && $i ~ /^[0-9a-f]+$/; i++) printf "%s", $i }' |
  grep -q 504d523137315f4445565f5045454b && peek="${peek}the mark PMR171_DEV_PEEK"
case $elf in
  *-devpeek.elf)
    case $peek in *dpk_answer*pmr171_dpk_mark*"the mark"*) echo "layout: a development image, PEEK in it (never a release)"
        if sec=$(python3 -I "$(dirname "${BASH_SOURCE[0]}")/devpeek-secrets.py" "$elf" 2>&1); then echo "$sec"
        else echo "$sec"; bad "a secret can be read, or the refusal list can't be checked (devpeek-secrets, above)"; fi ;;
      *) bad "a development image without PEEK or its mark (found: ${peek:-nothing})" ;; esac ;;
  *) [ -z "$peek" ] || bad "PEEK in an image that isn't a development build (*-devpeek.elf): $peek" ;;
esac

if [ $fail -eq 0 ]; then
  echo "layout ok: $n sections in $(hex $APP_LO)-$(hex $((APP_HI - 1))), reset $(hex "${vec[1]}"), store $(hex "${L[0]}")-$(hex $((L[1] - 1))), guard $(hex "${L[2]}")-$(hex $((L[3] - 1)))"
fi
exit $fail
