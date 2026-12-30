#!/usr/bin/env python3
"""The radio's USB port shared: a program that holds the link, and reads of the radio's memory beside it, as the ST-Link
gave them. A development image alone answers such reads (PEEK, docs/protocol.md; PMR171_DEV_PEEK=1).

NOTHING IS KEYED THROUGH IT. It passes a program's reads, receive settings and stops, and every PTT off at once; a PTT on, a
text or picture to send, a tune, a key press and any message not on its list go no further (the program gets ERROR 4).
It has met no real radio with a key-up on, so it isn't trusted with one. A decoder it lets on can still answer by itself
where the radio is set to (JS8's automatic replies), and so can VOX: TX lock stays on while it runs.

usbshare.py run [--port /dev/ttyACM0] -- CMD ARGS...
  CMD runs with PORT and OPENPMR_PORT set to a pseudo-terminal that stands for the radio's port, OPENPMR_SHARE to the
  socket the readers use, and tools/swd/usb-bin first on its PATH: the openocd there answers mdw and mdb through the
  socket and refuses everything else, so a script written for the probe's reads needs no change. run.py's --usb rows use
  the socket too. Ends with CMD, with its exit code; 4 when the radio's port is lost: then every process CMD started
  that is still there is ended too (its process group, and any other that carries this run's OPENPMR_SHARE).

What it passes goes to the radio whole and unchanged, and so does what the radio sends back, but for the answers to the
readers. The readers' asks go in between two whole frames, one at a time. A program that closes its port closes the
radio's too (it is opened again at once), so an unkey on a closed port happens as without the share. The readers can
only read: DIAG_GET, PEEK and SCREEN_GET, by usbctl.py's own allowlist. What a program doesn't read is kept for it up to
KEEP bytes, then the oldest frames go, and it says so: no write toward the radio waits for a reader.

A program that takes the port for itself alone (TIOCEXCL) must let go of that (TIOCNXCL) before it closes, or the next finds it busy.

A port in CAT use is not shared. A reader's HELLO claims the radio's port: until it closes, or 5 s pass with no packet at
all, the radio takes every CAT packet for the link's and drops it, a PTT off too, and the end of those 5 s unkeys no CAT
key-up (docs/reports/stlink-free.md). So bytes that aren't link frames go no further, but for a CAT PTT off, and the
readers are refused until the program closes its port.
"""
import argparse
import collections
import errno
import json
import os
import pty
import select
import signal
import socket
import struct
import subprocess
import sys
import tempfile
import time
import tty

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import usbpeek as P  # noqa: E402

U = P.usbctl()
rx, T = U.rx, U.T
SYNC, CAT = rx.SYNC, U.CAT_SYNC
REPLY = {T.HELLO: T.HELLO_ACK, P.DIAG_GET: P.DIAG, P.PEEK: P.PEEK_DATA, U.SCREEN_GET: 0xD6}
QUIET = 0.02            # a byte that may start a frame waits this long for the next one
STALE = 0.5             # a frame's start that never ends is no frame (the decoder's own IDLE_MS)
OWN = 3.0               # our own session is said again after this long: the radio closes one silent for 5 s
WAIT = 5.0
KEEP = 65536            # bytes kept for a program that doesn't read: about 2 s of a busy radio's pushes
LISTEN_ONLY = 4         # ERROR's code for what isn't passed (docs/protocol.md)
END = 10.0              # what CMD started has this long to end by itself after SIGTERM

CAT_USE = ("the program at the port sends CAT or other bytes that aren't link frames: a port in CAT use isn't shared, as a reader's "
           "session would make the radio drop its CAT, a PTT off too. Run it on the radio's own port, with no reader")

# What a program may send: usbctl's own list with no --tx (link_guard), but of its settings the receive rows alone, TX lock
# on, and VOX, the APRS beacon and the KISS TNC off; and beside it these streams, decoders and rows, and every stop.
PASS = {T.SUBSCRIBE, T.FT8_CTL, T.FT8_CLOCK, T.JS8_CTL}
ROWS = {0x1000 + 49, 0x1000 + 59, U.ITEM + 404, U.ITEM + 667} | {U.ITEM + r for r in U.RX_ITEMS.values()}
#       the decoder, the RF gain, the CW decoder, the Olivia pair
TX_LOCK = U.ITEM + U.TX_ITEMS["tx_lock"]
SAFE = {(TX_LOCK, 1), (U.ITEM + 506, 0), (U.ITEM + 544, 0), (U.ITEM + 548, 0)}
STOPS = {T.PTT, T.FT8_SEND, T.JS8_SEND, 0xB1, 0xD7, 0xD8, 0xDA, 0xDD}   # first byte 0: off or stop (0xB1 SSTV_SEND, 0xD7
#                                                             TUNER_CTL, 0xD8 SCAN_CTL, 0xDA WSPR_CTL, 0xDD SWEEP)


def passes(t, p, data):
    """Whether a program's link frame goes on to the radio: nothing that asks for a key-up does, every stop does."""
    if t in PASS or t in STOPS and p[:1] == b"\0" or t == T.TEXT_SEND and len(p) == 2 and p[1] == 2 \
            or t == T.JS8_SEND and p[:3] == b"\4\0\0":                       # the automatic replies off
        return True
    if t == T.SET_VALUE:
        row, v = struct.unpack("<Hi", p) if len(p) == 6 else (0, 0)
        return row in ROWS or (row, v) in SAFE
    try:
        U.link_guard(data, False)
    except U.Refused:
        return False
    return True


def cat_offs(raw):
    """The PTT offs in bytes that aren't link frames: the stock CAT's 0x07 1 frames, and the FT-817 set's 88 commands."""
    out, rest, i = b"", b"", 0
    while i < len(raw):
        n = 5 + raw[i + 4] if raw[i:i + 4] == CAT and len(raw) > i + 4 else 0
        if n and i + n <= len(raw):
            if raw[i + 5:i + 7] == b"\x07\x01":
                out += raw[i:i + n]
            i += n
        else:
            rest += raw[i:i + 1]
            i += 1
    if len(rest) % 5 == 0:
        out += b"".join(rest[k:k + 5] for k in range(0, len(rest), 5) if rest[k + 4] == 0x88)
    return out


def say(text):
    print("usbshare: " + text, file=sys.stderr, flush=True)


class Lost(Exception):
    """The radio's port is gone."""


class Splitter:
    """A stream cut into whole link frames and the rest, nothing changed: [(bytes, (type, seq, payload) or None)]."""

    def __init__(self):
        self.buf, self.at = bytearray(), 0.0

    def feed(self, data, now):
        if data:
            self.buf += data
            self.at = now
        out, raw = [], bytearray()

        def cut(n, frame=None):
            nonlocal raw
            if frame is None:
                raw += self.buf[:n]
            else:
                if raw:
                    out.append((bytes(raw), None))
                    raw = bytearray()
                out.append((bytes(self.buf[:n]), frame))
            del self.buf[:n]
        b = self.buf
        while b:
            if b[:4] == CAT and (len(b) < 5 or len(b) < 5 + b[4]):
                break
            if b[:4] == CAT:
                cut(5 + b[4])
                continue
            if b[0] not in (SYNC[0], CAT[0]) or b[0] == SYNC[0] and len(b) > 1 and b[1] != SYNC[1] \
                    or b[0] == CAT[0] and not CAT.startswith(bytes(b[:4])):
                cut(1)
                continue
            if b[0] == CAT[0] or len(b) < 4:
                break
            n = b[2] | b[3] << 8
            if n > 1024:
                cut(1)
                continue
            if len(b) < n + 8:
                break
            got = rx.Decoder().feed(bytes(b[:n + 8]), 0)
            if len(got) == 1 and len(got[0][2]) == n:
                cut(n + 8, got[0])
            else:
                cut(1)
        if b and now - self.at >= (QUIET if len(b) < 2 else STALE):
            cut(len(b))
        if raw:
            out.append((bytes(raw), None))
        return out


class Share:
    def __init__(self, path, folder, opener=None):
        self.path, self.opener = path, opener or U.RadioPort
        self.master, slave = pty.openpty()
        tty.setraw(slave)
        self.tty = os.ttyname(slave)
        os.close(slave)
        os.set_blocking(self.master, False)
        self.sock = os.path.join(folder, "share.sock")
        self.srv = socket.socket(socket.AF_UNIX, socket.SOCK_STREAM)
        self.srv.bind(self.sock)
        self.srv.listen(8)
        self.conns = {}                        # a reader's socket: what it has sent so far
        self.radio, self.open, self.seq, self.want, self.got = None, False, 0, None, None
        self.out, self.kept, self.cut, self.lost, self.told = collections.deque(), 0, False, 0, set()
        self.connect()

    # --- the radio's port and the program's
    def connect(self):
        if self.radio:
            self.radio.close()
        self.radio = None
        end = time.monotonic() + WAIT
        while self.radio is None:
            try:
                self.radio = self.opener(self.path)
                if hasattr(self.radio, "excl"):
                    self.radio.excl()
            except OSError as e:
                if time.monotonic() > end:
                    raise Lost("%s can't be opened: %s" % (self.path, e))
                time.sleep(0.1)
        self.down, self.up = Splitter(), Splitter()      # from the program, from the radio
        self.own_at, self.cat = 0.0, False
        self.out.clear()
        self.kept, self.cut, self.lost = 0, False, 0
        self.ack = self.own = None                       # the program's HELLO_ACK with its own most, and ours
        self.most = 1024

    def to_radio(self, data):
        try:
            self.radio.write(data)
        except (OSError, U.LinkLost) as e:
            raise Lost("the radio's port: %s" % e)

    def from_program(self, now):
        try:
            data = os.read(self.master, 4096)
        except BlockingIOError:
            self.open, data = True, b""
        except OSError as e:
            if e.errno != errno.EIO:
                raise
            if self.open:                                # closed: the radio sees it closed too
                self.open = False
                self.connect()
            return
        if data:
            self.open = True
        for b, f in self.down.feed(data, now):
            if f is None:
                self.not_link(b)
            elif passes(f[0], f[2], b):
                self.to_radio(b)
                if f[0] == T.HELLO:
                    self.ack = self.own = None
                    self.most = struct.unpack_from("<H", f[2], 2)[0] if len(f[2]) >= 4 else 1024
                elif f[0] == T.BYE:
                    self.ack = None
            else:
                self.to_program(rx.frame(T.ERROR, 0, bytes((LISTEN_ONLY, f[0], f[1], 0))))
                if f[0] not in self.told:
                    self.told.add(f[0])
                    say("message 0x%02X not passed: nothing that keys, and nothing off the list, goes through the share" % f[0])

    def not_link(self, b):
        """CAT, KISS, text or a torn frame from the program: only a PTT off goes on, once a session of ours is out of its way."""
        off = cat_offs(b)
        if not self.ack and (self.own or self.want):
            self.to_radio(rx.frame(T.BYE, 0, b""))       # what follows a BYE goes to the CAT again (firmware/oproto/usbq.h)
        self.own = None
        if off:
            self.to_radio(off)
        if not self.cat:
            say(CAT_USE)
        self.cat = True

    def to_program(self, b):
        """Kept until the program reads it, KEEP bytes at most, then the oldest whole frames go. Never waits."""
        if not self.open:
            return
        self.out.append(b)
        self.kept += len(b)
        self.flush()
        while self.kept > KEEP and len(self.out) > 1 + self.cut:
            k = int(self.cut)                            # a frame the port has begun to take goes out whole
            n = len(self.out[k])
            del self.out[k]
            self.kept -= n
            if not self.lost:
                say("the program at the port doesn't read: the oldest of what the radio sends it is dropped")
            self.lost += n

    def flush(self):
        while self.out:
            b = self.out[0]
            try:
                n = os.write(self.master, b)
            except OSError:                              # full (it goes on at the next pass), or closed
                return
            self.kept -= n
            self.cut = n < len(b)
            if self.cut:
                self.out[0] = b[n:]
                return
            self.out.popleft()
        if self.lost:
            say("the program at the port reads again: %d bytes were dropped" % self.lost)
            self.lost = 0

    def ours(self, f):
        """Whether a frame of the radio answers the reader's ask under way."""
        if not self.want:
            return False
        t, seq, p = self.want
        if f[0] == T.ERROR and len(f[2]) >= 4 and f[2][1] == t and f[2][2] == seq:
            self.got = {"err": [f[2][0], f[2][3]]}
        elif f[0] == REPLY[t] and f[1] == seq and f[2][:len(p) if t != P.PEEK and t != T.HELLO else 6 * (t == P.PEEK)] == (
                b"" if t == T.HELLO else p[:6] if t == P.PEEK else p):
            self.got = {"p": f[2].hex()}
        else:
            return False
        self.want = None
        return True

    def step(self, timeout):
        """What came from either side passed on. The program's port is looked at here too when it is closed: no select then."""
        ready = [c for c, q in self.conns.items() if b"\n" in q]           # asks to answer: one a reader and pass
        fds = [self.radio.fd, self.srv, *(c for c in self.conns if c not in ready)] + ([self.master] if self.open else [])
        timeout = min(timeout, 0.005) if self.out else timeout
        r = select.select(fds, [], [], timeout if self.open else min(timeout, 0.02))[0]
        now = time.monotonic()
        data = b""
        if self.radio.fd in r:
            try:
                data = self.radio.read(0)
            except (OSError, U.LinkLost) as e:
                raise Lost("the radio's port: %s" % e)
        for b, f in self.up.feed(data, now):
            if f and self.ours(f):
                continue
            if f and f[0] == T.PING and self.own:
                self.to_radio(rx.frame(T.PONG, f[1], f[2][:4]))
                continue
            if f and f[0] == T.HELLO_ACK and self.cat:   # to an ask of ours that the CAT cut off
                continue
            if f and f[0] == T.HELLO_ACK:
                self.ack = f[2]
            self.to_program(b)
        self.from_program(now)
        self.flush()
        return r + ready

    # --- the readers
    def ask(self, t, p):
        end = time.monotonic() + WAIT
        while self.down.buf:                             # between two whole frames of the program's
            if time.monotonic() > end:
                return {"lost": "the program at the port stopped inside a frame"}
            self.step(QUIET)
        if self.cat:
            return {"lost": CAT_USE}
        self.seq = (self.seq + 1) & 0xFF
        data = rx.frame(t, self.seq, p)
        if t != T.HELLO:
            U.link_guard(data, False)
        self.want, self.got = (t, self.seq, p), None
        self.to_radio(data)
        while self.got is None and not self.cat and time.monotonic() < end:
            self.step(0.05)
        self.want, got = None, self.got
        if self.cat:
            return {"lost": CAT_USE}
        return got or {"lost": "no answer to 0x%02X in %.0f s" % (t, WAIT)}

    def session(self, again=False):
        """The HELLO_ACK in force, its largest payload no more than the program's own: the program's session, or one of ours."""
        if self.ack and not again:
            ack, most = self.ack, self.most
        else:
            if again or not self.own or time.monotonic() - self.own_at > OWN:
                self.ack, self.own = None, None
                a = self.ask(T.HELLO, struct.pack("<BBHB", 1, 6, 1024, 8) + b"usbshare")
                if "p" not in a:
                    return a
                self.own = bytes.fromhex(a["p"])
            ack, most, self.own_at = self.own, 1024, time.monotonic()
        return {"p": (ack[:2] + struct.pack("<H", min(most, struct.unpack_from("<H", ack, 2)[0])) + ack[4:]).hex()}

    def answer(self, line):
        try:
            q = json.loads(line)
            t, p = int(q["t"]), bytes.fromhex(q["p"])
        except (ValueError, KeyError, TypeError):
            return {"lost": "not an ask"}
        if t not in REPLY:
            return {"lost": "0x%02X isn't a read" % t}
        if self.cat:
            return {"lost": CAT_USE}
        a = self.session()
        if t == T.HELLO or "p" not in a:
            return a
        try:
            a = self.ask(t, p)
            if a.get("err", [0])[0] == 5:                # hello first: the session had ended
                a = self.session(again=True)
                a = self.ask(t, p) if "p" in a else a
        except U.Refused as e:
            return {"lost": str(e)}
        return a

    def serve(self, r):
        for c in r:
            if c is self.srv:
                n, _ = self.srv.accept()
                n.setblocking(False)
                self.conns[n] = b""
            elif c in self.conns:
                if b"\n" not in self.conns[c]:
                    try:
                        data = c.recv(65536)
                    except OSError:
                        data = b""
                    if not data:
                        self.drop(c)
                        continue
                    self.conns[c] += data
                if b"\n" in self.conns[c]:
                    line, self.conns[c] = self.conns[c].split(b"\n", 1)
                    try:
                        c.sendall(json.dumps(self.answer(line)).encode() + b"\n")
                    except OSError:                      # gone, or it doesn't read its answers: never waited for
                        self.drop(c)

    def drop(self, c):
        del self.conns[c]
        c.close()

    def close(self):
        for c in [self.srv, *self.conns]:
            c.close()
        os.close(self.master)
        if self.radio:
            self.radio.close()


def started(sock):
    """The processes that carry this run's socket in their environment: CMD's own and theirs, whatever group they are in."""
    mark, out = b"\0OPENPMR_SHARE=" + sock.encode() + b"\0", []
    for d in os.listdir("/proc"):
        if d.isdigit() and int(d) != os.getpid():
            try:
                with open("/proc/%s/environ" % d, "rb") as f:
                    env = f.read()
            except OSError:
                continue
            if mark in b"\0" + env:
                out.append(int(d))
    return out


def end_all(child, sock):
    """CMD's process group and what it started outside it (timeout and setsid make groups of their own): SIGTERM, then after
    END seconds SIGKILL. Only what this run started."""
    end, sig = time.monotonic() + END, signal.SIGTERM
    told = set()
    while True:
        child.poll()
        left = started(sock)
        if child.returncode is None and child.pid not in left:
            left.append(child.pid)
        if not left:
            return
        if time.monotonic() > end:
            if sig == signal.SIGKILL:
                say("still there after SIGKILL: %s" % " ".join(map(str, left)))
                return
            sig, end, told = signal.SIGKILL, time.monotonic() + 2, set()
        for pid in left:
            if (pid, sig) not in told:
                told.add((pid, sig))
                try:
                    group = os.getpgid(pid) == child.pid
                    if group and (0, sig) not in told:
                        told.add((0, sig))
                        os.killpg(child.pid, sig)
                    elif not group:
                        os.kill(pid, sig)
                except OSError:
                    pass
        time.sleep(0.02)


def run(path, cmd, opener=None):
    with tempfile.TemporaryDirectory(prefix="usbshare-") as d:      # 0700: only this user's programs can read
        try:
            s = Share(path, d, opener)
        except (Lost, rx.Refused) as e:
            print("usbshare: %s" % e, file=sys.stderr)
            return 4
        env = dict(os.environ, PORT=s.tty, OPENPMR_PORT=s.tty, OPENPMR_SHARE=s.sock,
                   PATH=os.path.join(HERE, "usb-bin") + os.pathsep + os.environ.get("PATH", ""))
        child, rc, asked, gone = None, 4, [], False

        def over(*_):
            asked.append(time.monotonic())
            try:
                os.killpg(child.pid, signal.SIGTERM)
            except OSError:
                pass
        try:
            child = subprocess.Popen(cmd, env=env, start_new_session=True)       # a group of its own, to end as one
            for sig in (signal.SIGTERM, signal.SIGINT):
                signal.signal(sig, over)
            while child.poll() is None and not (asked and time.monotonic() - asked[0] > END):
                s.serve(s.step(0.05))
            rc = 143 if child.returncode is None else child.returncode if child.returncode >= 0 else 128 - child.returncode
        except Lost as e:
            print("usbshare: %s: over" % e, file=sys.stderr)
            gone = True
        except OSError as e:
            print("usbshare: %s" % e, file=sys.stderr)
            rc = 2
        finally:
            s.close()                                    # the program's port ends too: it sees its own lost
            if child and (gone or asked or child.poll() is None):
                end_all(child, s.sock)
        return rc


def main(argv=None):
    ap = argparse.ArgumentParser(prog="usbshare.py")
    ap.add_argument("what", choices=("run",))
    ap.add_argument("--port", default="/dev/ttyACM0")
    argv = sys.argv[1:] if argv is None else argv
    k = argv.index("--") if "--" in argv else len(argv)
    a, cmd = ap.parse_args(argv[:k]), argv[k + 1:]
    if not cmd:
        ap.error("the command goes after --")
    return run(a.port, cmd)


if __name__ == "__main__":
    sys.exit(main())
