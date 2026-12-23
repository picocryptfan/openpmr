#!/usr/bin/env bash
# Negative tests of check 5 of tools/check-pmr171-layout.sh (and check 1 for sector 10): builds
# small ELFs from bank2.c (arm-none-eabi-gcc only, no firmware build) and checks that each case
# gets its FAIL line and the positive case none of them. Usage: tools/layout-negtest/bank2-negtest.sh
set -u
here=$(cd "$(dirname "$0")" && pwd) chk="$here/../check-pmr171-layout.sh"
tmp=$(mktemp -d) || exit 2
trap 'rm -rf "${tmp:?}"' EXIT
CC=arm-none-eabi-gcc
command -v $CC >/dev/null || { echo "bank2 negtest: $CC not found"; exit 2; }
fails=0
# case <define or -> <expected FAIL text or -> <texts that must be absent, |-separated> [allowlist] [the ELF's name ending]
printf '# empty\n' >"$tmp/allow-none.txt"; printf 'Cold   # the test\n' >"$tmp/allow-cold.txt"
one() {
  local d=$1 want=$2 not=$3 allow=${4:-$tmp/allow-none.txt} e="$tmp/${1#-}${5:-}.elf" out
  [ "$d" = - ] && d= e="$tmp/plus.elf"
  $CC -mcpu=cortex-m7 -mthumb -O2 -nostdlib -nostartfiles ${d:+-D$d} "$here/bank2.c" -o "$e" \
    -Wl,-e,Reset_Handler -Wl,-Ttext=0x08020000 -Wl,-Tbss=0x24000000 -Wl,-Tdata=0x24010000 \
    -Wl,--section-start=.bank2_ro.t=0x08100000 -Wl,--section-start=.bank2_code=0x08110000 -Wl,--section-start=.bank2_text=0x08120000 \
    -Wl,--section-start=.s10=0x08140000 2>"$tmp/cc.txt" || { echo "FAIL ${d:-positive}: no ELF: $(head -2 "$tmp/cc.txt")"; fails=$((fails + 1)); return; }
  out=$(BANK2_ALLOW=$allow "$chk" "$e" 2>&1)
  if [ "$want" != - ] && ! grep -q -- "layout FAIL: .*$want" <<<"$out"; then
    echo "FAIL ${d:-positive}: no \"$want\""; fails=$((fails + 1)); return
  fi
  if [ -n "$not" ] && grep -Eq -- "layout FAIL: .*($not)" <<<"$out"; then
    echo "FAIL ${d:-positive}: $(grep -E -- "$not" <<<"$out" | head -1)"; fails=$((fails + 1)); return
  fi
  [ "$want" = - ] && want="no check 5 or sector FAIL"; echo "ok ${d:-positive} ($want)"
}
one - - "bank 2|bank-2|interrupt|free in bank 1|free in sectors|section .* outside"
one ISR_READ "a bank-2 read reachable from an interrupt: TIM2_IRQHandler > Reader" "store write"
one ISR_WRITE "a store write reachable from an interrupt: EXTI0_IRQHandler > Saver > Flash_Erase" "bank-2 read"
one CODE_B2 "code in bank 2 (sectors 8-9): .bank2_code In_Bank2" "interrupt"
one SECTOR10 "section .s10 0x08140000-0x0814000f outside" "interrupt"
one BIG "B free in bank 1 (image ends at 0x080f" "interrupt|bank 2"
one B2_BIG "B free in sectors 8-9 (they end at 0x0813f" "interrupt|free in bank 1"
one B2_ROOM - "free in sectors 8-9|interrupt|free in bank 1"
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
[ $fails -eq 0 ] && echo "bank2 negtest: 31 of 31 ok" || echo "bank2 negtest: $fails of 31 FAILED"
exit $((fails > 0))
