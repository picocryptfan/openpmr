#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-3.0-or-later
# Drive firmware/cat (the catsim harness on a pty) with rigctl, through every
# command Hamlib's GUOHETEC driver marks Y or E, and check each answer.
#   hamlib.sh CATSIM [MODEL]     MODEL 40001 PMR-171 (default), 40002 Q900
# Evidence per row (rigctl -vvvvv, the harness's events) goes in $OUT.
set -u
SIM=${1:?usage: hamlib.sh CATSIM [MODEL]}
MODEL=${2:-40001}
if ! command -v rigctl > /dev/null; then echo "hamlib: skipped, no rigctl"; exit 0; fi
if ! rigctl -l < /dev/null 2> /dev/null | awk '{print $1}' | grep -qx "$MODEL"; then
    echo "hamlib: skipped, rigctl has no model $MODEL"; exit 0
fi
OUT=${OUT:-$(mktemp -d "${TMPDIR:-/tmp}/catsim-hamlib-$MODEL.XXXXXX")}
mkdir -p "$OUT"
"$SIM" 500 > "$OUT/sim.out" 2> "$OUT/sim.log" < /dev/null &
SIMPID=$!
trap 'kill "$SIMPID" 2> /dev/null; wait "$SIMPID" 2> /dev/null' EXIT
for _ in $(seq 50); do grep -q '^PTY ' "$OUT/sim.out" 2> /dev/null && break; sleep 0.1; done
PTY=$(awk '/^PTY /{print $2}' "$OUT/sim.out")
if [ -z "$PTY" ]; then echo "hamlib: FAIL, the harness printed no pty in 5 s"; exit 1; fi

pass=0; fail=0; n=0
printf 'row\tcommand\tframes sent (cmd data)\tresult\n' > "$OUT/table.tsv"
# frames: the non-status frames rigctl wrote, as "cmd data" (A5s, LEN, CRC dropped)
frames() {
    awk '/write_block\(\): TX [0-9]+ bytes/ { want = $3; b = ""; got = 0; next }
         want && /^[0-9a-f][0-9a-f][0-9a-f][0-9a-f]    / {
             for (i = 2; i <= 17 && got < want && $i ~ /^[0-9a-f][0-9a-f]$/; i++) { b = b " " $i; got++ }
             if (got >= want) { print b; want = 0 } }' "$1" |
    awk '$1 == "a5" && $2 == "a5" && $3 == "a5" && $4 == "a5" && $6 != "0b" {
             s = $6; for (i = 7; i <= NF - 2; i++) s = s ($i == "" ? "" : (i == 7 ? " " : "") $i); print s }' |
    sort -u | paste -sd ';' -
}
# row NAME EXPECT SIMGREP ARGS...: SIMGREP is an extended regex the harness's
# new events must match, or !REGEX they must not match: what reached the radio
# and what it did, the row's pass or fail.  EXPECT is rigctl's answer (lines
# joined by |), recorded; Hamlib 4.7.2 answers some gets from its own cache, so
# a different answer is listed as "answer differs", not failed.
row() {
    local name=$1 want=$2 simre=$3; shift 3
    n=$((n + 1))
    local before; before=$(wc -l < "$OUT/sim.log")
    local got
    # rigctl's exit read straight from it: PIPESTATUS after got=$(a | b) is the
    # substitution's last command, so a failed open passed as exit 0
    timeout 30 rigctl -m "$MODEL" -r "$PTY" -s 115200 -vvvvv "$@" < /dev/null \
        > "$OUT/$n-$name.out" 2> "$OUT/$n-$name.trace"
    local rc=$?
    got=$(grep -v '^Opened rig model' "$OUT/$n-$name.out" | paste -sd '|' -)
    tail -n +"$((before + 1))" "$OUT/sim.log" > "$OUT/$n-$name.sim"
    local ok=1
    [ "$rc" = 0 ] || ok=0
    case $simre in
        "") ;;
        !*) grep -Eq "${simre#!}" "$OUT/$n-$name.sim" && ok=0 ;;
        *)  grep -Eq "$simre" "$OUT/$n-$name.sim" || ok=0 ;;
    esac
    local res
    if [ $ok = 1 ]; then pass=$((pass + 1)); res=pass; else fail=$((fail + 1)); res="FAIL (rigctl $rc)"; fi
    [ "$got" = "$want" ] || res="$res, answer differs: '$got', radio: $(grep -v '^RX\|^TX' "$OUT/$n-$name.sim" | tail -1 | sed 's/.*\[//; s/\]//')"
    printf '%s\t%s\t%s\t%s\n' "$name" "$*" "$(frames "$OUT/$n-$name.trace")" "$res" >> "$OUT/table.tsv"
    [ $ok = 1 ] || echo "FAIL $name: $* -> rigctl $rc, events: $(paste -sd ';' "$OUT/$n-$name.sim" | cut -c1-200)"
}

for f in 100000 1840000 14074000 56000000 98000000 145000000 433000000 470000000; do
    row "freq-$f" "$f" "FREQ $f " F "$f" f
done
# modes in Hamlib's table round-trip, but CW (0x03, CW-L) reads back as CW-R, the radio's one CW, and WFM, no mode of
# the radio's, keeps the mode before it (AM); the rest are sent as 0xFF (no entry in the driver's table) and keep it too
mode_id() { case $1 in USB) echo 0;; LSB) echo 1;; CWR) echo 2;; CW) echo 3;; AM) echo 4;;
    WFM) echo 5;; FM) echo 6;; PKTUSB) echo 7;; esac; }
for m in USB LSB CWR CW AM WFM FM PKTUSB; do
    case $m in CW) got=CWR ;; WFM) got=AM ;; *) got=$m ;; esac
    row "mode-$m" "$got|0" "MODE $(mode_id "$m") " M "$m" 0 m
done
for m in RTTY PKTLSB FM-D PSK PSKR; do
    row "mode-$m" "USB|0" "MODE 255 " M USB 0 M "$m" 0 m
done
row ptt-on "1" "PTT 1 keyed 14074000" F 14074000 M USB 0 T 1 t
row ptt-off "0" "PTT 0" T 0 t
row ptt-outside "0" "PTT 1 refused 160000000" F 160000000 T 1 t
row ptt-back "0" "PTT 0" F 14074000 T 0 t
# The driver's levels: a rigctl built with tools/hamlib/pmr171-levels.patch
# lists RFPOWER_METER among the levels it gets; 4.7.2's lists none.
levels=0
rigctl -m "$MODEL" -u < /dev/null 2> /dev/null | grep -q '^Get level:.*RFPOWER_METER' && levels=1
if [ $levels = 1 ]; then
    # set_split_vfo sends 0x1C, data 1 on, 0 off, and the radio echoes it
    row split-on "1|VFOB" 'SPLIT 1' S 1 VFOB s
    row split-off "0|VFOA" 'SPLIT 0' S 0 VFOA s
else
    # 4.7.2's set_split_vfo sends 0x07 with data 0x1C: no handler on the stock, so
    # no reply, no key and no split change; Hamlib keeps split in its own cache only
    row split-on "1|VFOB" '!PTT|SPLIT' S 1 VFOB s
    row split-off "0|VFOA" '!PTT|SPLIT' S 0 VFOA s
fi
row split-freq "14080000" "FREQ 14074000 14080000" S 1 VFOB I 14080000 i
row split-mode "LSB|0" "MODE " S 1 VFOB X LSB 0 x
# 0x0B d11 is the VFO, 0 A and 1 B, as the stock (docs/reports/settings-trace-3.md
# § 5) and as Hamlib reads it.
row vfo-B "VFOB" "VFO 1" V VFOB v
row vfo-A "VFOA" "VFO 0" V VFOA v
# G TOGGLE (remote-ctl-plan gap 6): the caps list RIG_OP_TOGGLE but the driver
# has no vfo_op, so Hamlib answers "Feature not available" and sends no frame
# but status polls and the identify: any other command reaching the radio fails.
row vfo-toggle "|Feature not available||VFOA" '!RX cmd (0[^B]|[1-9A-E].|F[^0])' G TOGGLE v
# set_powerstat has no letter; rigctl takes its command byte 0x87
row power-on "" "TX cmd 0C" $'\x87' 1
row power-off "" "POWER_OFF" $'\x87' 0

kill "$SIMPID" 2> /dev/null; wait "$SIMPID" 2> /dev/null; trap - EXIT
echo "hamlib $MODEL: $pass passed, $fail failed, of $n; $(grep -c 'answer differs' "$OUT/table.tsv") answers differ from the radio (evidence: $OUT)"
[ $fail = 0 ]
