"""The sealed lab's stand-ins for try2.py: a lookup network of a million computers, and a router whose habits can be chosen.
Only lab2.sh starts this, inside network namespaces with no way out.
  nodes                                     1,048,576 lookup computers at 20.0.0.1 to 35.255.255.1, half of them dead,
                                            two in five that say what they see, some liars, some that send rubbish
  noright home TEXT                         try2.py where a program may not choose its network card
  nat INNER ALLOC FILTER LIMIT BUSY         ALLOC keep, random, count, address (one for each address) or block:512   FILTER strict, address or any
"""
import array, bisect, fcntl, hashlib, heapq, importlib.util, os, random, selectors, socket, struct, subprocess, sys, tempfile, time

here = os.path.dirname(os.path.abspath(__file__))
sp = importlib.util.spec_from_file_location("t", os.path.join(here, "try2.py"))
t = importlib.util.module_from_spec(sp)
sys.dont_write_bytecode = True
sp.loader.exec_module(t)
FIRST = {"20.0.0.1": 25401, "20.0.1.1": 6881}


def ident(n):
    return hashlib.sha1(b"lab" + n.to_bytes(4, "big")).digest()


def signed(k, sig, m):
    """checked by openssl, not by the code under test"""
    with tempfile.TemporaryDirectory() as d:
        for name, b in (("k", bytes.fromhex("302a300506032b6570032100") + k), ("s", sig), ("m", m)):
            open(f"{d}/{name}", "wb").write(b)
        return subprocess.run(["openssl", "pkeyutl", "-verify", "-pubin", "-keyform", "DER", "-inkey", f"{d}/k", "-rawin", "-in", f"{d}/m",
                               "-sigfile", f"{d}/s"], capture_output=True).returncode == 0


def nodes():
    size = 1 << 20
    row = sorted((int.from_bytes(ident(n)[:8], "big") << 20 | n) for n in range(size))
    heads, who = array.array("Q", (x >> 20 for x in row)), array.array("L", (x & size - 1 for x in row))
    row = None
    s = {}
    for port in (6881, 25401):
        s[port] = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
        s[port].setsockopt(socket.IPPROTO_IP, 8, 1)  # IP_PKTINFO: which of the million was asked
        s[port].bind(("0.0.0.0", port))
    sel = selectors.DefaultSelector()
    for x in s.values():
        sel.register(x, selectors.EVENT_READ)
    kept, later, checked = {}, [], {}
    print("ready", flush=True)

    def close(me, target):
        """8 computers this one knows, nearer to the target than itself where there are any"""
        a, b = int.from_bytes(ident(me)[:8], "big"), int.from_bytes(target[:8], "big")
        same, out = 64 - (a ^ b).bit_length(), []
        for bits in range(min(same + 1, 40), -1, -1):
            lo = b >> 64 - bits << 64 - bits if bits else 0
            i, j = bisect.bisect_left(heads, lo), bisect.bisect_right(heads, lo + (1 << 64 - bits) - 1)
            more = [k for k in (range(i, j) if j - i < 60 else random.sample(range(i, j), 12)) if k not in out]
            out += sorted(more, key=lambda k: heads[k] ^ b)[:8 - len(out)]
            if len(out) >= 8:
                break
        return b"".join(ident(who[k]) + bytes([20 + (who[k] >> 16), who[k] >> 8 & 255, who[k] & 255, 1]) + (6881).to_bytes(2, "big") for k in out)

    while True:
        for k, _ in sel.select(max(0, later[0][0] - time.monotonic()) if later else 1):
            b, anc, _, a = k.fileobj.recvmsg(2048, 256)
            at = socket.inet_ntoa(anc[0][2][4:8])
            q = [int(x) for x in at.split(".")]
            n = (q[0] - 20 << 16) + (q[1] << 8) + q[2]
            h = hashlib.sha1(b"habit" + n.to_bytes(4, "big")).digest()
            first = at in FIRST
            if not 0 <= n < size or h[0] < 128 and not first:
                continue
            m, _ = t.dec(b)
            ar, r = m[b"a"], {b"id": ident(n)}
            token = hashlib.sha1(b"token" + at.encode() + a[0].encode()).digest()[:8]
            if m[b"q"] == b"put":
                msg = b"3:seqi%de1:v" % ar[b"seq"] + t.enc(ar[b"v"])
                key = ar[b"k"], ar[b"sig"], msg
                if key not in checked:
                    checked[key] = signed(*key)
                place = hashlib.sha1(ar[b"k"]).digest()
                old = kept.get((n, place))
                if not checked[key] or ar[b"token"] != token or len(t.enc(ar[b"v"])) > 1000 or old and old[b"seq"] >= ar[b"seq"]:
                    print("put refused", flush=True)
                    continue
                kept[n, place] = {x: ar[x] for x in (b"k", b"seq", b"sig", b"v")}
            else:
                r.update({b"nodes": close(n, ar[b"target"]), b"token": token}, **{})
                r.update(kept.get((n, ar[b"target"]), {}))
            o = {b"t": m[b"t"], b"y": b"r", b"r": r}
            if h[1] < 102:
                o[b"ip"] = socket.inet_aton(a[0]) + a[1].to_bytes(2, "big")
                if h[2] < 8:
                    o[b"ip"] = b"\x09\x09\x09\x09\x12\x34"  # a liar
            out = [t.enc(o)]
            if h[3] < 25:
                out = [b"", b"d", b"i9", b"99999999999:x", b"l" * 900, os.urandom(300), t.enc({b"t": m[b"t"], b"y": b"r"})] + out
            due = time.monotonic() + 0.02 + h[4] / 255 * 0.5
            for x in out:
                heapq.heappush(later, (due, random.random(), k.fileobj, x, at, a))
        while later and later[0][0] <= time.monotonic():
            _, _, so, x, at, a = heapq.heappop(later)
            try:
                so.sendmsg([x], [(socket.IPPROTO_IP, 8, struct.pack("I4s4s", 0, socket.inet_aton(at), b"\0" * 4))], 0, a)
            except OSError:
                pass


def head(b):
    s = sum(struct.unpack("!10H", b))
    s = (s & 0xffff) + (s >> 16)
    return 0xffff & ~(s + (s >> 16))


def nat(inner, alloc, filt, limit, busy):
    """one customer behind a router: UDP from the tunnel t0 goes out by sockets of the router's own"""
    tun = os.open("/dev/net/tun", os.O_RDWR)
    fcntl.ioctl(tun, 0x400454ca, struct.pack("16sH", b"t0", 0x1001))
    sel, maps, most, refused = selectors.DefaultSelector(), {}, 0, 0
    sel.register(tun, selectors.EVENT_READ)
    base = random.randrange(20, 120) * 512
    counter, swept, taken = random.randrange(20000, 50000), 0, set()
    while True:
        for k, _ in sel.select(1):
            now = time.monotonic()
            if k.fileobj == tun:
                b = os.read(tun, 4096)
                n = (b[0] & 15) * 4
                if b[0] >> 4 != 4 or b[9] != 17 or socket.inet_ntoa(b[12:16]) != inner:
                    continue
                sp_, dp, ln = struct.unpack("!3H", b[n:n + 6])
                dst = socket.inet_ntoa(b[16:20])
                key = (sp_,) if alloc == "keep" else (sp_, dst) if alloc == "address" else (sp_, dst, dp)
                if key not in maps:
                    if len(maps) + busy >= limit:
                        refused += 1
                        continue
                    s = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
                    for _ in range(2000):
                        counter += random.randrange(1, 6)  # other customers take ports too
                        port = {"count": counter, **dict.fromkeys(("random", "keep", "address"), random.randrange(1024, 65536))}.get(
                            alloc, base + random.randrange(512))
                        try:
                            s.bind(("0.0.0.0", port))
                            break
                        except OSError:
                            pass
                    s.setblocking(False)
                    maps[key] = [s, now, set(), sp_]
                    sel.register(s, selectors.EVENT_READ, maps[key])
                    if len(maps) > most:
                        most = len(maps)
                        if most % 16 == 0:
                            print("most ports in use", most, flush=True)
                m = maps[key]
                m[1] = now
                m[2].add((dst, dp))
                m[2].add(dst)
                try:
                    m[0].sendto(b[n + 8:n + ln], (dst, dp))
                except OSError:
                    pass
            else:
                try:
                    b, a = k.fileobj.recvfrom(4096)
                except OSError:
                    continue
                if filt == "strict" and a not in k.data[2] or filt == "address" and a[0] not in k.data[2]:
                    continue
                h = struct.pack("!BBHHHBBH4s4s", 69, 0, 28 + len(b), 0, 0, 64, 17, 0, socket.inet_aton(a[0]), socket.inet_aton(inner))
                h = h[:10] + head(h).to_bytes(2, "big") + h[12:]
                os.write(tun, h + struct.pack("!4H", a[1], k.data[3], 8 + len(b), 0) + b)
        now = time.monotonic()
        if now - swept > 1:
            swept = now
            for key in [x for x, m in maps.items() if now - m[1] > 30]:
                sel.unregister(maps[key][0])
                maps.pop(key)[0].close()


class NoRight(socket.socket):
    def setsockopt(self, level, what, *more):
        if what == socket.SO_BINDTODEVICE:
            raise PermissionError(1, "not permitted")
        super().setsockopt(level, what, *more)


if __name__ == "__main__":
    if sys.argv[1] == "nodes":
        nodes()
    elif sys.argv[1] == "noright":  # try2.py on a computer that lets no ordinary program choose its network card
        t.socket.socket = NoRight
        sys.exit(t.main(sys.argv[1:]))
    else:
        nat(sys.argv[2], sys.argv[3], sys.argv[4], int(sys.argv[5]), int(sys.argv[6]))
