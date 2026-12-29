#!/usr/bin/env python3
"""Can two computers, each behind its own router, make a direct line with nobody in between? One program for both ends.

  python3 try3.py new 15       makes the one-time text for a run that starts 15 minutes from now
  python3 try3.py home -       at home; "-" reads the text from standard input, so it is in no process list and no history
  python3 try3.py away -       on the other network, started at the same time
  python3 try3.py ports        only asks whether this network keeps one outside port for 60 seconds; leaves no note
  python3 try3.py spread       only asks how the outside ports lie, 30 seconds at most; one end, no text, no note

The same as try2.py, and it works with a try2.py at the other end. New: "spread", the line "ports as they lie" (never an
address), and the line "Times", which says what the wait for the other end's note is made of.

EVERYTHING IT DOES ON THE NETWORK, all of it UDP from ports of its own:
1. Looks up two names the way every program here does: dht.libtorrent.org and dht.transmissionbt.com.
2. Asks computers of BitTorrent's public lookup network, 192 at most, 50 to 100 as a rule. Each sees this end's address.
   It shares and fetches no files, and answers nobody's questions.
3. Leaves one small sealed, signed note (BEP 44) with up to 16 of them, at a place that follows from the text: first a key
   made for this run, then, once the other end's key is there, this end's outside address and ports. Until it has the other
   end's note it asks 3 of them every 3 seconds, and leaves its own again every 20. At the end it puts an empty note over its own.
4. Once it has the other end's note it sends 20-byte words to that end, 4 a second, and to nobody else.
5. Only where one end's router gives every connection a new port: that end sends from up to 256 ports of its own, and the
   other tries ports of that one address, 50 packets a second for 70 seconds at most (3,500 packets). It stops at the first hit.
6. When a line stands: 5 words a second for 10 seconds, to see that it holds.
It stops by itself within 3 minutes, also if something in it hangs, and says at the end how much it sent.

WHAT IT DOESN'T DO: it needs no root, installs nothing, saves nothing, starts no other program, touches no radio, changes no
setting, asks no router to open anything, and prints neither an address nor the text (only "new" prints the text).
It reads the text and, on Linux, /proc/net/route and /sys/class/net, to find the network card behind a VPN: a VPN is tried
through and around, for this program's own packets only. Where that isn't allowed, it says so and goes on.

THE TEXT is good for one run, from 1 minute before the agreed time to 3 minutes after it; both ends refuse it otherwise.
Whoever else has it during the run could pretend to be the other end, and so learn an address or spoil the try; there is
nothing here to get into. Afterwards it opens nothing, not even a kept copy of the notes: the keys that sealed the addresses
were made for the run and are gone. The computers that kept the notes saw both addresses anyway, as senders.
"""
import base64, collections, hashlib, hmac, ipaddress, json, os, random, selectors, socket, struct, sys, threading, time

FIRST = [("dht.libtorrent.org", 25401), ("dht.transmissionbt.com", 6881)]
WAIT, MAX_ASKED, OPEN, PACE, TRICK, HOLD, STOP = 172, 192, 256, 50, 70, 10, 178

# --- the note's signature (Ed25519, RFC 8032) and its seal
P, Q = 2**255 - 19, 2**252 + 27742317777372353535851937790883648493
D = -121665 * pow(121666, P - 2, P) % P
BY = 4 * pow(5, P - 2, P) % P
BX = 15112221349535400772501151409588531511454012693041857206046113283949847762202


def add(a, b):
    k, l, m, n = (a[1] - a[0]) * (b[1] - b[0]), (a[1] + a[0]) * (b[1] + b[0]), 2 * a[3] * b[3] * D, 2 * a[2] * b[2]
    e, f, g, h = l - k, n - m, n + m, l + k
    return e * f % P, g * h % P, f * g % P, e * h % P


def point(n):
    q, b = (0, 1, 1, 0), (BX, BY, 1, BX * BY % P)
    while n:
        if n & 1:
            q = add(q, b)
        b, n = add(b, b), n >> 1
    z = pow(q[2], P - 2, P)
    return (q[1] * z % P | (q[0] * z % P & 1) << 255).to_bytes(32, "little")


def number(*b):
    return int.from_bytes(hashlib.sha512(b"".join(b)).digest(), "little") % Q


def halves(seed):
    h = hashlib.sha512(seed).digest()
    return int.from_bytes(h[:32], "little") & (1 << 254) - 8 | 1 << 254, h[32:]


def sign(a, prefix, m):
    pub, r = point(a), number(prefix, m)
    R = point(r)
    return R + ((r + number(R, pub, m) * a) % Q).to_bytes(32, "little")


def x25519(k, u=9):
    """RFC 7748; for the keys that live only as long as a run"""
    k = k & (1 << 254) - 8 | 1 << 254
    x2, z2, x3, z3, was = 1, 0, u, 1, 0
    for i in range(254, -1, -1):
        b = k >> i & 1
        if b != was:
            x2, z2, x3, z3 = x3, z3, x2, z2
        was = b
        a, c, da, cb = (x2 + z2) ** 2 % P, (x2 - z2) ** 2 % P, (x3 - z3) * (x2 + z2) % P, (x3 + z3) * (x2 - z2) % P
        x3, z3 = (da + cb) ** 2 % P, u * (da - cb) ** 2 % P
        x2, z2 = a * c % P, (a - c) * (a + 121665 * (a - c)) % P
    if was:
        x2, z2 = x3, z3
    return x2 * pow(z2, P - 2, P) % P


def mask(key, n, b):
    s = b"".join(hashlib.blake2b(n + bytes([i]), key=key, person=b"note").digest() for i in range(len(b) // 64 + 1))
    return bytes(x ^ y for x, y in zip(b, s))


def tag(key, b, size=16):
    return hashlib.blake2b(b, key=key, person=b"tag", digest_size=size).digest()


def seal(key, b):
    n = os.urandom(16)
    c = n + mask(key, n, b)
    return c + tag(key, c)


def unseal(key, b):
    if len(b) < 32 or not hmac.compare_digest(tag(key, b[:-16]), b[-16:]):
        return None
    return mask(key, b[:16], b[16:-16])


# --- the lookup network's language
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


# --- the ways out of this computer
def door(six, card, at=""):
    s = socket.socket(socket.AF_INET6 if six else socket.AF_INET, socket.SOCK_DGRAM)
    if card:
        s.setsockopt(socket.SOL_SOCKET, socket.SO_BINDTODEVICE, card.encode() + b"\0")
    s.bind((at, 0))
    s.setblocking(False)
    return s


def source(six, card):
    """the address this computer would send from; sends nothing"""
    try:
        with door(six, card) as s:
            s.connect(("2001:db8::1" if six else "192.0.2.1", 9))
            a = s.getsockname()[0].split("%")[0]
            return a if not six or ipaddress.ip_address(a) in ipaddress.ip_network("2000::/3") else None
    except OSError:
        return None


def real_card():
    """Linux: the network card that holds the ordinary default route, whatever a VPN has put in front of it"""
    out = []
    try:
        for f in map(str.split, open("/proc/net/route").read().split("\n")[1:]):
            if len(f) > 7 and f[1] == f[7] == "00000000":
                d = "/sys/class/net/" + f[0]
                if open(d + "/type").read().strip() == "1" and not os.path.exists(d + "/tun_flags"):
                    out.append((int(f[6]), f[0]))
    except (OSError, ValueError):
        pass
    return min(out)[1] if out else None


class Way:
    def __init__(self, name, six, card, at):
        self.name, self.six, self.card, self.at, self.told = name, six, card, at if six else "", {}
        self.sock = door(six, card, self.at)

    def view(self):
        """outside address, the ports it was seen with, and whether it keeps one"""
        if self.six:
            return self.at, [self.sock.getsockname()[1]], True
        if not self.told:
            return None
        a = collections.Counter(o[0] for o in self.told.values()).most_common(1)[0][0]
        c = collections.Counter(o[1] for o in self.told.values() if o[0] == a)
        port, n = c.most_common(1)[0]
        rest = sorted(p for p in c if p != port)
        return a, [port] + (rest if len(rest) < 8 else rest[:3] + rest[-4:]), n >= 2 and n >= 0.75 * sum(c.values())  # one that names another address has no say in this


def ways_out(say=print):
    card, out, have = real_card(), [], set()
    if card:
        try:
            door(False, card).close()
        except OSError:
            card = None
            say("- around a VPN, if there is one: this computer doesn't allow it to an ordinary program. Going on without.")
    for six in (False, True):
        for c in (None, card):
            at = source(six, c)
            if at and at not in have:
                have.add(at)
                out.append(Way(("IPv6, " if six else "") + ("around the VPN" if c else "the ordinary way out"), six, c, at))
    return out


class Count:
    out = out_bytes = back = back_bytes = 0


def post(sock, b, a):
    try:
        sock.sendto(b, a)
        Count.out += 1
        Count.out_bytes += len(b)
    except OSError:
        pass


# --- the lookup: walks to the places of the two notes, leaves ours, asks for theirs
class Look:
    def __init__(self, ways, mine, theirs, first):
        self.ways, self.mine, self.theirs, self.first, self.me = [w for w in ways if not w.six], mine, theirs, first, os.urandom(20)
        self.known, self.nets, self.alive, self.token, self.sent, self.tried = {}, set(), {}, {}, {}, {}
        self.answered, self.asked, self.held, self.found, self.turn = set(), set(), set(), None, 0
        self.when = {}
        self.used = False

    def get(self, a, place, now):
        if a in self.asked or len(self.asked) < MAX_ASKED:
            self.asked.add(a)
            self.when.setdefault(a, len(self.when))
            self.tried[a, place] = now
            for w in self.ways:
                t = os.urandom(4)
                self.sent[t] = w, a, place
                post(w.sock, enc({b"t": t, b"y": b"q", b"q": b"get", b"ro": 1, b"a": {b"id": self.me, b"target": place}}), a)

    def far(self, who, place):
        return int.from_bytes(who, "big") ^ int.from_bytes(place, "big")

    def walk(self, now):
        """asks nearer and nearer computers; True once the 8 nearest to both places have answered"""
        if not self.answered:
            for a in self.first:
                for place in (self.mine, self.theirs):
                    if now - self.tried.get((a, place), -9) > 3:
                        self.get(a, place, now)
            return False
        done = True
        for place in (self.mine, self.theirs):
            row = [a for a in self.known if (a, place) in self.answered or now - self.tried.get((a, place), now) < 2]
            row = sorted(row, key=lambda a: self.far(self.known[a], place))[:8]
            new = [a for a in row if (a, place) not in self.tried]
            waiting = [a for a in row if a not in new and (a, place) not in self.answered]
            for a in new[:max(0, 3 - len(waiting))]:
                self.get(a, place, now)
            done = done and all((a, place) in self.answered for a in row)
        return done or len(self.asked) >= MAX_ASKED

    def more(self, now):
        for a in [a for a in self.known if a not in self.asked][:8]:
            self.get(a, self.mine, now)

    def near(self, place, n):
        return sorted((a for a in self.alive if (a, place) in self.answered), key=lambda a: self.far(self.alive[a], place))[:n]

    def leave(self, seed, note, seq):
        a_, prefix = halves(seed)
        sig, k = sign(a_, prefix, b"3:seqi%de1:v" % seq + enc(note)), point(a_)
        for a in self.near(self.mine, 16):
            for w in self.ways:
                if (w, a) in self.token:
                    t = os.urandom(4)
                    self.sent[t] = w, a, None
                    post(w.sock, enc({b"t": t, b"y": b"q", b"q": b"put", b"ro": 1, b"a": {
                        b"id": self.me, b"k": k, b"seq": seq, b"sig": sig, b"token": self.token[w, a], b"v": note}}), a)
                    break

    def poll(self, now):
        row = self.near(self.theirs, 8)
        for i in range(min(3, len(row))):
            self.get(row[(self.turn + i) % len(row)], self.theirs, now)
        self.turn += 3

    def hear(self, w, b, a):
        try:
            m, _ = dec(b)
            if m.get(b"y") != b"r" or self.sent.get(m[b"t"], (0, 0))[:2] != (w, a):
                return
            place = self.sent.pop(m[b"t"])[2]
            o, r = m.get(b"ip"), m[b"r"]
            if isinstance(o, bytes) and len(o) == 6:
                w.told[a] = socket.inet_ntoa(o[:4]), int.from_bytes(o[4:], "big")
            if place is None:
                self.held.add(a)
                return
            self.answered.add((a, place))
            if len(r[b"id"]) == 20:
                self.alive[a] = self.known[a] = r[b"id"]
            if place == self.mine and isinstance(r.get(b"token"), bytes):
                self.token[w, a] = r[b"token"]
            n = r.get(b"nodes", b"")
            for i in range(0, len(n) - 25, 26):
                h, p = socket.inet_ntoa(n[i + 20:i + 24]), int.from_bytes(n[i + 24:i + 26], "big")
                net = h.rsplit(".", 1)[0]
                if p and net not in self.nets and ipaddress.ip_address(h).is_global and len(self.known) < 2000:
                    self.nets.add(net)
                    self.known[h, p] = n[i:i + 20]
            if place == self.mine and r.get(b"v"):
                self.used = True  # a note of this end's own, from an earlier run with the same text
            if place == self.theirs and isinstance(r.get(b"v"), bytes) and isinstance(r.get(b"seq"), int):
                if not self.found or r[b"seq"] > self.found[0]:
                    self.found = r[b"seq"], r[b"v"]
        except (ValueError, KeyError, TypeError, IndexError, AttributeError, RecursionError):
            pass


def spread(look, w):
    """how the outside ports lie, in the order the questions went out; the address stays out of it"""
    most = collections.Counter(o[0] for o in w.told.values()).most_common(1)[0][0]
    row = [w.told[a][1] for a in sorted(w.told, key=look.when.get) if w.told[a][0] == most]
    steps, part = [y - x for x, y in zip(row, row[1:])], collections.Counter(p >> 12 for p in row)
    return (f"ports as they lie: {len(row)} told by one address, {len(w.told) - len(row)} by another; {len(set(row))} different, from {min(row)} to {max(row)}, "
            f"width {max(row) - min(row)}; steps up by 1 to 64: {sum(0 < s <= 64 for s in steps)} of {len(steps)}, down by 1 to 64: "
            f"{sum(-64 <= s < 0 for s in steps)}; even: {sum(p % 2 == 0 for p in row)}; in {len({p >> 9 for p in row})} blocks of 512 and "
            f"{len({p >> 11 for p in row})} of 2,048; in each sixteenth of all ports: {' '.join(str(part[i]) for i in range(16))}")


# --- one way out of ours against one of theirs
class Pair:
    def __init__(self, name, way, their, now):
        self.name, self.way, self.start = name, way, now
        self.addr, self.ports, keeps = their[0], their[1], their[2]
        mine = way.view()
        self.kind = ("same" if mine[0] == self.addr else "plain" if mine[2] and keeps else "open" if keeps else
                     "tries" if mine[2] else "both")
        self.many, self.heard, self.line, self.next, self.nextpace, self.tried = [], None, None, 0, 0, set()
        self.sent10 = self.back10 = self.turn = 0
        self.rtt, self.row, self.share = [], None, 1

    def list_ports(self):
        """first between the ports seen and a little around them; every second one anywhere when those lie close together (a carrier
        that deals out blocks, or counts up and has moved on)"""
        every = random.sample(range(1024, 65536), 64512)
        lo, hi = min(self.ports), max(self.ports)
        if len(self.ports) > 2:
            m = max(512, (hi - lo) // 8)
            close = list(range(max(1024, lo - m), min(65535, hi + m) + 1))
            random.shuffle(close)
            for p in close:
                yield p
                if hi - lo < 4096:
                    yield every.pop()
        yield from every


def doors(first=None):
    out = []
    for h, p in first if first is not None else FIRST:
        try:
            out.append((socket.gethostbyname(h), p))
        except OSError:
            pass
    return out


def sane(o):
    """one way out as the other end's note gives it: an address on the internet and 1 to 9 ports"""
    if not o[0]:
        return False
    a = ipaddress.ip_address(o[0])
    return a.is_global and not a.is_multicast and 0 < len(o[1]) < 10 and all(0 < p < 65536 for p in o[1])


def digest(key, *b):
    return hashlib.blake2b(b"".join(b), key=key, digest_size=32).digest()


class Run:
    def __init__(self, role, secret, both=False, first=None, say=print):
        self.role, self.other, self.both, self.say, self.t0 = role, "away" if role == "home" else "home", both, say, time.monotonic()
        key = lambda what: digest(secret, what.encode())
        self.secret, self.seed, self.box, self.their_box = secret, key(role + " sign"), key(role + " note"), key(self.other + " note")
        self.private = int.from_bytes(os.urandom(32), "little")
        self.public, self.their_public, self.inner, self.talk = x25519(self.private).to_bytes(32, "little"), None, {}, b""
        places = [hashlib.sha1(point(halves(key(r + " sign"))[0])).digest() for r in (role, self.other)]
        self.ways, self.pairs, self.seq, self.note_at, self.said = ways_out(say), [], 0, None, None
        self.sel = selectors.DefaultSelector()
        for w in self.ways:
            self.sel.register(w.sock, selectors.EVENT_READ, w)
        self.look, self.wrote, self.times = Look(self.ways, *places, doors(first)), 0, {}

    def now(self):
        return time.monotonic() - self.t0

    def mark(self, what):
        self.times.setdefault(what, self.now())

    # what the two ends say to each other: who, what, which pair, a clock; and a tag that only the two ends can make
    def word(self, kind, pair, t):
        b = (self.role[:1].encode().upper() + bytes([kind, *pair.name]) + struct.pack("!d", t))
        return b + tag(self.talk, b, 8)

    def hello(self, pair, sock, a):
        post(sock, self.word(1, pair, self.now()), a)
        pair.sent10 += pair.line is not None

    def hear(self, sock, w, b, a):
        Count.back += 1
        Count.back_bytes += len(b)
        a = a[:2]
        if b[:1] == b"d":
            self.look.hear(w, b, a)
        elif len(b) == 20 and b[:1] == self.other[:1].encode().upper() and hmac.compare_digest(tag(self.talk, b[:12], 8), b[12:]):
            for p in self.pairs:
                if bytes(p.name) == b[2:4] and p.kind not in ("same",):
                    now = self.now()
                    t, = struct.unpack("!d", b[4:12])
                    p.heard = sock, a, now
                    if b[1] == 1:
                        post(sock, self.word(2, p, t), a)
                    elif b[1] == 2:
                        if not p.line:
                            p.line = sock, a, now
                        elif p.line[2] <= t < p.line[2] + HOLD:
                            p.back10 += 1
                            p.rtt.append(now - t)

    def meet(self, now):
        """a new note of theirs: first their key for this run, then their ways out, each of ours against each of theirs"""
        self.seq, b = self.look.found[0], unseal(self.their_box, self.look.found[1])
        if not b or b == self.said or abs(self.seq - time.time()) > 300 or not any(b[:32]):  # no key in it: that end has finished
            return
        if b[:32] != self.their_public:
            shared = x25519(self.private, int.from_bytes(b[:32], "little") % 2**255)
            if not shared:
                return
            self.their_public = b[:32]
            self.mark("their key read")
            k = digest(self.secret, shared.to_bytes(32, "little"), *sorted((self.public, self.their_public)))
            self.inner, self.talk = {r: digest(k, r.encode()) for r in ("home", "away")}, digest(k, b"talk")
            self.leave(now)
        theirs = unseal(self.inner[self.other], b[32:])
        if not theirs:
            return
        self.said, theirs = b, json.loads(theirs)
        self.mark("their address read")
        for p in self.pairs:
            for s, _ in p.many:
                self.sel.unregister(s)
                s.close()
        self.pairs = []
        for i, w in enumerate(self.ways):
            for j, o in enumerate(theirs):
                if w.view() and sane(o) and w.six == (":" in o[0]):
                    self.pairs.append(Pair((i, j) if self.role == "home" else (j, i), w, o, now))
        search = [p for p in self.pairs if p.kind == "tries" or p.kind == "both" and self.both]
        for p in search:
            if p.addr != search[0].addr:
                p.kind = "left"
        for k in ("open", "tries"):
            row = [p for p in self.pairs if p.kind == k or p.kind == "both" and self.both]
            for p in row:
                p.share = len(row)

    def step(self, p, now):
        """sends what is due for one pair; True when it is finished"""
        plain = [q for q in self.pairs if q.kind == "plain"]
        go = p.start + (6 if plain and p.kind != "plain" else 0)
        if p.kind in ("same", "left") or p.kind == "both" and not self.both or p.kind != "plain" and any(q.line for q in plain):
            return True
        if p.line:
            if now >= p.next and now < p.line[2] + HOLD:
                p.next = now + 0.2
                self.hello(p, *p.line[:2])
            return now > p.line[2] + HOLD + 3
        if now > go + (30 if p.kind == "plain" else TRICK):
            return True
        fresh = p.heard and now - p.heard[2] < 5
        if now >= p.next:
            p.next = now + 0.25
            if fresh:
                self.hello(p, *p.heard[:2])
            if p.kind != "tries":
                self.hello(p, p.way.sock, (p.addr, p.ports[0]))
        if fresh or p.kind == "plain" or now < go:
            return False
        while p.nextpace <= now:
            p.nextpace = max(p.nextpace, now - 0.1) + p.share / PACE
            if p.kind in ("tries", "both"):
                p.row = p.row or p.list_ports()
                port = next(p.row, None)
                if port:
                    p.tried.add(port)
                    self.hello(p, p.way.sock, (p.addr, port))
            if p.kind in ("open", "both") and now > go + 5:  # the tries go first: some routers want to have sent before they hear
                if len(p.many) < OPEN // p.share:
                    try:
                        s = door(p.way.six, p.way.card, p.way.at)
                        self.sel.register(s, selectors.EVENT_READ, p.way)
                        p.many.append([s, now])
                        self.hello(p, s, (p.addr, p.ports[0]))
                    except OSError:
                        p.share = max(p.share, OPEN // max(1, len(p.many)))
                elif p.many:
                    o = p.many[p.turn % len(p.many)]
                    if now - o[1] > 10:
                        o[1], p.turn = now, p.turn + 1
                        self.hello(p, o[0], (p.addr, p.ports[0]))
        return False

    def go(self):
        ready, polled, asked_more, last = False, -9, -9, False
        self.say("Asking the lookup network. This takes up to 3 minutes.", flush=True)
        while self.now() < WAIT:
            for k, _ in self.sel.select(0.01):
                for _ in range(64):
                    try:
                        b, a = k.fileobj.recvfrom(2048)
                    except BlockingIOError:
                        break
                    except OSError:  # an answer that nobody listens there
                        continue
                    self.hear(k.fileobj, k.data, b, a)
            now, look = self.now(), self.look
            if look.answered:
                self.mark("first answer")
            if look.held:
                self.mark("our note kept")
            if not ready:
                walked = look.walk(now)
                few = [w for w in look.ways if len(w.told) < 4]
                if walked and few and now - asked_more > 1 and len(look.asked) < MAX_ASKED:
                    asked_more = now
                    look.more(now)
                if walked and (not few or now > 12) or now > 20:
                    ready = True
                    self.mark("nearest computers found")
                    if look.used:
                        return self.end("RESULT: not known. This text was used before. Make a new one.", 2)
                    if not self.leave(now):
                        return self.end("RESULT: not known. Too few of them answered: this network may block the lookup, "
                                        "or has no internet.", 2)
            elif not look.held and now - self.note_at > 3 or not self.pairs and now - self.note_at > 20:
                self.leave(now)
            if ready and not self.pairs:
                look.walk(now)  # where the first 20 seconds were too short to reach the nearest
            if ready and now - polled > (10 if self.pairs else 3) and not any(p.line for p in self.pairs):
                polled = now
                look.poll(now)
            if ready and look.found and look.found[0] > self.seq and not any(p.line for p in self.pairs):
                self.meet(now)
                if self.pairs and not last:
                    self.say(f"The other end's note came {now:.0f} s after the start.", flush=True)
                    last = True
            if self.pairs and all([self.step(p, now) for p in self.pairs]) and (
                    any(p.line for p in self.pairs) or now > self.note_at + 15):  # without a line, the other end must still read our note
                break
        return self.report()

    def leave(self, now):
        views = [w.view() for w in self.ways]
        if self.note_at is None:
            l = self.look
            self.say(f"{len(l.alive)} of {len(l.asked)} strangers' computers answered.")
            for w, v in zip(self.ways, views):
                if w.six:
                    self.say(f"- {w.name}: yes")
                elif not v:
                    self.say(f"- {w.name}: nobody said what they see. Blocked?")
                else:
                    self.say(f"- {w.name}: {len(w.told)} said what they see; one outside port kept: "
                             + ("yes" if v[2] else f"NO, {len({o[1] for o in w.told.values()})} seen, within {max(v[1]) - min(v[1])} of each other"), flush=True)
        if not any(v and not w.six for w, v in zip(self.ways, views)):
            return False
        # a way with nothing to say keeps its number, with an address nobody has
        self.note_at = now
        b = json.dumps([[v[0], v[1], v[2]] if v else ["", [], False] for v in views], separators=(",", ":")).encode()
        self.write(self.public + (seal(self.inner[self.role], b.ljust(448)) if self.their_public else b""))
        return True

    def write(self, what):
        self.wrote = max(self.wrote + 1, int(time.time()))
        self.look.leave(self.seed, seal(self.box, what.ljust(512, b"\0")), self.wrote)

    def report(self):
        l = self.look
        self.say("Times: " + ", ".join(f"{k} {v:.1f} s" for k, v in sorted(self.times.items(), key=lambda x: x[1])))
        for w in l.ways:
            if len(w.told) > 1 and not w.view()[2]:
                self.say(f"- {w.name}, {spread(l, w)}")
        self.say(f"Our own note is kept by {len(l.held)} of them. Asked in all: {len(l.asked)}, answered: {len(l.alive)}.")
        if not self.pairs:
            old = " A note of theirs was there, but too old: check both clocks." if l.found else ""
            return self.end(f"RESULT: not known. The other end was not found.{old} Start both within a minute, with a new text.", 2)
        best = None
        for p in self.pairs:
            who = p.way.name + (f" (their way {p.name[self.role == 'home'] + 1})" if len({q.name[self.role == 'home'] for q in self.pairs}) > 1 else "")
            how = [f"{len(p.many)} ports opened here"] * bool(p.many) + [f"{len(p.tried)} ports tried"] * bool(p.tried)
            how = ", ".join(how) or "no trick needed"
            if p.line and (p.kind == "open" and p.line[0] is p.way.sock or p.kind == "tries" and p.line[1][1] not in p.tried):
                how = "no trick needed: the router of the end that keeps its port lets in any port of an address it has sent to"
            if p.line:
                r = sorted(p.rtt)
                self.say(f"- {who}: LINE after {p.line[2] - p.start:.1f} s, {how}. Held {HOLD} s: {p.back10} of {p.sent10} came back"
                         + (f", {1000 * r[len(r) // 2]:.0f} ms there and back." if r else "."))
                best = min(best or p, p, key=lambda q: q.line[2])
            else:
                self.say(f"- {who}: " + {
                    "left": "not tried, only one address is searched",
                    "same": "not tried, both ends come out at the same address (one network, or one VPN)",
                    "both": f"no line, both ends change their port ({how})" if self.both else "not tried, both ends change their port",
                }.get(p.kind, "not needed" if any(q.line and q.kind == "plain" for q in self.pairs) else f"no line, {how}"))
        if best:
            return self.end(f"RESULT: yes. A direct line stood by {best.way.name}, {best.line[2]:.0f} s after the start.", 0)
        if all(p.kind == "same" for p in self.pairs):
            return self.end("RESULT: not known. Both ends are behind the same address: this was no try from away.", 2)
        if all(p.kind in ("same", "both") for p in self.pairs):
            return self.end("RESULT: no. Both ends give every connection a new port, so neither can find the other. "
                            "No direct line can be made between these two networks.", 1)
        return self.end("RESULT: no. No direct line came about between these two networks.", 1)

    def end(self, text, code):
        if self.wrote:
            self.write(b"")
        self.say(f"Sent {Count.out} packets, {Count.out_bytes // 1000} kB; got {Count.back}, {Count.back_bytes // 1000} kB. "
                 f"{len(self.look.asked)} strangers' computers saw this end's address.")
        self.say(text, flush=True)
        return code


def ports(say=print, wait=60, want=4):
    """one question only: is one outside port kept, and still after a minute? Around a VPN where there is one."""
    ways = [w for w in ways_out(say) if not w.six][-1:]
    look, t0, told, first, last = Look(ways, os.urandom(20), os.urandom(20), doors()), time.monotonic(), None, None, 0
    more = 0
    for w in ways:
        w.sock.settimeout(0.02)
    while ways and time.monotonic() - t0 < 25 + wait:
        now, w = time.monotonic() - t0, ways[0]
        try:
            b, a = w.sock.recvfrom(2048)
            Count.back, Count.back_bytes = Count.back + 1, Count.back_bytes + len(b)
            look.hear(w, b, a)
        except OSError:
            pass
        if told is None:
            walked = look.walk(now)
            if walked and len(w.told) < want and now > more:
                more = now + 0.5
                look.more(now)
            if walked and len(w.told) >= want or now > (20 if wait else 22):
                told, first, last, w.told = dict(w.told), w.view(), now, {}
                if len(told) < 2:
                    break
                say(f"{w.name}: {len(told)} said what they see; one outside port kept: {'yes' if first[2] else 'NO'}", flush=True)
                say(f"- {spread(look, type('', (), {'told': told}))}", flush=True)
                if not wait:
                    break
        elif last and now > last + wait:
            last = 0
            for a in told:
                look.get(a, look.mine, now)
        elif not last and len(w.told) == len(told):
            break
    if not told or len(told) < 2:
        say("RESULT: not known. Too few answered.")
        return 2
    again = w.view()
    if wait:
        say(f"after {wait} seconds {len(w.told)} of them answered again; the same address and port: "
            + ("not known" if not again else "yes" if first[2] and again[2] and (again[0], again[1][0]) == (first[0], first[1][0]) else "NO"))
    say(f"Sent {Count.out} packets, {Count.out_bytes // 1000} kB. {len(look.asked)} strangers' computers saw this address.")
    return 0


def watchdog(seconds):
    """ends the program from outside its own work, whatever that is stuck in; the second thread in case the print is stuck too"""
    def end(after, words):
        time.sleep(after)
        if words:
            print(words, flush=True)
        os._exit(2)
    threading.Thread(target=end, args=(seconds, "RESULT: not known. Stopped after 3 minutes."), daemon=True).start()
    threading.Thread(target=end, args=(seconds + 1, ""), daemon=True).start()


def clock(t):
    return time.strftime("%H:%M:%S", time.gmtime(t)) + " UTC"


def main(argv):
    if argv[1:2] == ["new"]:
        at = int(time.time()) + 60 * min(120, int(argv[2]) if argv[2:] and argv[2].isdecimal() else 0)
        b = os.urandom(16) + at.to_bytes(4, "big")
        print(base64.b32encode(b + hashlib.sha256(b).digest()[:2]).decode().strip("=").lower())
        print(f"Good for one run, started at both ends between {clock(at - 60)} and {clock(at + 180)}. Now: {clock(time.time())}.")
        return 0
    watchdog(STOP)
    if argv[1:] == ["ports"]:
        return ports()
    if argv[1:] == ["spread"]:
        return ports(wait=0, want=48)
    try:
        role, text = argv[1], argv[2]
        text = (sys.stdin.readline(200) if text == "-" else text).strip().upper()
        b = base64.b32decode(text + "=" * (-len(text) % 8))
        if role not in ("home", "away") or len(b) != 22 or hashlib.sha256(b[:20]).digest()[:2] != b[20:]:
            raise ValueError
    except (IndexError, ValueError):
        print("Use: python3 try3.py new, then python3 try3.py home - and python3 try3.py away -, with the whole text on standard input.")
        return 2
    at, now = int.from_bytes(b[16:20], "big"), time.time()
    if not -60 <= now - at <= 180:
        print(f"RESULT: not known. This text is good from {clock(at - 60)} to {clock(at + 180)} only, and here it is {clock(now)}.")
        return 2
    return Run(role, b[:20], both=argv[3:] == ["both"]).go()


def quiet(argv):
    """no fault may print a trace or its own words: they could hold an address or the text"""
    try:
        return main(argv)
    except KeyboardInterrupt:
        print("Stopped.")
    except BaseException as e:
        t = e.__traceback__
        while t.tb_next:
            t = t.tb_next
        print(f"RESULT: not known. The program stopped at a fault of its own ({type(e).__name__}, line {t.tb_lineno}).")
    return 2


if __name__ == "__main__":
    sys.exit(quiet(sys.argv))
