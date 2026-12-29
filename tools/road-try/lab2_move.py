#!/usr/bin/env python3
"""try3.py with a line that is held for long and comes back when the far end's address changes. For the sealed lab only.
Started by lab2.sh with TRY=this file; settings come from the environment:
  TRY2   the program it is built on          LONG   seconds the line is held
  KEEP   seconds between two words on a line  LOST   seconds without an answer that count as broken
  ALONE  seconds the last address is tried alone before the lookup      POLL  seconds between two questions of the home end
  EARLY  seconds taken off the 5 s that the far end waits before it opens its ports
  OPENS  1: the far end closes every line after 8 s, says nothing for 20 to 40 s and calls again with new ports, as an app that is opened
  NODES  computers asked in one question of the home end
The two ends agree while a line stands on the 8 computers they will meet at after it (here through a file, MEET, in the lab's own
/run). Without that they sometimes chose different ones, and the home end never found the note (29 Dec, 3 of 12 runs).
  PACE   packets a second in the search      OPEN   ports the far end opens
"""
import importlib.util, json, os, random, sys, time

E = os.environ
sys.dont_write_bytecode = True
sp = importlib.util.spec_from_file_location("t2", E["TRY2"])
t = importlib.util.module_from_spec(sp)
sp.loader.exec_module(t)
num = lambda k, d: float(E.get(k, d))
LONG, KEEP, LOST, ALONE, POLL, EARLY = (num(k, d) for k, d in
                                        (("LONG", 600), ("KEEP", 0.2), ("LOST", 2), ("ALONE", 1), ("POLL", 3), ("EARLY", 0)))
t.PACE, t.OPEN, t.HOLD = num("PACE", 50), int(num("OPEN", 256)), 3
OPENS, NODES = E.get("OPENS"), int(num("NODES", 3))
MEET = E.get("MEET", "/run/meet")
t.STOP = 172 + LONG + 60


class Long(t.Run):
    def count(self):
        c = t.Count
        return f"out {c.out} {c.out_bytes + 28 * c.out} in {c.back} {c.back_bytes + 28 * c.back}"  # with IP and UDP headers

    def tell(self, what, more=""):
        self.say(f"{what} {time.time():.2f} {self.count()} {more}", flush=True)

    def drop(self, socks, keep):
        for s in socks:
            if s is not keep:
                self.sel.unregister(s)
                s.close()

    def ask(self, now):
        look = self.look
        row = self.meetat
        for i in range(min(NODES, len(row))):
            look.get(row[(look.turn + i) % len(row)], look.theirs, now)
        look.turn += NODES

    def write(self, what):
        if not hasattr(self, "meetat") or self.role == "home":
            return super().write(what)
        self.wrote = max(self.wrote + 1, int(time.time()))  # here late() sends it, so that every computer gets the same one
        self.blob = t.seal(self.box, what.ljust(512, b"\0"))
        if not what:
            self.late()

    def late(self):
        """the same note, also to those that answered after it was left"""
        self.look.leave(self.seed, self.blob, self.wrote)
        self.look.token.clear()

    def agree(self, home):
        if home:
            near = self.look.near(self.look.theirs, 16)
            tell = [a for a in near if any(a in w.told for w in self.look.ways)][:4]  # few say what they see: 4 of the 8 do
            self.meetat = (tell + [a for a in near if a not in tell])[:8]
            open(MEET + ".new", "w").write(json.dumps(self.meetat))
            os.replace(MEET + ".new", MEET)
        else:
            self.meetat = [tuple(a) for a in json.load(open(MEET))]
            self.look.near = lambda place, n: [a for a in self.meetat if a in self.look.alive]

    def report(self):
        up = [p for p in self.pairs if p.line]
        if up:
            self.hold(min(up, key=lambda q: q.line[2]))
        return super().report()

    def listen(self):
        for k, _ in self.sel.select(0.01):
            for _ in range(64):
                try:
                    b, a = k.fileobj.recvfrom(2048)
                except BlockingIOError:
                    break
                except OSError:
                    continue
                self.hear(k.fileobj, k.data, b, a)
        return self.now()

    def hold(self, p):
        away, begin = self.role == "away", self.now()
        extra = [s for s, _ in p.many]
        self.drop(extra, p.line[0])
        extra = [s for s in extra if s is p.line[0]]
        p.many, self.pairs = [], [p]
        sock, a = p.line[:2]
        p.heard = sock, a, begin
        self.tell("HOLDING")
        if not away:
            self.agree(True)
        due, first, stood = begin, None, begin
        while True:
            now = self.listen()
            if now - begin > LONG:
                self.tell("DONE")
                return
            if away:
                if first is not None and p.heard[2] >= first:
                    first = None
                if now >= due:
                    self.hello(p, sock, a)
                    first = now if first is None else first
                    due = now + min(KEEP, 0.5) if now - first > 0.6 or KEEP < 0.5 else now + (0.7 if first == now else 0.5)
                if first is None and due - now < KEEP and KEEP >= 0.5:
                    due = p.heard[2] + KEEP
                lost = first is not None and now - first > LOST
            else:
                lost = now - p.heard[2] > KEEP + LOST + 0.2
            if away and OPENS and now - stood > 8 and now - begin < LONG - 60:
                self.tell("CLOSED")
                self.drop(extra, None)
                extra, quiet = [], now + 20 + 20 * random.random()
                while self.listen() < quiet:
                    pass
                w = p.way
                self.drop([w.sock], None)
                sock = w.sock = t.door(w.six, w.card, w.at)
                self.sel.register(sock, t.selectors.EVENT_READ, w)
                lost = True
            if lost:
                self.tell("BROKEN")
                p.line = p.heard = None
                got = self.again(p, sock, a, begin)
                if not got:
                    self.tell("DONE", "without a line")
                    return
                p, how = got
                olds = extra + [s for s, _ in p.many]
                sock, a = p.line[:2]
                self.drop([s for s in olds], sock)
                extra = [s for s in olds if s is sock]
                p.many, self.pairs = [], [p]
                now = self.now()
                p.heard, due, first, stood = (sock, a, now), now + KEEP, None, now
                self.tell("AGAIN", how)

    def again(self, p, sock, a, begin):
        away, since, look = self.role == "away", self.now(), self.look
        asked = left = None
        if away:
            self.agree(False)
        nexthello, polled, rounds = 0, -9, 0
        while True:
            now = self.listen()
            if now - begin > LONG:
                return None
            for q in self.pairs:
                if q.line:
                    how = "the last address" if q is p else f"the lookup, {len(q.many)} opened, {len(q.tried)} tried"
                    return q, how + f", round {rounds}"
            if now >= nexthello:
                nexthello = now + 0.25
                if away:
                    self.hello(self.pairs[0], sock, a)
                if p in self.pairs and p.heard and now - p.heard[2] < 1:
                    self.hello(p, *p.heard[:2])
            if not away:
                if now - polled > (POLL if self.pairs == [p] else 5):
                    polled = now
                    self.ask(now)
                if look.found and look.found[0] > self.seq:
                    was, self.pairs = self.pairs, [q for q in self.pairs if q is not p]
                    self.meet(now)
                    self.pairs = self.pairs or was
                    rounds += 1
                    self.tell("HEARD")
                if self.pairs != [p]:
                    [self.step(q, now) for q in self.pairs]
                continue
            w = p.way
            if left is None:
                if now - since > ALONE and (asked is None or now - asked > 2 and len(w.told) < 2):
                    asked, w.told = now, {}
                    look.token.clear()
                    for x in self.meetat:
                        look.get(x, look.mine, now)
                if asked is not None and len(w.told) >= 2 and (len(look.token) >= 6 or now - asked > 1):
                    left, rounds = now, rounds + 1
                    look.held.clear()
                    self.leave(now)
                    self.late()
                    self.tell("NOTE")
                    left = self.now()  # signing took a moment
                    q = t.Pair(p.name, w, (a[0], [a[1]], True), now)
                    q.start = now - EARLY
                    self.pairs = [q]
            else:
                if look.token and now - left > 0.7:
                    self.late()
                none = not look.held and now - left > 3
                if (self.step(self.pairs[0], now) or none) and not self.pairs[0].line:  # nobody keeps it, or the search is over: once more
                    self.drop([s for s, _ in self.pairs[0].many], sock)
                    self.pairs[0].many, asked, left = [], None, None


t.Run = Long
if __name__ == "__main__":
    sys.exit(t.main(sys.argv) if E.get("TRACE") else t.quiet(sys.argv))
