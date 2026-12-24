#!/usr/bin/env python3
"""Link tool for a TX sitting: set the power step, read state or settings, or key by the link's PTT.
Usage: LINK_PORT=<the radio's USB serial port> link.py step N | ptt SECONDS STEP | state | menu TEXT
       | get ITEM | setstep ITEM STEPS | set ITEM VALUE
The link's PTT drops on the radio within 1 s if the repeats stop (PTT_TIMEOUT_MS), so a crash here unkeys.
PTT is capped at 50 s. Every exit sends PTT off and BYE.
ptt keys only when the radio's STATE, read just before, gives a step in use no higher than STEP (an image with the
tuner floor drives a low step at the floor while its Low power row is off), and its Power in watts row is at
steps (in watts, STATE still gives a step the drive doesn't follow). While keyed, a step in use over STEP,
forward watts over what STEP may show (steplimit.py), or no METERS for 1 s ends the hold at once.
Every PTT_STATE the radio sends is printed as it comes, with its time and reason, from the first byte on.
A PTT_STATE off during the hold (a refusal or a trip) ends the hold at once.
Exit: 0 done; 3 the radio reported PTT off during the hold, or in the closing drain for a reason other than
as asked or the link closed; 4 no PTT_STATE answered the PTT request;
5 the port closed; 7 not keyed: the step in use over STEP or not read, Power in watts on or not read, or no METERS;
8 the hold ended for the step in use or the forward watts; 6 stopped by SIGTERM or SIGHUP (PTT off sent as on every exit);
anything else a usage error or no HELLO_ACK."""
import contextlib
import os
import select
import signal
import sys
import termios
import time
import tty
from collections import deque

sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "..", "pmr171"))
from pmr171 import oproto as o  # noqa: E402
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import steplimit  # noqa: E402
sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), ".."))
import testguard  # noqa: E402

PTT_CAP = 50.0
EXIT_PTT_OFF, EXIT_NO_REPLY, EXIT_CLOSED, EXIT_SIGNAL = 3, 4, 5, 6
EXIT_REFUSED, EXIT_OVER = 7, 8
PWR_WATTS = 0x4000 + 989    # Power in watts, in 0.1 W, 0 at steps: a row's item id is 0x4000 + its store id
METERS_RATE, METERS_GAP_S = 10, 1.0      # METERS a second asked for; none for this long while keyed ends the hold
# PTT_STATE reasons, docs/protocol.md §5; txcheck is firmware/txrefuse's code (0 none)
PTT_REASONS = {0: "as asked", 1: "refused by the TX check", 2: "listen-only", 3: "the keep-alive lapsed",
               4: "another source is keying", 5: "the link closed", 6: "the operator unkeyed"}


def utc():
    t = time.time()
    return time.strftime("%H:%M:%S", time.gmtime(t)) + ".%03d" % (int(t * 1000) % 1000)


class PortClosed(Exception):
    pass


class LinkError(Exception):
    """The radio gave no answer, or an ERROR."""


class Link:
    def __init__(self, fd):
        self.fd, self.dec, self.seq = fd, o.Decoder(), 0
        self.queue = deque()          # decoded, not yet taken by recv: nothing after a match is lost
        self.t_ptt = None             # monotonic time of the PTT request, once made
        self.ptt = []                 # every PTT_STATE: (seconds since the request, fields)

    def send(self, t, fields=None):
        self.seq = (self.seq + 1) & 0xFF
        os.write(self.fd, o.encode(t, self.seq, fields))

    def _note(self, m):
        if m[0] == o.T.ERROR:
            print("ERROR from radio:", o.decode_payload(o.T.ERROR, m[2]), flush=True)
        elif m[0] == o.T.PTT_STATE:
            ps = o.decode_payload(o.T.PTT_STATE, m[2])
            dt = time.monotonic() - self.t_ptt if self.t_ptt is not None else None
            self.ptt.append((dt, ps))
            print("PTT_STATE %s reason %d (%s) txcheck %d at %s, %s UTC" % (
                "on" if ps.get("on") else "off", ps.get("reason", -1), PTT_REASONS.get(ps.get("reason"), "unknown"),
                ps.get("txcheck", -1), "+%.3f s" % dt if dt is not None else "no PTT request yet", utc()),
                flush=True)

    def _pump(self, wait):
        r, _, _ = select.select([self.fd], [], [], wait)
        if not r:
            return
        try:
            data = os.read(self.fd, 4096)
        except OSError as e:
            raise PortClosed(str(e))
        if not data:
            raise PortClosed("end of file")
        for m in self.dec.feed(data, int(time.monotonic() * 1000)):
            self._note(m)
            self.queue.append(m)

    def recv(self, want, timeout=2.0):
        end, seen = time.monotonic() + timeout, []
        while True:
            while self.queue:
                m = self.queue.popleft()
                seen.append(m)
                if m[0] in want:
                    return m, seen
            left = end - time.monotonic()
            if left <= 0:
                return None, seen
            self._pump(min(left, 0.05))

    def state(self):
        self.send(o.T.STATE_GET) if hasattr(o.T, "STATE_GET") else None
        m, _ = self.recv({o.T.STATE}, 2.0)
        return o.decode_payload(o.T.STATE, m[2]) if m else None

    def setting(self, item, value=None):
        """The value the radio answers to SET_GET, or to SET_VALUE with a value; None when it has no such item."""
        t = o.T.SET_GET if value is None else o.T.SET_VALUE
        self.send(t, {"item": item} if value is None else {"item": item, "value": value})
        end = time.monotonic() + 2.0
        while True:
            m, _ = self.recv({o.T.SETTING, o.T.ERROR}, max(end - time.monotonic(), 0.0))
            if not m:
                raise LinkError("no answer to %s for item 0x%04x" % (t.name, item))
            f = o.decode_payload(m[0], m[2])
            if m[0] == o.T.SETTING and f["item"] == item:
                return f["value"]
            if m[0] == o.T.ERROR and f["about_type"] == t:
                if f["code"] == 3 and value is None:
                    return None
                raise LinkError("ERROR code %d detail %d to %s for item 0x%04x" % (f["code"], f["detail"], t.name, item))

    def watts_why(self):
        """Why the radio may not drive at its power step (Power in watts on, or not read), or None."""
        try:
            v = self.setting(PWR_WATTS)
        except LinkError as e:
            return "Power in watts could not be read (%s)" % e
        return "Power in watts is %.1f W, not at steps: the step doesn't set the drive" % (v / 10.0) if v else None

    def ptt_at(self, secs, step):
        """Hold PTT for secs at a step in use no higher than step, its forward watts watched. Returns the exit code."""
        self.send(o.T.SUBSCRIBE, {"stream": o.Stream.METERS, "rate": METERS_RATE, "points": 0})
        self.send(o.T.SUBSCRIBE, {"stream": o.Stream.STATE, "rate": METERS_RATE, "points": 0})
        m, _ = self.recv({o.T.METERS}, 2.0)
        s = self.state() if m else None
        used = (s or {}).get("power_step")
        why = None
        if not m:
            why = "the radio sent no METERS, so its forward power can't be watched"
        elif not used:
            why = "the step in use could not be read (STATE's power_step: %s)" % used
        elif used > step:
            why = "the step in use is %d, over the %d asked (is the Low power row off?)" % (used, step)
        else:
            try:
                steplimit.limits(s["tx_hz"], step)
                why = self.watts_why()
            except ValueError as e:
                why = str(e)
        if why:
            print("not keyed: %s" % why, flush=True)
            return EXIT_REFUSED
        print("step in use %d, asked %d, at %d Hz" % (used, step, s["tx_hz"]), flush=True)
        return self.hold(secs, s["tx_hz"], step)

    def hold(self, secs, hz, step):
        """Repeat PTT on every PTT_REPEAT_MS for secs; stop at once on a PTT_STATE off, a step in use over step, or
        more forward power than step may show. Returns the exit code."""
        secs = min(secs, PTT_CAP)
        t0 = self.t_ptt = time.monotonic()
        print("PTT on %.1f s at %s UTC" % (secs, utc()), flush=True)
        keyed_at, t_meters = None, t0
        while time.monotonic() - t0 < secs:
            self.send(o.T.PTT, {"on": 1})
            sent = time.monotonic()
            while True:
                left = o.PTT_REPEAT_MS / 1000.0 - (time.monotonic() - sent)
                m, _ = self.recv({o.T.PTT_STATE, o.T.METERS, o.T.STATE}, max(left, 0.0))
                why = None
                if m and m[0] == o.T.METERS:
                    t_meters = time.monotonic()
                    why = steplimit.over(hz, step, shown_w=o.decode_payload(o.T.METERS, m[2])["fwd_dw"] / 10.0)
                elif m and m[0] == o.T.STATE:
                    used = o.decode_payload(o.T.STATE, m[2]).get("power_step")
                    if not used or used > step:
                        why = "the step in use is %s, not %d or lower" % (used, step)
                if why is None and time.monotonic() - t_meters > METERS_GAP_S:
                    why = "no METERS for %.1f s: the forward power is not known" % METERS_GAP_S
                if why:
                    print("hold ended at %.3f s: %s" % (time.monotonic() - t0, why), flush=True)
                    return EXIT_OVER
                if not m:
                    break
                if m[0] != o.T.PTT_STATE:
                    continue
                ps = o.decode_payload(o.T.PTT_STATE, m[2])
                if ps.get("on"):
                    keyed_at = keyed_at if keyed_at is not None else time.monotonic() - t0
                    continue
                print("radio reports PTT off: reason %d (%s) txcheck %d at %.3f s: hold ended%s" % (
                    ps.get("reason", -1), PTT_REASONS.get(ps.get("reason"), "unknown"), ps.get("txcheck", -1),
                    time.monotonic() - t0, "" if keyed_at is not None else ", no key-up"), flush=True)
                return EXIT_PTT_OFF   # the radio dropped or refused PTT: stop asking, so its hold isn't fought
        if not self.ptt:
            print("no PTT_STATE answered the PTT request in %.1f s: no key-up reported" % (time.monotonic() - t0),
                  flush=True)
            return EXIT_NO_REPLY
        print("PTT off after %.1f s (keyed at %.3f s)" % (time.monotonic() - t0, keyed_at), flush=True)
        return 0

    def drain(self, secs):
        try:
            self.recv(set(), secs)
        except PortClosed:
            pass


def hello(link):
    """HELLO; the HELLO_ACK's fields, or None."""
    link.send(o.T.HELLO, {"major": 1, "minor": 6, "max_payload": 1024, "name": "coordinator"})
    m, _ = link.recv({o.T.HELLO_ACK}, 3.0)
    return o.decode_payload(o.T.HELLO_ACK, m[2]) if m else None


@contextlib.contextmanager
def session(port, control=True):
    """A short link session for another tool; never PTT. It ends with BYE and the port as found."""
    fd = os.open(port, os.O_RDWR | os.O_NOCTTY)
    old = None
    try:
        old = termios.tcgetattr(fd)
        tty.setraw(fd)
        link = Link(fd)
        if hello(link) is None:
            raise LinkError("no HELLO_ACK")
        if control:
            link.send(o.T.CONTROL, {"want": 1})
            link.recv(set(), 0.5)
        try:
            yield link
        finally:
            with contextlib.suppress(OSError):
                link.send(o.T.BYE)
                link.drain(0.1)
    finally:
        if old is not None:
            with contextlib.suppress(OSError, termios.error):
                termios.tcsetattr(fd, termios.TCSANOW, old)
        os.close(fd)


def main(link, argv):
    cmd = argv[1]
    if cmd == "ptt" and len(argv) != 4:
        sys.exit("link.py ptt SECONDS STEP: the step is the most this key-up may use; nothing keyed")
    ack = hello(link)
    if not ack:
        sys.exit("no HELLO_ACK")
    print("hello ack: model %s variant %s access %s" % (ack.get("model"), ack.get("variant"), ack.get("access")))
    link.send(o.T.CONTROL, {"want": 1})
    link.recv(set(), 0.5)
    if cmd == "step":
        n = int(argv[2])
        assert 1 <= n <= 25
        link.send(o.T.STATE_SET, {"power_step": n})
        link.recv(set(), 0.8)
        print("state:", link.state())
    elif cmd == "menu":
        pat = argv[2].lower()
        first, pages = 0, 0
        while pages < 100:
            pages += 1
            link.send(o.T.MENU_READ, {"first": first, "count": 2000})
            n_items, nxt = 0, None
            end = time.monotonic() + 10
            while time.monotonic() < end:
                m, seen = link.recv({o.T.MENU_END}, 1.0)
                for t, _, p in seen:
                    if t == o.T.MENU_ITEM:
                        n_items += 1
                        it = o.decode_payload(o.T.MENU_ITEM, p)
                        if pat in str(it.get("label", "")).lower():
                            print("item", it)
                if m:
                    nxt = o.decode_payload(o.T.MENU_END, m[2])["next"]
                    break
            if nxt is None or n_items == 0 or nxt <= first:
                break
            first = nxt
    elif cmd == "get":
        link.send(o.T.SET_GET, {"item": int(argv[2])})
        m, _ = link.recv({o.T.SETTING}, 2.0)
        print("setting:", o.decode_payload(o.T.SETTING, m[2]) if m else None)
    elif cmd == "setstep":
        link.send(o.T.SET_STEP, {"item": int(argv[2]), "steps": int(argv[3])})
        m, _ = link.recv({o.T.SETTING}, 2.0)
        print("setting:", o.decode_payload(o.T.SETTING, m[2]) if m else None)
    elif cmd == "set":
        link.send(o.T.SET_VALUE, {"item": int(argv[2]), "value": int(argv[3])})
        m, _ = link.recv({o.T.SETTING}, 2.0)
        print("setting:", o.decode_payload(o.T.SETTING, m[2]) if m else None)
    elif cmd == "state":
        print("state:", link.state())
    elif cmd == "ptt":
        return link.ptt_at(float(argv[2]), int(argv[3]))
    return 0


def _stopped(signum, frame):
    raise SystemExit(EXIT_SIGNAL)   # through run's finally: PTT off and BYE are sent


def run(argv):
    port = os.environ.get("LINK_PORT")
    if not port or len(argv) < 2:
        sys.exit(__doc__)
    try:
        port = testguard.port(port)
    except testguard.Refused as e:
        sys.exit("refused: %s" % e)
    fd = os.open(port, os.O_RDWR | os.O_NOCTTY)
    old = termios.tcgetattr(fd)
    tty.setraw(fd)
    link, code = Link(fd), 0
    for sig in (signal.SIGTERM, signal.SIGHUP):
        signal.signal(sig, _stopped)
    try:
        code = main(link, argv)
    except PortClosed as e:
        print("port closed: %s" % e, flush=True)
        code = EXIT_CLOSED
    finally:
        try:
            n = len(link.ptt)
            link.send(o.T.PTT, {"on": 0})
            link.send(o.T.BYE)
            link.drain(0.2)       # the radio's answer to the PTT off is printed too
            # an off for any reason but our PTT off (0) or our BYE (5) in the drain: the hold didn't end clean
            late = [ps for _, ps in link.ptt[n:] if not ps.get("on") and ps.get("reason") not in (0, 5)]
            if late and code == 0:
                ps = late[0]
                print("radio reports PTT off: reason %d (%s) txcheck %d in the closing drain: not a clean end" % (
                    ps.get("reason", -1), PTT_REASONS.get(ps.get("reason"), "unknown"), ps.get("txcheck", -1)),
                    flush=True)
                code = EXIT_PTT_OFF
        except OSError:
            pass
        finally:
            termios.tcsetattr(fd, termios.TCSANOW, old)
            os.close(fd)
    return code


if __name__ == "__main__":
    sys.exit(run(sys.argv))
