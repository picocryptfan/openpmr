#!/bin/bash
# The direct line's two ends (the crate's own test program, src/far/lab.rs) in a sealed network: a home and a device, a
# router each, and a lookup network (the lookup library's Testnet) between them, in namespaces with no way out. After
# tools/road-try/lab2.sh. A packet to any other address is dropped and counted: one stray fails the row.
#   far-lab.sh PROGRAM OUTDIR ROW...     PROGRAM: the crate's test binary (cargo test --no-run names it); JOBS=n rows at a time
# Rows, a number behind a dot for the same row again (steady-open.7):
#   steady            two routers that keep a port and drop strangers
#   steady-open       the home's router lets strangers' packets into its own system; whichever end speaks first
#   steady-open-late  the same, the device silent for 9 s, so that the home speaks first
#   away-open         the device's router does so; both-open: both; both-open-late: both, and the home speaks first
#   again             three calls, one after the other     again-open: the same behind the open router
# The device behind a hotspot (tools/road-try/lab2.sh: two routers in a row, another port for every address, 60 to 100 ms and
# 1 % lost each way), the many ports on:
#   hotspot           a first call                 hotspot-half     the network uses half of the port numbers
#   hotspot-again     three calls, one after the other
#   hotspot-off       the many ports switched off: no line, and no port is tried
#   hotspot-open      the home's router lets strangers' packets into its own system
#   hotspot-moves     a line in use, the device's address changes 3 times
#   hotspot-gap       the same after 20 s without any network     hotspot-tunnel   20 s without, the address stays
#   hotspot-home      the home's address changes twice
#   hotspot-reopen    the app is killed in a line and opened again, 3 times
#   hotspot-idle      an hour on which nobody says anything
# The device goes to another network, as a truck does: 20 s with none, then another router and another address, and back again:
#   other             a line in use                other-app        the program ended on the one and started on the other
#   other-hotspot     the other network changes the port
# The home behind a VPN that changes its port, and the tick "round the VPN" on:
#   vpn, vpn-hotspot  a call                       vpn-moves        as hotspot-moves
#   vpn-off, vpn-blocks   without the tick, and with a VPN that blocks everything else: no line
# The ends' clocks (the day's places, src/far/record.rs):
#   midnight, hotspot-midnight    a line in use over midnight; 20 s into the new day the app is killed and opened again
#   clock-slow, clock-fast        the device's clock 5 h wrong, so that it is another day there
# With CONNECTOR=, the finished connector as the device and the app without its window at home (../../connector/tests/away.py). It is a
# copy built with FAR and MANY true, which only this lab may run:
#   con-steady, con-hotspot, con-hotspot-moves   as above
#   con-steady-stop, con-hotspot-stop       ended 0.7, 4 and 9 s into the search: not one packet may follow
#   con-steady-closed, con-hotspot-closed   the app at home closed for 60 s in the middle of a line
# With AWAY_HOME= and CONNECTOR=, openpmr-away-home and the connector, both debug builds with the feature away-test, as in the
# first real run (../../connector/tests/away_once.py). Both begin with the lookup network's names, and the device with a text:
#   once-steady, once-hotspot, once-vpn-hotspot   paired from away, then a line: tuned, the radio's sound arrives
#   once-steady-twice    the text once more, on another device     once-steady-late   the text after its time (20 s there)
#   once-hotspot-gap     twice 20 s without any network in the line, and another address after it
#   once-hotspot-moves   the device's address changes twice in the line     once-hotspot-again   both programs ended and started again
#                        with THEN_HOME= and THEN_CONNECTOR= the second start is of those, as after a new build with the old folders
#   once-steady-real     paired, then home again with --real, on a radio that is played as well: what it refuses, and what ends it
#   once-steady-midnight a text made before midnight (UTC) and used after it, when the two meet at another place
# With WALKS=1 each row's `walks` says what the device's lookup cost, walk by walk (walks.py).
#   off               the program as everybody gets it, with a device ticked: not one packet may go out
#   stray             shows that the recorder works
set -euo pipefail
me=$(readlink -f "$0")
if [ "$1" != row ]; then
  prog=$(readlink -f "$1"); out=$2; shift 2
  mkdir -p "$out"; out=$(readlink -f "$out")
  printf '%s\n' "$@" | xargs -P"${JOBS:-1}" -I{} sh -c 'timeout -k 5 "${ROWTIME:-300}" unshare -rnmpf --mount-proc --kill-child bash "$0" row "$1" "$2" "$3" < /dev/null || echo "FAIL $3: the lab itself stopped"' "$me" "$prog" "$out" {}
  exit
fi
prog=$2; row=$4; log=$3/$row; kind=${row%.*}
mkdir -p "$log"
con=; case $kind in con-*) con=1 kind=${kind#con-};; once-*) con=2 kind=${kind#once-};; esac
has() { case $kind in $1) return 0;; esac; return 1; }
mobile=; if has 'hotspot*' || has 'vpn-hotspot' || has 'vpn-moves' || has 'vpn-off'; then mobile=1; fi
hold=0 still=0 none=
case $kind in *-moves|*-gap|*-tunnel) hold=160;; *midnight) hold=130;; *-home|*-reopen) hold=120;; other*) hold=130;; *-idle) hold=${IDLE:-3600} still=1;; esac
case $kind in hotspot-off|vpn-off|vpn-blocks) none=1;; esac
mount -t tmpfs none /run; mkdir -p /run/netns /run/far
export XTABLES_LOCKFILE=/run/xtables.lock FAR_DIR=/run/far
printf '127.0.0.1 localhost\n20.0.1.1 dht.transmissionbt.com\n' > /run/hosts; echo 'hosts: files' > /run/nss
mount --bind /run/hosts /etc/hosts; mount --bind /run/nss /etc/nsswitch.conf
n() { local ns=$1; shift; ip netns exec "$ns" "$@"; }
be() { local ns=$1 who=$2; shift 2; n "$ns" env FAR_LAB="$who" "$@" "$prog" --exact far::lab::run --ignored --nocapture; }
second=; if has 'other*'; then second=mr2; fi
for x in board prov hr mr pc tab $second; do
  ip netns add $x; ip -n $x link set lo up
  n $x sh -c 'echo 1 > /proc/sys/net/ipv4/ip_forward; for f in /proc/sys/net/ipv4/conf/*/rp_filter; do echo 0 > $f; done; for f in /proc/sys/net/ipv4/conf/*/send_redirects; do echo 0 > $f; done'
done
for b in mid prv hlan alan; do ip link add $b type bridge; ip link set $b up; done
wire() {
  ip link add "$1-$2" type veth peer name "$2" netns "$1"; ip link set "$1-$2" master "$3" up
  ip -n "$1" addr add "$4" dev "$2"; ip -n "$1" link set "$2" up
}
wire board eth0 mid 36.51.100.53/24; wire hr wan0 mid 36.51.100.1/24; wire mr wan0 prv 36.51.100.2/24
wire prov eth0 mid 36.51.100.54/24; wire prov eth1 prv 36.51.100.54/32
wire hr lan0 hlan 192.168.1.1/24; wire pc eth0 hlan 192.168.1.20/24
wire mr lan0 alan 10.7.0.1/24; awaygw=10.7.0.1
if [ -n "$mobile" ]; then # the phone, which changes the port before the mobile network does the same
  ip netns add phone; ip link add plan type bridge; ip link set plan up
  n phone sh -c 'echo 1 > /proc/sys/net/ipv4/ip_forward; for f in /proc/sys/net/ipv4/conf/*/rp_filter; do echo 0 > $f; done'
  wire phone wan0 alan 10.7.0.9/24; ip -n phone route add default via 10.7.0.1
  wire phone lan0 plan 10.43.0.1/24; wire tab eth0 plan 10.43.0.9/24; awaygw=10.43.0.1
  n phone iptables -P FORWARD DROP; n phone iptables -A FORWARD -i lan0 -j ACCEPT
  n phone iptables -A FORWARD -m conntrack --ctstate ESTABLISHED,RELATED -j ACCEPT
  n phone iptables -t nat -A POSTROUTING -o wan0 -p udp -j MASQUERADE --random-fully
else wire tab eth0 alan 10.7.0.9/24; fi
if [ -n "$second" ]; then
  ip link add alan2 type bridge; ip link set alan2 up; wire mr2 wan0 prv 36.51.100.140/24; wire mr2 lan0 alan2 10.8.0.1/24
fi
ip -n board route add local 20.0.0.0/8 dev lo
ip -n board route add 36.51.100.2 via 36.51.100.54
for i in $(seq 129 140); do ip -n board route add 36.51.100.$i via 36.51.100.54; ip -n prov route add 36.51.100.$i dev eth1; done
ip -n prov route add 36.51.100.2 dev eth1; ip -n prov route add default via 36.51.100.53
for r in hr mr $second; do
  # not neighbours: every packet between the two passes both providers' routers, board and prov
  [ $r = hr ] && up=36.51.100.53 || up=36.51.100.54
  ip -n $r route del 36.51.100.0/24 dev wan0; ip -n $r route add $up dev wan0; ip -n $r route add default via $up
  tc -n $r qdisc add dev wan0 root netem delay 20ms 3ms loss 0.5% limit 5000
  n $r iptables -P FORWARD DROP; n $r iptables -A FORWARD -i lan0 -j ACCEPT
  n $r iptables -A FORWARD -m conntrack --ctstate ESTABLISHED,RELATED -j ACCEPT
  if [ $r = mr ] && [ -n "$mobile" ]; then
    half=; if has hotspot-half; then half="--to-ports 32768-65535"; fi
    n mr iptables -t nat -A POSTROUTING -o wan0 -p udp -j MASQUERADE $half --random-fully
    for f in wan0 lan0; do tc -n mr qdisc replace dev $f root netem delay 80ms 20ms loss 1% limit 5000; done
    for x in mr phone; do n $x sh -c 'cd /proc/sys/net/netfilter; echo 60 > nf_conntrack_udp_timeout; echo 60 > nf_conntrack_udp_timeout_stream'; done
  elif [ $r = mr2 ] && [ "$kind" = other-hotspot ]; then n mr2 iptables -t nat -A POSTROUTING -o wan0 -p udp -j MASQUERADE --random-fully
  else n $r iptables -t nat -A POSTROUTING -o wan0 -j MASQUERADE; fi
done
case $kind in steady-open*|again-open|both-open*|hotspot-open) ;; *) n hr iptables -P INPUT DROP;; esac
case $kind in away-open|both-open*) ;; *) n mr iptables -P INPUT DROP;; esac
[ -z "$second" ] || n mr2 iptables -P INPUT DROP
ip -n pc route add default via 192.168.1.1; ip -n tab route add default via $awaygw
if has 'vpn*'; then # the computer's traffic goes to a VPN machine at home, which changes the port
  ip netns add vpn; wire vpn eth0 hlan 192.168.1.30/24; ip -n vpn link set lo up; ip -n vpn route add default via 192.168.1.1
  ip link add tv0 netns pc type veth peer name tv0 netns vpn
  ip -n pc addr add 10.9.0.2/24 dev tv0; ip -n vpn addr add 10.9.0.1/24 dev tv0
  ip -n pc link set tv0 up; ip -n vpn link set tv0 up
  for x in pc vpn; do n $x sh -c 'echo 1 > /proc/sys/net/ipv4/ip_forward; for f in /proc/sys/net/ipv4/conf/*/rp_filter; do echo 0 > $f; done'; done
  ip -n pc route add default via 10.9.0.1 dev tv0 table 52
  ip -n pc rule add pref 100 lookup main suppress_prefixlength 0; ip -n pc rule add pref 101 lookup 52
  n vpn iptables -t nat -A POSTROUTING -o eth0 -p udp -j MASQUERADE --random-fully
  if has vpn-blocks; then n pc iptables -A OUTPUT -o eth0 -j DROP; fi
fi
# the recorder
for x in pc:36.51.100.2:36.51.100.1 tab:36.51.100.1:36.51.100.2; do
  ns=${x%%:*}
  n "$ns" iptables -N known
  n "$ns" iptables -A known -d 20.0.0.0/8 -p udp --dport 6881 -j RETURN
  other=${x#*:}
  for a in 36.51.100.128/28 36.51.100.120/30; do n "$ns" iptables -A known -d $a -p udp -j RETURN; done
  n "$ns" iptables -A INPUT ! -i lo
  n "$ns" iptables -A known -d "${other%:*}" -p udp -j RETURN
  n "$ns" iptables -A known -d "${other#*:}" -p udp -j RETURN # its own outside address: the library asks itself whether strangers get in
  n "$ns" iptables -A known -p icmp --icmp-type 3 -j RETURN # the system's own "nobody listens here"
  n "$ns" iptables -A known -j DROP
  n "$ns" iptables -A OUTPUT ! -o lo -j known
  n "$ns" ip6tables -A OUTPUT ! -o lo -p udp -j DROP # the system's own neighbour search is no program's
done
strays() { { n $1 iptables -nvxL known; n $1 ip6tables -nvxL OUTPUT; } | awk '$3 == "DROP" { s += $1 } END { print s + 0 }'; }
sent() { n $1 iptables -nvxL OUTPUT | awk '$3 == "known" { print $1, $2 }'; }
got() { n $1 iptables -nvxL INPUT | awk 'NR == 3 { print $1, $2 }'; }
tohim() { n pc iptables -nvxL known | awk '$3 == "RETURN" && ($9 == "36.51.100.2" || $9 == "36.51.100.128/28") { s += $1 } END { print s + 0 }'; } # what the home sent to the device
be board board > "$log/board" 2>&1 < /dev/null &
for _ in $(seq 100); do [ -s /run/far/board ] && break; sleep 0.1; done
[ "$con" = 2 ] || be tab pair > "$log/pair" 2>&1
if [ -n "$con" ]; then
  # the address at home, tried first from everywhere; a device paired by a text has none
  [ "$con" = 2 ] || n tab iptables -I known -d 192.168.1.20 -p tcp -j RETURN
  # the address at home: silence behind the plain router, "nobody there" at once from the mobile network
  if has 'hotspot*'; then export FAR_MANY=1; else n mr iptables -I FORWARD -d 192.168.1.0/24 -j DROP; fi
  if [ "$con" = 2 ]; then by=away_once.py at_home=$AWAY_HOME; else by=away.py at_home=$prog; fi
  python3 "$(dirname "$me")/../../connector/tests/$by" "$at_home" "$CONNECTOR" "$kind" /run/far "$log" > "$log/device" 2>&1 < /dev/null && r=ok || r=FAIL
  s="$(strays pc) $(strays tab)"; [ "$s" = "0 0" ] || r=FAIL
  echo "$r $row: strays $s; device sent $(sent tab), got $(got tab) (packets, bytes); $(tail -1 "$log/device")"
  exit
fi
if [ -n "${WALKS:-}" ]; then n tab python3 -I "$(dirname "$me")/walks.py" "$log/walks" > /dev/null 2>&1 < /dev/null & fi
wait=0 calls=1
case $kind in steady-open-late|both-open-late) wait=9;; again*|hotspot-again) calls=3;; esac
if [ "$kind" = off ]; then
  be pc off > "$log/home" 2>&1
  grep -q 'OFF ran' "$log/home" && [ "$(sent pc)" = "0 0" ] && [ "$(sent tab)" = "0 0" ] && r=ok || r=FAIL
  echo "$r $row: sent by the computer at home: $(sent pc) (packets, bytes)"
  exit
fi
if [ "$kind" != hotspot-off ]; then export FAR_MANY=1; fi
case $kind in steady*|again*|away*|both*|stray|midnight|clock*|other|other-app) unset FAR_MANY;; esac
off=0 off2=0; s=$(($(date +%s) % 86400))
case $kind in *midnight) off=$((86400 - s - 60)) off2=$off;; clock-slow) off=$((7200 - s)) off2=$((off - 18000));; clock-fast) off=$((79200 - s)) off2=$((off + 18000));; esac
round=0; if has 'vpn*' && [ "$kind" != vpn-off ]; then round=1; fi
be pc home FAR_CLOCK=$off FAR_ROUND=$round FAR_CARD="$(ip -n pc -o link show dev eth0 | cut -d: -f1)" > "$log/home" 2>&1 < /dev/null &
if [ "${row##*.}" != "$row" ] && [ $((${row##*.} % 2)) = 0 ]; then sleep 12; else sleep 2; fi # called at once, and later
[ "$kind" != stray ] || be pc stray > /dev/null 2>&1
export FAR_CLOCK=$off2
now() { date +%s.%N; }
pause() { timeout "$1" tail -f /dev/null || true; }
upto() { for _ in $(seq 900); do [ "$(grep -c "^$1" "$log/device")" -ge "$2" ] && return; pause 0.1; done; }
if [ $hold != 0 ]; then # a line in use, and what happens to it
  touch "$log/device"
  {
    old=36.51.100.2 home=36.51.100.1
    case $kind in *-idle) times=0;; *midnight) times=1;; *-home|other*) times=2;; *) times=3;; esac
    for i in $(seq $times); do
      # the line before is there, and has been for a while
      upto LINE "$i"; pause $((10 + RANDOM % 5))
      case $kind in *-gap|*-tunnel)
        echo "$(now) gap"; for f in wan0 lan0; do tc -n mr qdisc replace dev $f root netem loss 100%; done; pause 20;;
      esac
      case $kind in
        *-moves|*-gap)
          new=36.51.100.$((129 + i)); ip -n mr addr add $new/32 dev wan0; ip -n mr addr del $old/24 dev wan0 2> /dev/null || ip -n mr addr del $old/32 dev wan0
          ip -n mr route replace 36.51.100.54 dev wan0; ip -n mr route replace default via 36.51.100.54; old=$new;;
        *-home)
          new=36.51.100.$((119 + i)); ip -n hr addr add $new/24 dev wan0; ip -n hr addr del $home/24 dev wan0; ip -n hr route del 36.51.100.0/24 dev wan0 2> /dev/null || true
          ip -n hr route replace 36.51.100.53 dev wan0; ip -n hr route replace default via 36.51.100.53; home=$new;;
        *midnight) while [ $((($(date +%s) + off) % 86400)) -gt 43200 ]; do pause 0.5; done; pause 20; kill -9 "$(cat "$log/pid")";;
        *-reopen) kill -9 "$(cat "$log/pid")";;
        other*)
          echo "$(now) gap"; ip -n tab addr flush dev eth0
          if [ "$kind" = other-app ]; then touch /run/far/hush; kill -9 "$(cat "$log/pid")"; fi
          pause 20; if [ $((i % 2)) = 1 ]; then to=alan2 net=10.8.0; else to=alan net=10.7.0; fi
          ip link set tab-eth0 master $to; ip -n tab addr add $net.9/24 dev eth0; ip -n tab route replace default via $net.1; rm -f /run/far/hush;;
      esac
      echo "$(now) moved"
      case $kind in *-gap|*-tunnel) for f in wan0 lan0; do tc -n mr qdisc replace dev $f root netem delay 80ms 20ms loss 1% limit 5000; done;; esac
    done
  } > "$log/moves" 2>&1 < /dev/null &
  end=$(($(date +%s) + hold))
  while left=$((end - $(date +%s))) && [ $left -gt 0 ]; do
    if [ -e /run/far/hush ]; then pause 0.1; continue; fi
    ip netns exec tab env FAR_LAB=hold FAR_HOLD=$left FAR_STILL=$still "$prog" --exact far::lab::run --ignored --nocapture >> "$log/device" 2>&1 < /dev/null &
    echo $! > "$log/pid"; wait $! || true
  done
else be tab device FAR_WAIT=$wait FAR_CALLS=$calls > "$log/device" 2>&1 || true; fi
for r in hr mr; do n $r grep 36.51.100 /proc/net/nf_conntrack > "$log/ports-$r" 2> /dev/null || true; done
got=$(grep -c 'LINE after .* 25 of 25 back' "$log/device" || true); s="$(strays pc) $(strays tab)"
want="0 0"; [ "$kind" != stray ] || want="1 0"
[ -z "$none" ] || calls=0
[ "$got" = "$calls" ] && [ "$s" = "$want" ] && r=ok || r=FAIL
if [ $hold != 0 ]; then
  # each move: seconds until the next line; the last word says how long the line was gone for the person
  back=$(awk 'FNR == NR { if ($2 == "moved") m[++k] = $1; next } $1 == "LINE" { for (i = 1; i <= k; i++) if (!(i in b) && $2 > m[i] && (i == k || $2 < m[i + 1])) b[i] = $2 - m[i] }
    END { for (i = 1; i <= k; i++) printf "%s ", i in b ? sprintf("%.1f", b[i]) : "never" }' "$log/moves" "$log/device")
  if [ "$s" = "0 0" ] && [ "${back/never/}" = "$back" ] && { [ $still = 0 ] || grep -q '^KEPT' "$log/device"; }; then r=ok; else r=FAIL; fi
  if has '*midnight' && grep -q '^LOST' "$log/device"; then r=FAIL; fi # the line stood over midnight
  echo "$r $row: strays $s; device sent $(sent tab), got $(got tab) (packets, bytes); lines $(grep -c '^LINE' "$log/device"); back after $back"
  exit
fi
# with no line to be had, nothing is searched
if [ -n "$none" ] && grep -q 'search begins: true' "$log/home"; then r=FAIL; fi
echo "$r $row: strays $s; device sent $(sent tab), got $(got tab) (packets, bytes); home to it $(tohim); $(grep '^ROUND' "$log/home" | tail -1) $(grep '^CALL' "$log/device" | sed 's/, clock.*//' | tr '\n' ';')"
