#!/usr/bin/env bash
# Negative tests of check 5 of tools/check-pmr171-layout.sh (and check 1 for sectors 10 and 12): builds
# small ELFs from bank2.c (arm-none-eabi-gcc only, no firmware build) and checks that each case
# gets its FAIL line and the positive case none of them. Usage: tools/layout-negtest/bank2-negtest.sh
set -u
here=$(cd "$(dirname "$0")" && pwd) chk="$here/../check-pmr171-layout.sh"
tmp=$(mktemp -d) || exit 2
trap 'rm -rf "${tmp:?}"' EXIT
CC=arm-none-eabi-gcc
command -v $CC >/dev/null || { echo "bank2 negtest: $CC not found"; exit 2; }
fails=0 total=2   # the two that one() does not run
# CASE@9: a copy of the check with sectors 10-11 closed (PAST_9=0), as up to 1.0-beta1-test.15; every other case the check as it is
mkdir "$tmp/closed" && cp "$here/.."/check-{bank2ptr,bank2plain,romtab}.py "$here/../bank2-plain-tables.txt" "$tmp/closed/" && sed 's/^PAST_9=1$/PAST_9=0/' "$chk" >"$tmp/closed/check.sh" && chmod +x "$tmp/closed/check.sh" || exit 2
[ "$(grep -c '^PAST_9=1$' "$chk") $(grep -c '^PAST_9=0$' "$tmp/closed/check.sh")" = "1 1" ] || { echo "bank2 negtest: PAST_9 is not 1 in the check"; exit 2; }
# case <define or -> <expected FAIL text or -> <texts that must be absent, |-separated> [allowlist] [the ELF's name ending]
printf '# empty\n' >"$tmp/allow-none.txt"; printf 'Cold   # the test\n' >"$tmp/allow-cold.txt"
one() {
  total=$((total + 1)); local d=${1%%@*} use=$chk want=$2 not=$3 allow=${4:-$tmp/allow-none.txt} e="$tmp/${1#-}${5:-}.elf" out
  [ "$d" = "$1" ] || use=$tmp/closed/check.sh
  [ "$d" = - ] && d= e="$tmp/plus.elf"
  $CC -mcpu=cortex-m7 -mthumb -O2 -nostdlib -nostartfiles ${d:+-D$d} "$here/bank2.c" -o "$e" ${EB2:+-Wl,--defsym=_ebank2=$EB2} \
    -Wl,-e,Reset_Handler -Wl,-Ttext=0x08020000 -Wl,-Tbss=0x24000000 -Wl,-Tdata=0x24010000 \
    -Wl,--section-start=.bank2_ro.t=0x08100000 -Wl,--section-start=.bank2_code=0x08110000 -Wl,--section-start=.bank2_text=0x08120000 \
    -Wl,--section-start=.s10=0x08140000 -Wl,--section-start=.s12=0x08180000 2>"$tmp/cc.txt" || { echo "FAIL ${d:-positive}: no ELF: $(head -2 "$tmp/cc.txt")"; fails=$((fails + 1)); return; }
  out=$(BANK2_ALLOW=$allow BANK2_ROOT=${ROOT2:-$here/../..} "$use" "$e" 2>&1)
  if [ -z "${EB2:-}" ] && [ "$want" = - ] && ! grep -q "layout FAIL: no _ebank2" <<<"$out"; then
    echo "FAIL ${d:-positive}: no word on a missing _ebank2"; fails=$((fails + 1)); return
  fi
  if [ "$want" != - ] && ! grep -q -- "layout FAIL: .*$want" <<<"$out"; then
    echo "FAIL ${d:-positive}: no \"$want\""; fails=$((fails + 1)); return
  fi
  if [ -n "$not" ] && grep -Eq -- "layout FAIL: .*($not)" <<<"$out"; then
    echo "FAIL ${d:-positive}: $(grep -E -- "$not" <<<"$out" | head -1)"; fails=$((fails + 1)); return
  fi
  [ "$want" = - ] && want="no check 5 or sector FAIL"; echo "ok ${d:-positive} ($want)"
}
one - - "bank 2|bank-2|interrupt|free in bank 1|free in bank 2|section .* outside"
# _ebank2: the end the firmware takes for its own (EB2) against the real one, that of .bank2_text here, then of .s10
end=$(arm-none-eabi-objdump -h "$tmp/plus.elf" | awk '$2 == ".bank2_text" { print $3 }')
end=$(printf '0x%08x' $((0x08120000 + 0x$end)))
EB2=$end one - - "_ebank2"
EB2=0x08120000 one - "_ebank2 is 0x08120000, but the image ends at $end" "interrupt"
EB2=$end one SECTOR10 "_ebank2 is $end, but the image ends at 0x08140010" "interrupt"
one ISR_READ "a bank-2 read reachable from an interrupt: TIM2_IRQHandler > Reader" "store write"
one ISR_PTR "an interrupt reaches bank 2 through a pointer: PendSV_Handler, by book, which holds the address of tab" "reachable|store|address taken"
one ISR_PTR2 "an interrupt reaches bank 2 through a pointer: PendSV_Handler, by cur2, by set2, which holds the address of tab" "reachable|store|address taken"
one ISR_FPTR "an interrupt reaches bank 2 through a pointer: PendSV_Handler > (step) Reader, which reads tab" "reachable|store|address taken"
one ISR_FWRITE "an interrupt reaches bank 2 through a pointer: PendSV_Handler > (step) Saver > Flash_Erase: a store write" "reachable|address taken"
one MAIN_PTR - "bank 2|bank-2|interrupt"
one ISR_WRITE "a store write reachable from an interrupt: EXTI0_IRQHandler > Saver > Flash_Erase" "bank-2 read"
one CODE_B2 "code in bank 2 (sectors 8-11): .bank2_code In_Bank2" "interrupt"
one SECTOR10 - "section .* outside|interrupt|B free in bank 2"
one SECTOR10@9 "B free in bank 2 up to 0x0813ffff (the image ends at 0x08140010), under 4096" "section .* outside|interrupt"
one SECTOR12 "section .s12 0x08180000-0x0818000f outside" "interrupt"
one BIG@9 "B free in bank 1 (image ends at 0x080f.*, under 24576" "interrupt|bank 2"
one FLOOR@9 - "free in bank 1|interrupt|bank 2"
one FLOOR "B free in bank 1 (image ends at 0x080f.*, under 65536" "interrupt|bank 2"
one B2_BIG "B free in bank 2 up to 0x0817ffff (the image ends at 0x0817f" "interrupt|free in bank 1"
one B2_ROOM - "free in bank 2|interrupt|free in bank 1"
one B2_ROOM@9 "B free in bank 2 up to 0x0813ffff" "interrupt|free in bank 1"
one ISR_CODE "bank-2 code reachable from an interrupt: TIM3_IRQHandler > Helper > Cold" "store|address"
one ISR_DMA "bank-2 code reachable from an interrupt: SAI_DMARxHalfCplt > Helper > Cold" "store|address"
one ADDR_CODE "address taken off allow-none.txt: Cold in Hooker" "interrupt|store"
one ADDR_MOVW "address taken off allow-none.txt: Cold in Builder" "interrupt|store"
one ADDR_DATA "address taken off allow-none.txt: Cold in .rodata" "interrupt|store"
one ADDR_OK - "bank 2|bank-2|interrupt" "$tmp/allow-cold.txt"
one STORE_B2 "bank-2 code on the store's path: ColdSave > Saver > Flash_Erase" "interrupt|address"
one STORE_IN "bank-2 code on the store's path: Flash_Erase > Cold" "interrupt|address"
one STORE_PTR "bank-2 code on the store's path: ColdKey > chan_write_record" "interrupt|address"
one STORE_PTR2 "bank-2 code on the store's path: ColdTurn > Edit > chan_write_record" "interrupt|address"
one TABLE_COLD "address taken off allow-none.txt: Cold in .bank2_ro" "interrupt|store"
one TABLE_STORE "a store writer's address in bank 2: Saver > Flash_Erase in .bank2_ro" "interrupt|function's address"
one TABLE_READ - "bank 2|bank-2|interrupt"
one STORE_LIT "a store writer's address in bank 2: Saver > Flash_Erase in ColdHook" "interrupt|function's address"
one CHAN_READ - "bank 2|bank-2|interrupt"
one TXOFF_CALL "bank-2 code in the TX check's chanui_tx_off: chanui_tx_off > Helper > Cold" "interrupt|address|store"
one TXOFF_B2 "bank-2 code in the TX check's chanui_tx_off: chanui_tx_off" "interrupt|address|store"
# a word in a table of the plain list is no address; the same word in another table, over a listed one's edge, and a pointer are
one PLAIN - "bank 2|bank-2|interrupt|plain list"
printf '# empty\n' >"$tmp/plain-none.txt"
BANK2_PLAIN=$tmp/plain-none.txt one PLAIN "address taken off allow-none.txt: Cold in .bank2_ro" "interrupt|store|plain list"
one PLAIN_STORE - "bank 2|bank-2|interrupt|plain list"
BANK2_PLAIN=$tmp/plain-none.txt one PLAIN_STORE "a store writer's address in bank 2: Saver > Flash_Erase in .bank2_ro" "interrupt|plain list"
one PLAIN_OTHER "address taken off allow-none.txt: Cold in .bank2_ro" "interrupt|store|plain list"
one PLAIN_PTR "address taken off allow-none.txt: Cold in .bank2_ro" "interrupt|store|plain list"
one PLAIN_EDGE "address taken off allow-none.txt: Cold in .bank2_ro" "interrupt|store|plain list"
# a listed table whose header gives it another type, or no longer names it, is looked at again: its entry fails, and so does its word
hdr=firmware/js8/js8_tables.h ROOT2=$tmp/root; mkdir -p "$ROOT2/${hdr%/*}"
typed() {   # typed <what> <sed script for the header> <expected>
  sed -E "$2" "$here/../../$hdr" >"$ROOT2/$hdr"
  cmp -s "$here/../../$hdr" "$ROOT2/$hdr" && { echo "FAIL $1: the header didn't change"; fails=$((fails + 1)); return; }
  one PLAIN "a table that may hold an address in the plain list: js8_jsc_hi: $3" "interrupt|store"
  one PLAIN "address taken off allow-none.txt: Cold in .bank2_ro" "interrupt|store"
}
L='^extern const uint8_t js8_jsc_lo\[\], js8_jsc_hi\[\];'
not="not an extern constant array of 8- or 16-bit integers"
typed pointer "s/$L/extern const uint8_t js8_jsc_lo[], *const js8_jsc_hi[];/" "$not"
typed pointers "s/$L/extern const uint8_t js8_jsc_lo[]; extern void (*const js8_jsc_hi[])(void);/" "$not"
typed 32-bit "s/$L/extern const uint8_t js8_jsc_lo[]; extern const uint32_t js8_jsc_hi[];/" "$not"
typed gone "s/, js8_jsc_hi\[\]//" "named 0 times"
typed twice "s/$L/&\n#define js8_jsc_hi other/" "named 2 times"
unset ROOT2
# two objects of the listed name: neither is passed over
arm-none-eabi-objcopy --redefine-sym other_tab=js8_jsc_hi "$tmp/PLAIN_OTHER.elf" "$tmp/two.elf"
two=$(BANK2_ALLOW=$tmp/allow-none.txt "$chk" "$tmp/two.elf" 2>&1)
if grep -q "plain list: js8_jsc_hi: 2 objects of that name" <<<"$two" && grep -q "address taken off allow-none.txt: Cold in .bank2_ro" <<<"$two"; then echo "ok two objects of a listed name"
else echo "FAIL two objects of a listed name: passed over"; fails=$((fails + 1)); fi
one PEEK_FN "PEEK in an image that isn't a development build.*dpk_answer" "interrupt|bank 2"
one PEEK_MARK "PEEK in an image that isn't a development build.*the mark PMR171_DEV_PEEK" "interrupt|bank 2"
one PEEK_ALL - "PEEK|development" "$tmp/allow-none.txt" -devpeek
one PEEK_ALL "a secret can be read" "interrupt|bank 2" "$tmp/allow-none.txt" -devpeek
one CHAN_READ "a development image without PEEK" "interrupt|bank 2" "$tmp/allow-none.txt" -devpeek
# the check's CHAN_STORE holds every function of the channel manager that calls s_be.store* or write_rec
list=$(sed -n 's/^CHAN_STORE="\(.*\)"$/\1/p' "$chk")
writers=$(awk '/^[a-z].*\(/ && !/;[ \t]*$/ { f = $0; sub(/\(.*/, "", f); sub(/.*[ *]/, "", f); b = $0; sub(/^[^(]*\(/, "", b); if (b ~ /s_be\.store|write_rec\(/) w[f] = 1; next }
  /s_be\.store|[^a-z_]write_rec\(/ { w[f] = 1 } END { for (f in w) print f }' "$here/../../firmware/channel/channel_manager.c" | sort)
missing=$(for w in $writers; do case "|$list|" in *"|$w|"*) ;; *) echo "$w" ;; esac; done | tr '\n' ' ')
if [ "$(wc -w <<<"$writers")" -ge 5 ] && [ -z "$missing" ]; then echo "ok CHAN_STORE (the channel manager's $(wc -w <<<"$writers") writers)"
else echo "FAIL CHAN_STORE: writers found:" $writers "; not in the check: $missing"; fails=$((fails + 1)); fi
[ $fails -eq 0 ] && echo "bank2 negtest: $total of $total ok" || echo "bank2 negtest: $fails of $total FAILED"
exit $((fails > 0))
