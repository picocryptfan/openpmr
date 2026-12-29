#!/bin/sh
# vu-open: what stops the build with a step of PMR171_VU_OPEN open. $1: the compiler and its flags; $2: test_vu_open's sources.
# Each number below is set back to what it holds unread, the rest made up (vu_made.inc): that step must stop and name it, the others build. So must a
# number out of reason, and a stray signal unread or over the stock's. The names and steps are here a second time, so that one dropped from vu_open.h's
# lists, or put at another step, fails. Then each step on the file's own numbers: what it still waits on, or its key-ups once it builds.
set -eu
cc=$1 src=$2
dir=$(mktemp -d) && trap 'rm -rf "${dir:?}"' EXIT
no() { echo "vu waits: $*"; exit 1; }
build() { o=$1; shift; $cc -include test/vu_made.inc -DPMR171_VU_OPEN="$o" "$@" -c txcarrier/txcarrier.c -o "$dir/o" 2>"$dir/err"; }
# stops OPEN WORDS -D...: that build must fail, and say the words
stops() { o=$1 w=$2; shift 2; if build "$o" "$@"; then no "step $o with $*: builds"; fi; grep -qF -- "$w" "$dir/err" || { head -5 "$dir/err"; no "step $o with $*: stopped by something else than \"$w\""; }; }
builds() { build "$@" || { head -5 "$dir/err"; no "step $*: doesn't build"; }; }

numbers='1:VU70_CHIP_REV_LINE:0.0f 1:VU70_CHIP_LEAST_W:3.0f 1:VU70_HZ_CHIP:432000000u 1:VU70_HOLD:0u 1:VU70_EDGE_W:0.0f 1:VU70_EDGE_HZ:0u 2:VU2M_REV_LINE:0.0f 2:VU2M_LEAST_W:2.0f 2:VU2M_TONES_READ:0u
4:VU70_REV_LINE:0.0f 4:VU70_LEAST_W:3.0f 4:VU70_LOW_READ:0u 4:VU70_MID_READ:0u 4:VU70_SUPPLY_READ:0u 4:VU70_SETTLE:250u 4:VU70_TONES_READ:0u'
strays='1:VU70_FM_EDGE_DBM:VU70_FM_STOCK_DBM 1:VU70_FM_LOW_DBM:VU70_FM_STOCK_DBM 1:VU70_FM_446_DBM:VU70_FM_STOCK_DBM 1:VU70_FM_449_DBM:VU70_FM_STOCK_DBM 2:VU2M_SB_WEAK_DBM:VU2M_SB_STOCK_DBM 2:VU2M_SB_1W_DBM:VU2M_SB_STOCK_DBM
2:VU2M_SB_3W_DBM:VU2M_SB_STOCK_DBM 2:VU2M_SB_5W_DBM:VU2M_SB_STOCK_DBM 2:VU2M_SB_LO_1W_DBM:VU2M_SB_STOCK_DBM 2:VU2M_SB_LO_3W_DBM:VU2M_SB_STOCK_DBM
2:VU2M_SB_HI_1W_DBM:VU2M_SB_STOCK_DBM 2:VU2M_SB_HI_3W_DBM:VU2M_SB_STOCK_DBM 4:VU70_SB_430_DBM:VU70_SB_STOCK_DBM 4:VU70_SB_446_DBM:VU70_SB_STOCK_DBM
4:VU70_SB_449_DBM:VU70_SB_STOCK_DBM 4:VU70_SB_430_4W_DBM:VU70_SB_STOCK_DBM 4:VU70_SB_446_4W_DBM:VU70_SB_STOCK_DBM'

for o in 0 1 2 3 4 5 6 7; do builds $o; done
n=0
for e in $numbers; do
    bit=${e%%:*} was=${e##*:} name=${e#*:} name=${name%:*} n=$((n + 1))
    # as the step's row has it: X(bit, name, was, "row", 1 once confirmed as it stands)
    row=$(sed -n "s/^ *X(\(VU_[A-Z0-9_]*\), $name, \([^,]*\), \".*\", \([01]\)).*/\1 \2 \3/p" meters/vu_open.h)
    case "$bit $row" in "1 VU_70_FM $was "[01] | "2 VU_2M_SB $was "[01] | "4 VU_70_SB $was "[01]) ;; *) no "$name isn't in vu_open.h's list at step $bit with $was: \"$row\"";; esac
    grep -q "\`$name\`" ../docs/reports/vu-open.md || no "$name isn't in docs/reports/vu-open.md"
    # the edge confirmed as it stands: with its watts read there
    if [ "$name ${row##* }" = "VU70_HZ_CHIP 1" ]; then builds "$bit" "-D$name=$was" "-DVU70_EDGE_HZ=$was"; continue; fi
    if [ "${row##* }" = 1 ]; then builds "$bit" "-D$name=$was"; continue; fi
    stops "$bit" "$name still waits on the bench" "-D$name=$was"
    stops 7 "$name still waits on the bench" "-D$name=$was"
    builds $((7 - bit)) "-D$name=$was"
done
[ "$(grep -c '^ *X(VU_[A-Z0-9_]*, [A-Z0-9_]*, [^,]*, ".*", [01])' meters/vu_open.h)" = "$n" ] || no "vu_open.h lists another number: put it here too"
# every number of vu_bench.h that a build can set is on one of the two lists
for name in $(sed -n 's/^#ifndef \(VU[A-Z0-9_]*\)$/\1/p' meters/vu_bench.h); do
    case "$name" in VU_BENCH_H | VU2M_GAIN | *_DBM) continue;; esac
    case "$numbers" in *":$name:"*) ;; *) no "$name of vu_bench.h is on no list";; esac
done

wrong=0
out() { wrong=$((wrong + 1)); stops "$@"; }
out 2 "VU2M_REV_LINE is out of reason" -DVU2M_REV_LINE=4700.0f
out 2 "VU2M_REV_LINE is out of reason" -DVU2M_REV_LINE=35.0f
out 2 "VU2M_REV_LINE is out of reason" -DVU2M_REV_LINE=72.0f
out 1 "VU70_CHIP_REV_LINE is out of reason" -DVU70_CHIP_REV_LINE=47.0f     # 2 m's in 70 cm's place
out 1 "VU70_CHIP_REV_LINE is out of reason" -DVU70_CHIP_REV_LINE=20.0f
out 4 "VU70_REV_LINE is out of reason" -DVU70_REV_LINE=47.0f
out 4 "VU70_REV_LINE is out of reason" -DVU70_REV_LINE=20.0f
out 2 "VU2M_REV_LINE is out of reason" -DVU2M_REV_LINE=71.0f     # an SWR of 2.3 would read 2
out 2 "VU2M_LEAST_W is too low to show SWR 2" -DVU2M_LEAST_W=1.1f
out 2 "VU2M_LEAST_W is too low to show SWR 2" -DVU2M_LEAST_W=1.2f     # 6.3 counts, and the meter reads 6 as none
out 1 "VU70_CHIP_LEAST_W is too low to show SWR 2" -DVU70_CHIP_LEAST_W=1.9f
out 4 "VU70_LEAST_W is too low to show SWR 2" -DVU70_LEAST_W=1.6f
out 2 "VU2M_LEAST_W: no room" -DVU2M_LEAST_W=21.0f
out 1 "VU70_CHIP_LEAST_W: no room" -DVU70_CHIP_LEAST_W=4.0f
out 4 "VU70_LEAST_W: no room" -DVU70_LEAST_W=26.0f
for hz in 430000000u 446000000u 43300000u 4330000000u; do out 1 "VU70_HZ_CHIP is out of reason" -DVU70_HZ_CHIP=$hz; done
out 1 "VU70_EDGE_W is too high" -DVU70_HZ_CHIP=430100000u -DVU70_EDGE_W=5.42f
out 1 "VU70_EDGE_W was read at another frequency" -DVU70_HZ_CHIP=430100000u     # the edge moved alone
out 1 "VU70_EDGE_W was read at another frequency" -DVU70_EDGE_HZ=433010000u
builds 1 -DVU70_HZ_CHIP=435000000u -DVU70_EDGE_HZ=435000000u
out 1 "VU70_EDGE_W is too high" -DVU70_EDGE_W=4.88f
builds 1 -DVU70_EDGE_W=4.87f
out 1 "VU70_FM_EDGE_DBM was read under the least watts of narrow FM" -DVU70_EDGE_W=2.8f
for ms in 0u 25u 25000u; do out 4 "VU70_SETTLE is out of reason" -DVU70_SETTLE=$ms; done
# the stock's two figures already read, held here a second time: with one typed wrong, ours beside it would pass
for e in 'VU70_FM_STOCK_DBM (-11.0f)' 'VU2M_SB_STOCK_DBM 4.8f'; do grep -qF "#define $e " meters/vu_bench.h || no "vu_bench.h doesn't have $e"; done
# the review's wrong ones: the 40 dB left out, dBc, and the stock's point lost
out 2 "VU2M_SB_LO_1W_DBM is over 20 dB under" -DVU2M_SB_LO_1W_DBM='(-34.0f)'
out 2 "VU2M_SB_LO_1W_DBM is over 20 dB under" -DVU2M_SB_LO_1W_DBM='(-36.0f)'
out 2 "VU2M_SB_1W_DBM is over 20 dB under" -DVU2M_SB_STOCK_DBM=48.0f
# the watts of the list: each set to 0.01, and the one row at the most a key-up aims at left out
for e in 's/^\( *X(VU_[A-Z0-9_]*, [A-Z0-9_]*_DBM, \)[0-9.]*f/\10.01f/' 's/5\.03f/3.4f/' 's/4\.1[16]f/3.4f/'; do
    mkdir -p "$dir/w" && cp meters/*.h "$dir/w/" && sed "$e" meters/vu_open.h > "$dir/w/vu_open.h"
    if cmp -s meters/vu_open.h "$dir/w/vu_open.h"; then no "the list's watts: $e changes nothing"; fi
    if ${cc%% *} -I"$dir/w" ${cc#* } -DPMR171_VU_OPEN=0 -c txcarrier/txcarrier.c -o "$dir/o" 2>"$dir/err"; then no "the list's watts: $e builds"; fi
    grep -q 'in sideband has no stray signal at the watts it aims at' "$dir/err" || { head -5 "$dir/err"; no "the list's watts: stopped by something else"; }
    wrong=$((wrong + 1))
done
builds 7 -DVU2M_REV_LINE=36.0f -DVU70_REV_LINE=40.4f -DVU70_CHIP_REV_LINE=21.8f

s=0
for e in $strays; do
    bit=${e%%:*} stock=${e##*:} name=${e#*:} name=${name%:*} s=$((s + 1))
    row=$(sed -n "s/^ *X(\(VU_[A-Z0-9_]*\), $name, [A-Z0-9_.]*f*, \([A-Z0-9_]*\), \".*/\1 \2/p" meters/vu_open.h)
    case "$bit $row" in "1 VU_70_FM $stock" | "2 VU_2M_SB $stock" | "4 VU_70_SB $stock") ;; *) no "$name isn't in vu_open.h's list at step $bit beside $stock: \"$row\"";; esac
    grep -q "\`$name\`" ../docs/reports/vu-open.md || no "$name isn't in docs/reports/vu-open.md"
    stops "$bit" "$name beside $stock is not read" "-D$name=VU_NOT_READ"
    stops "$bit" "$name is over $stock" "-D$name=($stock+0.1f)"
    stops "$bit" "$name is over 20 dB under $stock" "-D$name=($stock-20.1f)"
    builds "$bit" "-D$name=($stock-19.9f)"
    stops "$bit" "$name beside $stock is not read" "-D$stock=VU_NOT_READ"
    builds $((7 - bit)) "-D$name=VU_NOT_READ"
done
[ "$(grep -c '^ *X(VU_[A-Z0-9_]*, [A-Z0-9_]*_DBM, ' meters/vu_open.h)" = "$s" ] || no "vu_open.h lists another stray signal: put it here too"
echo "vu waits: $n numbers and $s stray signals each stop their step alone, and so do $wrong wrong numbers"

# bit 1 as the file stands: refused, for row 13's two alone (and the stray signal at 449.990, read at 2.92 W, as long as the least stands at 3).  With them
# made up, and nothing else, it builds, and keys on what the bench has read; a least over 2.92 W stops at that stray signal again
own1() { $cc -DPMR171_VU_OPEN=1 "$@" -c txcarrier/txcarrier.c -o "$dir/o" 2>"$dir/err"; }
waits1() { sed -n 's/.*static assertion failed: "\([A-Z0-9_]*\).*/\1/p' "$dir/err" | sort -u | tr '\n' ' '; }
if grep -q '^#define VU70_CHIP_REV_LINE 0\.0f$' meters/vu_bench.h; then
    if own1; then no "bit 1 builds without row 13"; fi
    [ "$(waits1)" = "VU70_CHIP_LEAST_W VU70_CHIP_REV_LINE VU70_FM_449_DBM " ] || no "bit 1 on the file's own numbers waits for $(waits1)"
    if own1 -DVU70_CHIP_REV_LINE=30.0f; then no "bit 1 builds without the least watts"; fi
    [ "$(waits1)" = "VU70_CHIP_LEAST_W VU70_FM_449_DBM " ] || no "bit 1 with row 13's counts alone waits for $(waits1)"
fi
for e in 40.4f:2.1f 30.0f:2.31f 23.8f:2.92f; do
    # shellcheck disable=SC2046,SC2086
    $cc -DPMR171_VU_OPEN=1 -DVU70_CHIP_REV_LINE=${e%:*} -DVU70_CHIP_LEAST_W=${e#*:} $(printf '%s\n' $src | sort -u) -o "$dir/own" -lm || no "bit 1 with a made-up row 13, $e: doesn't build"
    timeout 300 "$dir/own" || no "bit 1 with a made-up row 13, $e"
done
if own1 -DVU70_CHIP_REV_LINE=23.0f -DVU70_CHIP_LEAST_W=3.01f; then no "bit 1 with a least over 449.990's watts builds"; fi
[ "$(waits1)" = "VU70_FM_449_DBM " ] || no "bit 1 with a least over 449.990's watts: stopped by $(waits1)"

for o in 1 2 4; do
    if $cc -DPMR171_VU_OPEN=$o -c txcarrier/txcarrier.c -o "$dir/o" 2>"$dir/err"; then
        # shellcheck disable=SC2046,SC2086
        $cc -DPMR171_VU_OPEN=$o $(printf '%s\n' $src | sort -u) -o "$dir/own" -lm
        timeout 300 "$dir/own" || no "step $o on the file's own numbers"
    else
        grep -q 'static assertion failed' "$dir/err" || { head -5 "$dir/err"; no "step $o on the file's own numbers: stopped by something else"; }
        echo "vu waits: step $o on the file's own numbers waits for$(sed -n 's/.*static assertion failed: "\([A-Z0-9_]*\).*/ \1/p' "$dir/err" | sort -u | tr -d '\n')"
    fi
done
