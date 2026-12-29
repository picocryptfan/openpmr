"""What the device's lookup costs in a row of the sealed lab: every packet to and from the lookup nodes on eth0, summed by
socket, kind of question and place. Sizes with the IP and UDP headers. Writes its file anew every second."""
import re
import socket
import sys
import time

s = socket.socket(socket.AF_PACKET, socket.SOCK_DGRAM, socket.htons(3))
s.bind(("eth0", 0))
s.settimeout(1)
KIND, PLACE = re.compile(rb"1:q\d+:([a-z_]+)"), re.compile(rb"(?:6:target|9:info_hash)20:(.{20})", re.S)
TID = re.compile(rb"1:t(\d):")
asked, sums, began, wrote = {}, {}, time.time(), 0


def tid(b):
    m = None
    for m in TID.finditer(b):
        pass
    return b[m.end():m.end() + int(m[1])] if m else b""


while True:
    try:
        p, at = s.recvfrom(4096)
    except TimeoutError:
        p = b""
    now = time.time()
    if len(p) > 28 and p[9] == 17:
        h = (p[0] & 15) * 4
        a, b = int.from_bytes(p[h:h + 2], "big"), int.from_bytes(p[h + 2:h + 4], "big")
        out, body = at[2] == socket.PACKET_OUTGOING, p[h + 8:]
        if (b if out else a) == 6881:
            key = (a if out else b, tid(body))
            if out:
                k, t = KIND.search(body), PLACE.search(body)
                asked[key] = (key[0], k[1].decode() if k else "?", t[1][:3].hex() if t else "")
            x = sums.setdefault(asked.get(key, (key[0], "?", "")), [now - began, now - began, 0, 0, 0, 0])
            x[1] = now - began
            x[2 if out else 4] += 1
            x[3 if out else 5] += len(p)
    if now - wrote >= 1:
        wrote = now
        with open(sys.argv[1], "w") as f:
            for (port, kind, place), x in sorted(sums.items(), key=lambda i: i[1][0]):
                print(f"{x[0]:6.1f} to {x[1]:5.1f} s  port {port:5} {kind:12} {place:6}  out {x[2]:4} {x[3] / 1000:6.1f} kB  in {x[4]:4} {x[5] / 1000:6.1f} kB", file=f)
            print(f"all: out {sum(x[3] for x in sums.values()) / 1000:.1f} kB, in {sum(x[5] for x in sums.values()) / 1000:.1f} kB", file=f)
