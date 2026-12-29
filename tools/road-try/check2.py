"""try2.py (or CHECK=try3.py) by itself: its keys against published examples and openssl, the text's rules, forced faults and hangs, and rubbish.
Sends nothing. Run: python3 check2.py
"""
import base64, contextlib, hashlib, importlib.util, io, os, random, socket, subprocess, sys, tempfile, time

sys.dont_write_bytecode = True
sp = importlib.util.spec_from_file_location("t", os.path.join(os.path.dirname(os.path.abspath(__file__)), os.environ.get("CHECK", "try2.py")))
t = importlib.util.module_from_spec(sp)
sp.loader.exec_module(t)
bad = 0


def ok(name, yes):
    global bad
    bad += not yes
    print("ok  " if yes else "FAIL", name)


def says(*argv):
    o = io.StringIO()
    with contextlib.redirect_stdout(o):
        t.main(["try2.py", *argv])
    return o.getvalue()


# --- keys: BEP 44, tests 1 and 2 (the key is given there as its two halves), RFC 7748 5.2, and openssl
key = bytes.fromhex("e06d3183d14159228433ed599221b80bd0a5ce8352e4bdf0262f76786ef1c74db7e7a9fea2c0eb269d61e3b38e450a22e754941ac78479d6c54e1faf6037881d")
a, prefix = int.from_bytes(key[:32], "little"), key[32:]
pub = t.point(a)
ok("BEP 44: public key and place", pub.hex() == "77ff84905a91936367c01360803104f92432fcd904a43511876df5cdf3e7e548"
   and hashlib.sha1(pub).hexdigest() == "4a533d47ec9c7d95b1ad75f576cffc641853b750")
ok("BEP 44: signature", t.sign(a, prefix, b"3:seqi1e1:v12:Hello World!").hex() ==
   "305ac8aeb6c9c151fa120f120ea2cfb923564e11552d06a5d856091e5e853cff1260d3f39e4999684aa92eb73ffd136e6f4f3ecbfda0ce53a1608ecd7ae21f01")
ok("BEP 44: signature with salt", t.sign(a, prefix, b"4:salt6:foobar3:seqi1e1:v12:Hello World!").hex() ==
   "6834284b6b24c3204eb2fea824d82f88883a3d95e8b4a21b8c0ded553d17d17ddf9a8a7104b1258f30bed3787e6cb896fca78c58f8e03b5f18f14951a87d9a08")
n = 0
with tempfile.TemporaryDirectory() as d:
    for i in range(20):
        seed, m = os.urandom(32), os.urandom(200)
        x, y = t.halves(seed)
        for name, b in (("k", bytes.fromhex("302a300506032b6570032100") + t.point(x)), ("s", t.sign(x, y, m)), ("m", m)):
            with open(f"{d}/{name}", "wb") as f:
                f.write(b)
        n += subprocess.run(["openssl", "pkeyutl", "-verify", "-pubin", "-keyform", "DER", "-inkey", f"{d}/k", "-rawin", "-in", f"{d}/m",
                             "-sigfile", f"{d}/s"], capture_output=True).returncode == 0
ok("20 random keys: openssl takes the signature", n == 20)


def num(h):
    return int.from_bytes(bytes.fromhex(h), "little")


ok("RFC 7748: X25519", t.x25519(num("a546e36bf0527c9d3b16154b82465edd62144c0ac1fc5a18506a2244ba449ac4"),
   num("e6db6867583030db3594c1a424b15f7c726624ec26b3353b10a903a6d0ab1c4c")) == num("c3da55379de9c6908e94ea4df28d084f32eccf03491c71f754b4075577a28552"))
a1, b1 = (int.from_bytes(os.urandom(32), "little") for _ in "ab")
ok("X25519: both ends get the same", t.x25519(a1, t.x25519(b1)) == t.x25519(b1, t.x25519(a1)))
k = os.urandom(32)
s = t.seal(k, b"x" * 512)
ok("seal: opens, any changed byte or other key refused", t.unseal(k, s) == b"x" * 512 and len(s) == 544 and
   not any(t.unseal(k, s[:i] + bytes([s[i] ^ 1]) + s[i + 1:]) for i in range(544)) and t.unseal(os.urandom(32), s) is None)


# --- the rules of the text, with a stand-in for the run itself so that nothing is sent
def text(late, secret=None):
    """a text whose agreed start was `late` seconds ago"""
    b = (secret or os.urandom(16)) + int(time.time() - late).to_bytes(4, "big")
    return base64.b32encode(b + hashlib.sha256(b).digest()[:2]).decode().strip("=").lower()


real, dog, runs = t.Run, t.watchdog, []


class Stand:
    def __init__(self, role, secret, both):
        runs.append(secret)

    def go(self):
        return 0


t.Run, t.watchdog = Stand, lambda s: None
new = says("new").split()[0]
says("home", new)
says("away", " " + new.upper() + "\n")
sys.stdin = io.StringIO(new + "\n")
says("away", "-")
sys.stdin = sys.__stdin__
ok("a new text runs, also in capitals, with a blank, and from standard input", len(runs) == 3 and len(set(runs)) == 1)
ok("more than 3 minutes after the agreed time: refused at both ends", all("is good from" in says(r, text(182)) for r in ("home", "away")) and len(runs) == 3)
ok("more than a minute before it: refused", "is good from" in says("home", text(-62)) and len(runs) == 3)
ok("a text made 15 minutes ahead: refused now", "is good from" in says("home", says("new", "15").split()[0]) and len(runs) == 3)
ok("a cut, changed or missing text, another role: refused", all("the whole text" in x for x in (
    says("home", new[:-1]), says("home", new[:5] + ("a" if new[5] != "a" else "b") + new[6:]), says("home"), says("both", new), says())) and len(runs) == 3)
says("home", text(0, b"s" * 16))
says("home", text(60, b"s" * 16))
ok("the time is part of the key: an old text with a new time leads elsewhere", runs[-1] != runs[-2])
t.Run, t.watchdog = real, dog


# --- forced faults and hangs, in a process of its own
def alone(what, code):
    """the program with something in it replaced: what it printed on either stream, and how long it took"""
    p = "import importlib.util,sys;s=importlib.util.spec_from_file_location('t',sys.argv[1]);t=importlib.util.module_from_spec(s);s.loader.exec_module(t)\n"
    t0 = time.monotonic()
    r = subprocess.run([sys.executable, "-B", "-I", "-c", p + code + "\nsys.exit(t.quiet(['try2.py', 'away', '-']))", t.__file__],
                       input=what + "\n", capture_output=True, text=True, timeout=60)
    return r.stdout + r.stderr, time.monotonic() - t0


x = text(0)
fault = "\ndef boom(*a, **k): raise RuntimeError('9.9.9.9 " + x + " ' + repr(a))\n"
for name, code in (("in the run", "t.Run.go = boom"), ("at its start", "t.ways_out = boom"), ("while the text is read", "t.base64.b32decode = boom"),
                   ("as an exit from inside", "def die(*a, **k): raise SystemExit('9.9.9.9')\nt.Run = die")):
    o, _ = alone(x, fault + code)
    ok(f"a fault forced {name}: no trace, no address, no text", "a fault of its own" in o and "9.9.9" not in o and x not in o.lower() and "Traceback" not in o)
for name, code in (("asleep", "t.Run = lambda *a, **k: t.time.sleep(50)"), ("busy", "def spin(*a, **k):\n    while True: pass\nt.Run = spin"),
                   ("in a name lookup that never ends", "t.ways_out = lambda *a: []\nt.socket.gethostbyname = lambda h: t.threading.Event().wait(50)")):
    o, took = alone(x, "t.STOP = 2\n" + code)
    ok(f"stuck {name}: the hard stop ends it", "Stopped after" in o and took < 6)

# --- no right to choose the card
if hasattr(socket, "SO_BINDTODEVICE"):
    class NoRight(socket.socket):
        def setsockopt(self, level, what, *more):
            if what == socket.SO_BINDTODEVICE:
                raise PermissionError
            super().setsockopt(level, what, *more)
    plain, card, out = socket.socket, t.real_card, []
    t.real_card, t.socket.socket = lambda: "lo", NoRight
    w = t.ways_out(out.append)
    t.socket.socket, t.real_card = plain, card
    ok("no right to go around a VPN: says so and goes on", len(out) == 1 and "doesn't allow it" in out[0] and not any(x.card for x in w))

# --- the notes, and rubbish: two ends whose sockets reach nobody and whose notes are handed over here
t.ways_out = lambda say=print: [t.Way("lab", False, None, "127.0.0.1")]
t.post = lambda *a: None
ends = {r: real(r, b"k" * 20, first=[], say=lambda *a, **k: None) for r in ("home", "away")}
home, away, notes = ends["home"], ends["away"], []
home.ways[0].told = {("9.9.9.9", i): ("9.9.9.8", 4000) for i in range(5)}
away.ways[0].told = {("9.9.9.9", i): ("9.9.9.7", 5000 + 1000 * i) for i in range(5)}
for q in (home, away):
    q.look.leave = lambda seed, note, seq, q=q: notes.append((q, seq, note))
    q.leave(0)
ok("the first notes hold a key and no address", all(t.unseal(q.box, v)[32:] == bytes(480) for q, _, v in notes))
home.look.found = notes[1][1:]
home.meet(0)
away.look.found = notes[-1][1:]
away.meet(0)
home.look.found = notes[-1][1:]
home.meet(0)
ok("then each has the other's ways out, and both see the many-ports case", [p.kind for p in home.pairs + away.pairs] == ["tries", "open"] and len(notes) == 4)
kept = [t.unseal(q.box, v) for q, _, v in notes]  # what the text alone opens, for whoever kept all four notes
guess = [t.unseal(k, b[32:]) for b in kept for q in (home, away) for k in (q.box, q.secret + bytes(12), q.seed, t.digest(q.secret, b"home"), t.digest(q.secret, b"away"))]
ok("text and all notes kept, the run over: keys come out, no address", all(kept) and not any(guess) and all(b"9.9.9" not in b for b in kept))
before, now = list(home.pairs), int(time.time())
for i, v in enumerate((t.seal(os.urandom(32), b"x" * 512), t.seal(home.their_box, bytes(512)), os.urandom(544))):
    home.look.found = now + 5 + i, v
    home.meet(0)
ok("a note sealed with another key, an empty one and rubbish change nothing", home.pairs == before)
ok("addresses that aren't on the internet are not sent to", t.sane(["9.9.9.7", [5], True]) and not any(t.sane(o) for o in (
    ["127.0.0.1", [5], True], ["192.168.1.1", [5], True], ["255.255.255.255", [5], True], ["224.0.0.1", [5], True], ["239.1.2.3", [5], True],
    ["10.0.0.1", [5], True], ["ff0e::1", [5], True], ["", [], False], ["9.9.9.7", [0], True], ["9.9.9.7", [70000], True], ["9.9.9.7", [], True])))
w = home.ways[0]
for i in range(20000):
    b = os.urandom(random.randrange(0, 60))
    if i % 3 == 1:
        b = b"A" + os.urandom(19)
    if i % 3 == 2:
        tid = os.urandom(4)
        home.look.sent[tid] = w, ("9.9.9.9", 1), random.choice((home.look.mine, home.look.theirs, None))
        b = bytearray(t.enc({b"t": tid, b"y": b"r", b"ip": os.urandom(6), b"r": {
            b"id": os.urandom(20), b"nodes": os.urandom(52), b"token": b"x", b"v": os.urandom(40), b"seq": random.choice((1, b"", -5))}}))
        for _ in range(random.randrange(3)):
            b[random.randrange(len(b))] = random.randrange(256)
        b = bytes(b)
    home.hear(w.sock, w, b, ("9.9.9.9", 1))
ok("20,000 pieces of rubbish: no fault, and nobody taken for the other end", home.pairs[0].heard is None and home.pairs[0].line is None)
print("FAILED" if bad else "all passed")
sys.exit(bool(bad))
