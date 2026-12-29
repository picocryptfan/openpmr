#!/usr/bin/env python3
"""Does this network keep one outside port for a program? (for a direct line between two apps)
Python's own library only. No radio, nothing installed, nothing saved, no address printed. About 90 seconds, under 30 kB.
It asks two public first contacts of the BitTorrent lookup network, then its computers, 8 at a time and 32 at most, how they
see this one, until 4 have told (many don't answer, and many that do don't say). After a minute it asks those that told again.
Run it with: python3 try.py
"""
import ipaddress, os, socket, sys, time

FIRST = [("dht.libtorrent.org", 25401), ("dht.transmissionbt.com", 6881)]
WAIT = 60


def enc(o):
    if isinstance(o, int):
        return b"i%de" % o
    if isinstance(o, bytes):
        return b"%d:%s" % (len(o), o)
    if isinstance(o, dict):
        return b"d" + b"".join(enc(k) + enc(o[k]) for k in sorted(o)) + b"e"
    return b"l" + b"".join(map(enc, o)) + b"e"


def dec(b, i=0, deep=0):
    if deep > 8:
        raise ValueError
    c = b[i:i + 1]
    if c == b"i":
        j = b.index(b"e", i)
        return int(b[i + 1:j]), j + 1
    if c in (b"l", b"d"):
        i, out = i + 1, []
        while b[i:i + 1] != b"e":
            v, i = dec(b, i, deep + 1)
            out.append(v)
        return (out if c == b"l" else dict(zip(out[::2], out[1::2]))), i + 1
    j = b.index(b":", i)
    n = int(b[i:j])
    if n < 0 or j + 1 + n > len(b):
        raise ValueError
    return b[j + 1:j + 1 + n], j + 1 + n


def ask(sock, me, to, seconds):
    """one small question to each address; what each says our outside address and port are, and the computers it names"""
    waiting, seen, named = {}, {}, []
    for a in to:
        t = os.urandom(4)
        waiting[t] = a
        try:
            sock.sendto(enc({b"t": t, b"y": b"q", b"q": b"find_node", b"a": {b"id": me, b"target": os.urandom(20)}}), a)
        except OSError:
            pass
    end = time.monotonic() + seconds
    while waiting and time.monotonic() < end:
        sock.settimeout(max(0.05, end - time.monotonic()))
        try:
            b, a = sock.recvfrom(2048)
            m, _ = dec(b)
            t = m[b"t"]
            if waiting.get(t) != a or m.get(b"y") != b"r":
                continue
        except (OSError, ValueError, KeyError, TypeError, IndexError, RecursionError):
            continue
        del waiting[t]
        o = m.get(b"ip")
        seen[a] = (o[:4], o[4:6]) if isinstance(o, bytes) and len(o) == 6 else None
        r = m.get(b"r")
        n = r.get(b"nodes", b"") if isinstance(r, dict) else b""
        if isinstance(n, bytes):
            named += [(socket.inet_ntoa(n[i + 20:i + 24]), int.from_bytes(n[i + 24:i + 26], "big")) for i in range(0, len(n) - 25, 26)]
    return seen, named


def yes(b):
    return "yes" if b else "NO"


def main(first=FIRST, wait=WAIT, lab=False):
    six = "no"
    try:
        with socket.socket(socket.AF_INET6, socket.SOCK_DGRAM) as s:
            s.connect(("2001:db8::1", 9))  # sends nothing: only asks this computer which address it would use
            six = "yes" if ipaddress.ip_address(s.getsockname()[0].split("%")[0]) in ipaddress.ip_network("2000::/3") else "no"
    except OSError:
        pass
    doors = []
    for h, p in first:
        try:
            doors.append((socket.gethostbyname(h), p))
        except OSError:
            pass
    print("Asking. This takes about 90 seconds.", flush=True)
    sock = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
    sock.bind(("127.0.0.1" if lab else "", 0))
    me = os.urandom(20)
    seen, named = ask(sock, me, doors, 5)
    nets, asked = set(), len(doors)
    for _ in range(4):
        if sum(1 for o in seen.values() if o) >= 4:
            break
        batch = []
        for h, p in named:
            net = (h, p) if lab else h.rsplit(".", 2)[0]
            if len(batch) < 8 and p and net not in nets and (lab or ipaddress.ip_address(h).is_global) and (h, p) not in doors:
                nets.add(net)
                batch.append((h, p))
        if not batch:
            break
        asked += len(batch)
        s2, more = ask(sock, me, batch, 3)
        seen.update(s2)
        named = more + named
    told = {a: o for a, o in seen.items() if o}
    print(f"first contacts found: {len(doors)} of {len(first)}; answered: {len(seen)} of {asked}; told us our outside port: {len(told)}")
    print(f"IPv6 here: {six}")
    if len(told) < 2:  # two different places are enough to tell
        print("RESULT: not known. Too few answered: this network may block the lookup. Try once more.")
        return 2
    same_ip, same_port = len({o[0] for o in told.values()}) == 1, len({o[1] for o in told.values()}) == 1
    print(f"all saw the same address: {yes(same_ip)}; all saw the same port: {yes(same_port)}", flush=True)
    time.sleep(wait)
    again, _ = ask(sock, me, list(told), 5)
    both = [a for a, o in again.items() if o]
    kept = bool(both) and all(again[a] == told[a] for a in both)
    print(f"after {wait} seconds {len(both)} answered again; still the same address and port: {yes(kept) if both else 'not known'}")
    if same_ip and same_port and kept:
        print("RESULT: good. This network keeps one outside port, so a direct line can work from here.")
    elif same_ip and same_port and not both:
        print("RESULT: probably good, but nobody answered the second time. Try once more.")
    else:
        print("RESULT: this network changes its outside address or port. A direct line depends on the network at the other end.")
    return 0


if __name__ == "__main__":
    sys.exit(main())
