#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-3.0-or-later
# Drive firmware/cat (the catsim harness on a pty) with rigctl, through every
# command Hamlib's GUOHETEC driver marks Y or E, and check each answer.
#   hamlib.sh CATSIM [MODEL]     MODEL 40001 PMR-171 (default), 40002 Q900
# RIGCTL names the rigctl to run (default: rigctl on the PATH); one built with
# tools/hamlib/pmr171-levels.patch also runs the level, tuner and split rows.
# Evidence per row (rigctl -vvvvv, the harness's events) goes in $OUT.
set -u
SIM=${1:?usage: hamlib.sh CATSIM [MODEL]}
MODEL=${2:-40001}
RIGCTL=${RIGCTL:-rigctl}
if ! command -v "$RIGCTL" > /dev/null; then echo "hamlib: skipped, no rigctl"; exit 0; fi
if ! "$RIGCTL" -l < /dev/null 2> /dev/null | awk '{print $1}' | grep -qx "$MODEL"; then
    echo "hamlib: skipped, rigctl has no model $MODEL"; exit 0
fi
OUT=${OUT:-$(mktemp -d "${TMPDIR:-/tmp}/catsim-hamlib-$MODEL.XXXXXX")}
mkdir -p "$OUT"
# start_sim [stock]: the harness as our firmware, or as a stock radio (0xF0
# echoed, 0x0B d21 bit 6 left 0); its events append to sim.log
start_sim() {
    rm -f "$OUT/sim.out"
    "$SIM" 500 "$@" > "$OUT/sim.out" 2>> "$OUT/sim.log" < /dev/null &
    SIMPID=$!
    for _ in $(seq 50); do grep -q '^PTY ' "$OUT/sim.out" 2> /dev/null && break; sleep 0.1; done
    PTY=$(awk '/^PTY /{print $2}' "$OUT/sim.out")
    if [ -z "$PTY" ]; then echo "hamlib: FAIL, the harness printed no pty in 5 s"; exit 1; fi
}
: > "$OUT/sim.log"
trap 'kill "$SIMPID" 2> /dev/null; wait "$SIMPID" 2> /dev/null' EXIT
start_sim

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
    timeout 30 "$RIGCTL" -m "$MODEL" -r "$PTY" -s 115200 -vvvvv "$@" < /dev/null \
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
# modes in Hamlib's table round-trip, CW (0x03) and CWR (0x02) each by the code the radio was told; but WFM, no mode of
# the radio's, keeps the mode before it (AM); the rest are sent as 0xFF (no entry in the driver's table) and keep it too
mode_id() { case $1 in USB) echo 0;; LSB) echo 1;; CWR) echo 2;; CW) echo 3;; AM) echo 4;;
    WFM) echo 5;; FM) echo 6;; PKTUSB) echo 7;; esac; }
for m in USB LSB CWR CW AM WFM FM PKTUSB; do
    case $m in WFM) got=AM ;; *) got=$m ;; esac
    row "mode-$m" "$got|0" "MODE $(mode_id "$m") " M "$m" 0 m
done
for m in RTTY PKTLSB FM-D PSK PSKR; do
    row "mode-$m" "USB|0" "MODE 255 " M USB 0 M "$m" 0 m
done
row ptt-on "1" "PTT 1 keyed 14074000" F 14074000 M USB 0 T 1 t
row ptt-off "0" "PTT 0" T 0 t
row ptt-outside "0" "PTT 1 refused 160000000" F 160000000 T 1 t
# V/UHF: 2 m and 70 cm key in FM, each let go before the next
for f in 145000000 446000000; do
    row "ptt-$f" "1" "PTT 1 keyed $f" F "$f" M FM 0 T 1 t
    row "ptt-$f-off" "0" "PTT 0" T 0 t
done
row ptt-back "0" "PTT 0" F 14074000 M USB 0 T 0 t
# The driver's levels: a rigctl built with tools/hamlib/pmr171-levels.patch
# lists RFPOWER_METER among the levels it gets; 4.7.2's lists none.
levels=0
"$RIGCTL" -m "$MODEL" -u < /dev/null 2> /dev/null | grep -q '^Get level:.*RFPOWER_METER' && levels=1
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
if [ $levels = 1 ]; then
    # RFPOWER: 0x28 carries Hamlib's 0-1 x 100; read back from the driver's own
    # record (the radio has no read for it)
    for pv in 0:0 0.01:1 0.5:50 1:100; do
        p=${pv%:*}
        row "rfpower-$p" "$(printf '%.6f' "$p")" "LEVEL 28 ${pv#*:} " L RFPOWER "$p" l RFPOWER
    done
    # the meters from 0x2D (0x0B's d22, d23): the stub's S-meter count 5 (S2.5 on
    # UHSDR's table, -39 dB), SWR 1.5 (d23 6), and
    # in TX a power bar of 32 of 127
    row rawstr "5" "TX cmd 2D" l RAWSTR
    row strength "-39" "TX cmd 2D" l STRENGTH
    # a count above 15: the radio sent 18 (S9) on 21 Dec; the scale runs to 33
    kill -USR1 "$SIMPID"
    row rawstr-18 "18" "TX cmd 2D" l RAWSTR
    row strength-18 "0" "TX cmd 2D" l STRENGTH
    kill -USR2 "$SIMPID"
    row rfpower-meter-rx "0.000000" "TX cmd 2D" l RFPOWER_METER
    row swr "1.500000" "TX cmd 2D" l SWR
    # split off first: split-freq and split-mode leave it on, and with split on
    # the radio keys on VFO B (14080000)
    row meters-tx "0.251969|-54|1.500000" "PTT 1 keyed 14074000" S 0 VFOA F 14074000 M USB 0 T 1 l RFPOWER_METER l STRENGTH l SWR T 0
    # a refused key-up: the radio echoes 0x07 as if it keyed, so the driver
    # (patches 7 and 8, driver 20261228.0) reads 0x0B, finds no TX in 1 s, sends
    # PTT off (these rows send none of their own) and returns "rejected". An
    # older build fails ptt-refused, ptt-refused-vu and ptt-late: build the patch again.
    row ptt-refused "" '^PTT 0' F 160000000 T 1
    row ptt-refused-vu "" '^PTT 0' F 162550000 M FM 0 T 1
    # one the radio takes gets no such off
    row ptt-kept "1" '!^PTT 0' F 14074000 M USB 0 T 1 t
    row ptt-kept-off "0" "PTT 0" T 0 t
    # nor one the tuner's relays hold for 630 ms, the longest they can: with a
    # shorter wait the driver's off would end it before TX
    kill -HUP "$SIMPID"
    row ptt-late "1" 'PTT late: in TX' T 1 t
    kill -HUP "$SIMPID"
    row ptt-late-off "0" "PTT 0" T 0 t
    # TUNER on our firmware: the driver sends 0xF0 at open and reads the tuner
    # from 0x0B d21 bit 6 (off at the harness's start), so no config is needed,
    # a set presses only when the state differs, and a stale config gives way
    # to what the radio reports
    row tuner-ours-get "0" "!LEVEL 21" u TUNER
    row tuner-ours-on "1" "LEVEL 21 1" U TUNER 1 u TUNER
    row tuner-ours-same "1" "!LEVEL 21" U TUNER 1 u TUNER
    row tuner-ours-conf "1" "!LEVEL 21" -C tuner=off U TUNER 1 u TUNER
    row tuner-ours-off "0" "LEVEL 21 0" U TUNER 0 u TUNER
    # TUNER on a stock radio (the harness restarted as one): 0x21 data 1 or 0,
    # a short TUNE press on the radio that toggles the
    # tuner; the radio reports no state, so a set is refused until the config
    # "tuner" gives it, and a set to the state the radio has sends nothing
    kill "$SIMPID" 2> /dev/null; wait "$SIMPID" 2> /dev/null
    start_sim stock
    row tuner-unknown "" "!LEVEL 21" U TUNER 1
    row tuner-on "1" "LEVEL 21 1" -C tuner=off U TUNER 1 u TUNER
    row tuner-off "0" "LEVEL 21 0" -C tuner=on U TUNER 0 u TUNER
    row tuner-same "1" "!LEVEL 21" -C tuner=on U TUNER 1 u TUNER
    row tuner-once "1" "LEVEL 21 1" -C tuner=off U TUNER 1 U TUNER 1 u TUNER
    row tuner-conf "on" "!LEVEL 21" -C tuner=on "\\get_conf" tuner
fi
# set_powerstat has no letter; rigctl takes its command byte 0x87
# 0x0C is the stock's sleep, never a power-off: 0 sleeps, 1 wakes, and the radio answers all through
row power-off "" "SLEEP 1" $'\x87' 0
row power-asleep "14074000" "TX cmd" F 14074000 f
row power-on "" "SLEEP 0" $'\x87' 1

kill "$SIMPID" 2> /dev/null; wait "$SIMPID" 2> /dev/null; trap - EXIT
echo "hamlib $MODEL: $pass passed, $fail failed, of $n; $(grep -c 'answer differs' "$OUT/table.tsv") answers differ from the radio (evidence: $OUT)"
[ $fail = 0 ]
