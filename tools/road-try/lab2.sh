#!/bin/bash
# try3.py (or try2.py: TRY=) in a sealed network: two homes, their routers, a VPN machine and a made-up lookup network, inside a user
# namespace of its own. No way out, nothing left behind; a packet to anywhere else is dropped and counted ("strays").
#   lab2.sh all OUTDIR [ROW...]   every row, 3 at a time or JOBS=n (each in a namespace of its own); one line a row
#   one row: unshare -rnmpf --mount-proc --kill-child bash lab2.sh row OUTDIR ROW
# A row has its process numbers to itself as well, so its lookup network ends with it (before 29 Dec it stayed, 45 MB a row).
# TRY=FILE runs another program in try3.py's place, ROWS=FILE other rows, LIMIT=seconds lets a run take longer than 180 s.
# The routers are Linux's own ("linux"), or lab2_net.py's where a habit is wanted that Linux hasn't ("nat ALLOC FILTER LIMIT BUSY").
set -euo pipefail
here=$(dirname "$(readlink -f "$0")")
#    row | home router | away router | extras | what the run must say
rows() { cat "${ROWS:-$here/lab2_rows.txt}"; }
try=${TRY:-$here/try3.py} limit=${LIMIT:-180}; export TRY2="$here/try3.py"

if [ "$1" = all ]; then
  out=$2; shift 2
  mkdir -p "$out"
  list=${*:-$(rows | sed '/^#/d;s/|.*//')}
  for r in $list; do echo "$r"; done | xargs -P"${JOBS:-3}" -I{} sh -c 'unshare -rnmpf --mount-proc --kill-child bash "$0" row "$1" "$2" < /dev/null || echo "FAIL $2: the lab itself stopped"' "$here/lab2.sh" "$out" {}
  exit
fi

out=$2; row=$3; log="$out/$row"
line=$(rows | grep "^$row|") || line=$(rows | grep "^${row%.*}|")
IFS='|' read -r _ hr mr extra want <<< "$line"
mount -t tmpfs none /run
mkdir -p /run/netns
export XTABLES_LOCKFILE=/run/xtables.lock PYTHONDONTWRITEBYTECODE=1
printf '20.0.0.1 dht.libtorrent.org\n20.0.1.1 dht.transmissionbt.com\n' > /run/hosts
echo 'hosts: files' > /run/nss
mount --bind /run/hosts /etc/hosts
mount --bind /run/nss /etc/nsswitch.conf

n() { local ns=$1; shift; ip netns exec "$ns" "$@"; }
has() { case " $extra " in *" $1 "*) return 0;; esac; return 1; }
for x in board hr mr pc tab vpn phone; do
  ip netns add $x; ip -n $x link set lo up
  n $x sh -c 'echo 1 > /proc/sys/net/ipv4/ip_forward; for f in /proc/sys/net/ipv4/conf/*/rp_filter; do echo 0 > $f; done; echo 0 > /proc/sys/net/ipv4/conf/default/rp_filter'
done
ip link add mid type bridge; ip link set mid up
ip link add hlan type bridge; ip link set hlan up
wire() { # wire NS IF BRIDGE ADDR
  ip link add "$1-$2" type veth peer name "$2" netns "$1"
  ip link set "$1-$2" master "$3" up
  ip -n "$1" addr add "$4" dev "$2"; ip -n "$1" link set "$2" up
}
wire board eth0 mid 36.51.100.53/24
wire hr wan0 mid 36.51.100.1/24
wire mr wan0 mid 36.51.100.2/24
wire hr lan0 hlan 192.168.1.1/24
wire vpn eth0 hlan 192.168.1.30/24
wire pc eth0 hlan 192.168.1.20/24
if has onehome; then wire tab eth0 hlan 192.168.1.21/24; awaygw=192.168.1.1
else
  ip link add alan type bridge; ip link set alan up
  wire mr lan0 alan 100.64.0.1/24; awaygw=100.64.0.1
  if has hotspot; then # the device behind a phone that changes the port, before the mobile network does what it does
    wire phone wan0 alan 100.64.0.9/24; ip -n phone route add default via 100.64.0.1
    ip link add plan type bridge; ip link set plan up
    wire phone lan0 plan 10.43.0.1/24; wire tab eth0 plan 10.43.0.9/24; awaygw=10.43.0.1
    n phone iptables -P FORWARD DROP; n phone iptables -A FORWARD -i lan0 -j ACCEPT
    n phone iptables -A FORWARD -m conntrack --ctstate ESTABLISHED,RELATED -j ACCEPT
    n phone iptables -t nat -A POSTROUTING -o wan0 -p udp -j MASQUERADE --random-fully
  else wire tab eth0 alan 100.64.0.9/24; fi
fi
for x in 20.0.0.0/8 24.0.0.0/5 32.0.0.0/6 21.0.0.0/8 22.0.0.0/7; do ip -n board route add local $x dev lo; done
for r in hr mr; do ip -n $r route add default via 36.51.100.53; done
ip -n pc route add default via 192.168.1.1
ip -n vpn route add default via 192.168.1.1
ip -n tab route add default via $awaygw
for r in hr mr; do tc -n $r qdisc add dev wan0 root netem delay 20ms 3ms loss 0.5% limit 5000; done
ms="80ms 20ms"; if has slow35; then ms="35ms 10ms"; fi
if has slow || has slow35; then # a mobile network: 60 to 100 ms (or 25 to 45) and 1 % lost each way, and a router that forgets a port within a minute
  # shellcheck disable=SC2086
  for f in wan0 lan0; do tc -n mr qdisc replace dev $f root netem delay $ms loss 1% limit 5000; done
  for x in mr phone; do n $x sh -c 'cd /proc/sys/net/netfilter && echo 30 > nf_conntrack_udp_timeout && echo 55 > nf_conntrack_udp_timeout_stream'; done
fi

router() { # router NS INNER HABIT
  # shellcheck disable=SC2086
  set -- "$1" "$2" $3
  if [ "$3" = linux ]; then
    n "$1" iptables -P FORWARD DROP
    n "$1" iptables -A FORWARD -i lan0 -j ACCEPT
    n "$1" iptables -A FORWARD -m conntrack --ctstate ESTABLISHED,RELATED -j ACCEPT
    if [ "${4:-}" != open ]; then n "$1" iptables -P INPUT DROP; fi
    if [ "${4:-}" = changes ]; then n "$1" iptables -t nat -A POSTROUTING -o wan0 -p udp -j MASQUERADE --random-fully
    elif [ "${4:-}" = half ]; then n "$1" iptables -t nat -A POSTROUTING -o wan0 -p udp -j MASQUERADE --to-ports 32768-65535 --random-fully
    elif [ "${4:-}" = high ]; then n "$1" iptables -t nat -A POSTROUTING -o wan0 -p udp -j MASQUERADE --to-ports 49152-65535 --random-fully
    else n "$1" iptables -t nat -A POSTROUTING -o wan0 -j MASQUERADE; fi
  else
    ip -n "$1" tuntap add t0 mode tun; ip -n "$1" link set t0 up
    ip -n "$1" route add default dev t0 table 100
    ip -n "$1" rule add iif lan0 lookup 100
    n "$1" iptables -A OUTPUT -o wan0 -p icmp -j DROP
    n "$1" python3 -I "$here/lab2_net.py" nat "$2" "$4" "$5" "$6" "$7" > "$log.$1" 2>&1 < /dev/null &
  fi
}
router hr 192.168.1.20 "$hr"
has onehome || router mr 100.64.0.9 "$mr"

if has vpn || has vpnstrict || has vpnblocks || has noright; then # the computer's traffic goes to a VPN machine at home that changes ports
  ip link add tv0 netns pc type veth peer name tv0 netns vpn
  ip -n pc addr add 10.9.0.2/24 dev tv0; ip -n vpn addr add 10.9.0.1/24 dev tv0
  ip -n pc link set tv0 up; ip -n vpn link set tv0 up
  ip -n pc route add default via 10.9.0.1 dev tv0 table 52
  ip -n pc rule add pref 100 lookup main suppress_prefixlength 0
  ip -n pc rule add pref 101 lookup 52
  n vpn iptables -t nat -A POSTROUTING -o eth0 -p udp -j MASQUERADE --random-fully
  v=2; if has vpnstrict; then v=1; fi
  n pc sh -c "echo $v > /proc/sys/net/ipv4/conf/eth0/rp_filter"
  if has vpnblocks; then n pc iptables -A OUTPUT -o eth0 -j DROP; fi
fi
if has six; then
  ip -n hr addr add 2001:db8:f::1/64 dev wan0 nodad; ip -n mr addr add 2001:db8:f::2/64 dev wan0 nodad
  ip -n hr addr add 2a00:1::1/64 dev lan0 nodad; ip -n pc addr add 2a00:1::20/64 dev eth0 nodad
  ip -n mr addr add 2a00:2::1/64 dev lan0 nodad; ip -n tab addr add 2a00:2::9/64 dev eth0 nodad
  ip -n pc route add default via 2a00:1::1; ip -n tab route add default via 2a00:2::1
  ip -n hr route add 2a00:2::/64 via 2001:db8:f::2; ip -n mr route add 2a00:1::/64 via 2001:db8:f::1
  for r in hr mr; do
    n $r sh -c 'echo 1 > /proc/sys/net/ipv6/conf/all/forwarding'
    n $r ip6tables -P FORWARD DROP; n $r ip6tables -A FORWARD -i lan0 -j ACCEPT
    n $r ip6tables -A FORWARD -m conntrack --ctstate ESTABLISHED,RELATED -j ACCEPT
  done
fi
if has sixaway; then ip -n tab addr add 2a00:2::9/64 dev eth0 nodad; ip -6 -n tab route add default dev eth0; fi
if has blocked; then n mr iptables -I FORWARD -p udp --dport 6881 -j DROP; n mr iptables -I FORWARD -p udp --dport 25401 -j DROP; fi
# the recorder: the lookup network's computers at their own two ports, and the other end's address; anything else is a stray
for x in pc tab; do
  if [ $x = pc ]; then other=36.51.100.2; other6=2a00:2::/64; else other=36.51.100.1; other6=2a00:1::/64; fi
  n $x iptables -N known; n $x ip6tables -N known
  for d in 20.0.0.0/6 24.0.0.0/5 32.0.0.0/6; do n $x iptables -A known -d $d -p udp -m multiport --dports 6881,25401 -j RETURN; done
  n $x iptables -A known -d $other -p udp -j RETURN
  n $x iptables -A known -p icmp --icmp-type 3 -j RETURN # the system's own "nobody listens here"
  n $x iptables -A known -j DROP
  n $x ip6tables -A known -d $other6 -p udp -j RETURN; n $x ip6tables -A known -p icmpv6 -j RETURN; n $x ip6tables -A known -j DROP
  if has moves; then n $x iptables -I known -d 36.51.100.128/25 -p udp -j RETURN; fi
  n $x iptables -A INPUT ! -i lo # counts what comes in
  n $x iptables -A OUTPUT ! -o lo -j known; n $x ip6tables -A OUTPUT ! -o lo -j known
done

n board python3 -I "$here/lab2_net.py" nodes > "$log.nodes" 2>&1 < /dev/null &
for _ in $(seq 300); do grep -q ready "$log.nodes" && break; timeout 0.5 tail -f /dev/null || true; done # a busy computer needs a while
grep -q ready "$log.nodes" || { echo "FAIL $row: no lookup network"; exit 1; }
if has stray; then n pc python3 -I -c 'import socket; socket.socket(socket.AF_INET, socket.SOCK_DGRAM).sendto(b"x", ("8.8.8.8", 53))' || true; fi
text=$(python3 -I "$here/try2.py" new | sed -n 1p)
bytes() { n tab iptables -nvxL "$1" | awk 'NR==3{print $1" packets "int($2/1000+0.5)" kB"}'; } # with the IP and UDP headers
if has moves; then # on the road: the far end's outside address changes in a held line, GAP seconds of nothing before it
  { for _ in $(seq 180); do grep -q HOLDING "$log.away" 2>/dev/null && break; timeout 1 tail -f /dev/null || true; done
    old=36.51.100.2
    for i in $(seq "${MOVES:-6}"); do
      timeout $((${APART:-70} + RANDOM % 15)) tail -f /dev/null || true
      if [ "${GAP:-0}" != 0 ]; then
        echo "$(date +%s.%N) gap"
        for f in wan0 lan0; do tc -n mr qdisc replace dev $f root netem loss 100%; done
        timeout "$GAP" tail -f /dev/null || true
      fi
      if [ -z "${STAYS:-}" ]; then
        new=36.51.100.$((129 + i))
        ip -n mr addr add $new/24 dev wan0; ip -n mr addr del $old/24 dev wan0; ip -n mr route replace default via 36.51.100.53
        old=$new
      fi
      if [ "${GAP:-0}" != 0 ]; then for f in wan0 lan0; do tc -n mr qdisc replace dev $f root netem delay $ms loss 1% limit 5000; done; fi
      echo "$(date +%s.%N) moved"
    done; } > "$log.moves" 2>&1 < /dev/null &
fi
if has portsonly; then
  mode=ports; if has spread; then mode=spread try=$here/try3.py; fi # try2.py doesn't know that word
  n pc timeout 200 python3 -I "$try" $mode > "$log.home" 2>&1 < /dev/null || true
  says=$(tr '\n' ' ' < "$log.home"); says=${says//|/}
  if [[ $says =~ $want && ! $says =~ 36\.51|192\.168 ]]; then echo "ok | $row | $says"; else echo "FAIL | $row | $says"; fi
  exit
fi
opt=""; if has both; then opt=both; fi
if has twice; then # the same text used a second time: the notes of the first run are still there
  n pc timeout 200 python3 -I "$here/try2.py" home "$text" > /dev/null 2>&1 < /dev/null & h=$!
  n tab timeout 200 python3 -I "$here/try2.py" away "$text" > /dev/null 2>&1 < /dev/null || true
  wait $h || true
fi
start=$(date +%s)
if has alone; then echo "RESULT: (not started)" > "$log.home"; h=""
else
  # shellcheck disable=SC2086
  prog=$try; if has noright; then prog="$here/lab2_net.py noright"; fi
  n pc timeout $((limit + 20)) python3 -I $prog home - $opt > "$log.home" 2>&1 <<< "$text" & h=$!
fi
if has late; then timeout 45 tail -f /dev/null || true; fi
# shellcheck disable=SC2086
n tab timeout $((limit + 20)) python3 -I "$try" away - $opt > "$log.away" 2>&1 <<< "$text" || true
[ -z "$h" ] || wait "$h" || true
took=$(($(date +%s) - start))
strays=0
for x in pc tab; do strays=$((strays + $(n $x iptables -nvxL known | awk '$3=="DROP"{print $1}') + $(n $x ip6tables -nvxL known | awk '$3=="DROP"{print $1}'))); done
bad=""
grep -q "36\.51\|192\.168\|10\.43\|100\.64\|20\.0\.\|2a00\|Traceback" "$log.home" "$log.away" && bad="an address or a trace was printed"
grep -qi "$text" "$log.home" "$log.away" && bad="the text was printed"
[ $took -le "$limit" ] || bad="took too long"
if has stray; then [ $strays -ge 1 ] || bad="the recorder missed a stray packet"; else [ "$strays" = 0 ] || bad="$strays strays"; fi
for e in home away; do
  [ "$e" = home ] && has alone && continue
  grep -q "^RESULT: $want" "$log.$e" || bad="$e says: $(grep '^RESULT' "$log.$e" | cut -c1-90)"
done
says=$(grep -h 'LINE' "$log.home" | sed 's/^- //;s/ came back//' | tr '\n' ';' || true)
echo "${bad:+FAIL }${bad:-ok} | $row | ${took} s | strays $strays | far end out $(bytes OUTPUT), in $(bytes INPUT) | ${says:-$(grep -h '^RESULT' "$log.away" | cut -c1-80)} | $(grep -h 'ports in use' "$log.mr" 2>/dev/null | tail -1)"
