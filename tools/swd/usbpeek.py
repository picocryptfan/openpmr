"""run.py's --usb: the symbol and diag rows read over the radio's own USB cable instead of the probe (PEEK,
docs/protocol.md 0xD3), so nothing is wired to `P6`. The radio must run a development image
(PMR171_DEV_PEEK=1 tools/build-uhsdr.sh firmware-pmr171); any other answers "not in this build".

read() takes the openocd commands the row made (init, mdw, sleep, shutdown) and gives back text in openocd's own
form, so run.py decodes it as it does the probe's. First it checks that the image on the radio is the ELF's: the
SHA-256 of every sector the ELF fills, worked out on the radio (DIAG_GET section 3), so a symbol's address is right.
The port is opened as usbctl opens it, by its Link, whose allowlist holds these two reads and nothing that writes."""
import hashlib
import importlib.util
import io
import json
import os
import re
import socket
import stat
import struct
import sys
import time

DIAG_GET, DIAG, PEEK, PEEK_DATA = 0xD0, 0xD1, 0xD3, 0xD4
CAP2_PEEK = 1 << 1
SPAN, SPANS = 6, 32                      # u32 address, u16 bytes; at most 32 in a request
SECTOR, FLASH = 0x20000, 0x08000000
NOT_HERE = ("not in this build: PEEK is in a development image only "
            "(PMR171_DEV_PEEK=1 tools/build-uhsdr.sh firmware-pmr171)")
WHY = {1: "it is no RAM and no register on the list (the heap and the stack are not read either)",
       2: "it holds keys, link bytes that may carry one, or this unit's calibration: never read over USB",
       3: "a register is read in whole words", 4: "a word there doesn't read", 5: "no bytes asked for",
       6: "more than one answer holds"}      # ERROR 3's detail, bits 0-2 (firmware/devpeek/devpeek.h)


class Refused(Exception):
    """Nothing read."""


class Failed(Exception):
    """The link failed part-way."""


def usbctl():
    if "openpmr_usbctl" not in sys.modules:
        f = os.path.join(os.path.dirname(os.path.dirname(os.path.abspath(__file__))), "usbctl", "usbctl.py")
        spec = importlib.util.spec_from_file_location("openpmr_usbctl", f)
        m = importlib.util.module_from_spec(spec)
        sys.modules["openpmr_usbctl"] = m
        spec.loader.exec_module(m)
    return sys.modules["openpmr_usbctl"]


def sector_hashes(lo, segs):
    """{sector: the SHA-256s it may have} for an ELF's segments [(address, bytes)] from lo on. A gap between two holds
    0xFF when the probe wrote the ELF and 0x00 when the .bin went in (objcopy's fill); after the last byte, 0xFF."""
    end = max(a + len(b) for a, b in segs)
    top = (end + SECTOR - 1) // SECTOR * SECTOR
    out = {}
    for fill in (b"\xff", b"\x00"):
        img = bytearray(fill * (end - lo) + b"\xff" * (top - end))
        for a, b in segs:
            img[a - lo:a - lo + len(b)] = b
        for at in range(lo, top, SECTOR):
            h = hashlib.sha256(img[at - lo:at - lo + SECTOR]).hexdigest()
            out.setdefault((at - FLASH) // SECTOR, set()).add(h)
    return out


def refusal(e, spans=()):
    """A RadioRefused in words."""
    code, detail = e.code, e.detail
    if code == 1:
        return NOT_HERE
    if code == 3 and spans:
        at, n = spans[min(detail >> 3, len(spans) - 1)]
        return "0x%08x, %d bytes: %s" % (at, n, WHY.get(detail & 7, "reason %d" % (detail & 7)))
    return {7: "the radio is transmitting or busy, so its image can't be checked now",
            15: "only over the radio's own USB cable"}.get(code, "the radio answered ERROR %d, detail %d" % (code, detail))


class ShareLink:
    """The link through tools/swd/usbshare.py's socket, beside the program that holds the port."""

    def __init__(self, U, path):
        if U.testguard.in_test() and os.environ.get("OPENPMR_TEST_SHARE") != path:
            raise U.rx.Refused("in a test only its own share is read (OPENPMR_TEST_SHARE)")
        self.U, self.clock = U, time.monotonic
        self.sock = socket.socket(socket.AF_UNIX, socket.SOCK_STREAM)
        self.sock.settimeout(20)
        self.sock.connect(path)
        self.lines = self.sock.makefile("r")

    def request(self, mtype, payload, replies, timeout=2.0):
        try:
            self.sock.sendall(json.dumps({"t": int(mtype), "p": payload.hex()}).encode() + b"\n")
            a = json.loads(self.lines.readline() or '{"lost": "the share has ended"}')
        except (OSError, ValueError) as e:
            raise self.U.LinkLost("the share: %s" % e)
        if "err" in a:
            raise self.U.RadioRefused(a["err"][0], int(mtype), a["err"][1])
        if "p" not in a:
            raise self.U.LinkLost(a.get("lost", "the share gave no answer"))
        return bytes.fromhex(a["p"])

    def send(self, mtype, payload=b""):
        """Only BYE is sent without an answer awaited: the session isn't ours to end."""

    def pump(self, timeout):
        time.sleep(timeout)

    def close(self):
        self.lines.close()
        self.sock.close()


def is_share(path):
    try:
        return stat.S_ISSOCK(os.stat(path).st_mode)
    except OSError:
        return False


class Session:
    def __init__(self, path, opener=None):
        self.U = usbctl()
        if opener is None and is_share(path):
            self.link = self.port = ShareLink(self.U, path)
        else:
            self.port = (opener or self.U.rx.Port)(path)
            self.link = self.U.Link(self.port, io.StringIO())
        self.most = 1024

    def ask(self, mtype, payload, reply, timeout=2.0):
        return self.link.request(mtype, payload, {reply}, timeout)

    def hello(self):
        ack = self.U.rx.hello(self.link, control=False)
        self.most = min(1024, ack["max_payload"])
        if not ack.get("caps2", 0) & CAP2_PEEK:
            raise Refused(NOT_HERE)

    def check_image(self, hashes):
        for sector, want in sorted(hashes.items()):
            for left in (2, 1, 0):
                try:
                    p = self.ask(DIAG_GET, bytes((3, sector)), DIAG, 5.0)
                    break
                except self.U.RadioRefused as e:
                    if (e.code, e.detail) != (7, 1) or not left:      # 7, 1: written during its hash, so again
                        raise Refused(refusal(e))
            if p[:2] != bytes((3, sector)) or len(p) != 34:
                raise Failed("the radio answered for another sector")
            if p[2:].hex() not in want:
                raise Refused("the image on the radio is not this ELF's: sector %d differs" % sector)

    def peek(self, spans):
        """[(address, bytes)] in one request; the data of each."""
        req = b"".join(struct.pack("<IH", a, n) for a, n in spans)
        try:
            p = self.ask(PEEK, req, PEEK_DATA)
        except self.U.RadioRefused as e:
            raise Refused(refusal(e, spans))
        out, o = [], 0
        for a, n in spans:
            if p[o:o + SPAN] != struct.pack("<IH", a, n) or len(p) < o + SPAN + n:
                raise Failed("the radio answered for other addresses")
            out.append(p[o + SPAN:o + SPAN + n])
            o += SPAN + n
        if o != len(p):
            raise Failed("the radio answered with bytes left over")
        return out

    def data(self, reads):
        """[(address, bytes)]: the bytes of each, as many of them in one request as its answer holds."""
        parts, group, room = [], [], self.most
        for i, (a, n) in enumerate(reads):
            left = n
            while left:
                k = min(left, (room - SPAN) // 4 * 4)    # a word is never cut in two
                if k <= 0 or len(group) == SPANS:
                    parts, group, room = parts + [group], [], self.most
                    continue
                group.append((i, a, k))
                a, left, room = a + k, left - k, room - SPAN - k
        out = [b""] * len(reads)
        for g in parts + [group]:
            for (i, _, _), data in zip(g, self.peek([(a, k) for _, a, k in g])):
                out[i] += data
        return out

    def words(self, reads):
        """[(address, words)]: the words of each."""
        return [struct.unpack("<%dI" % (len(d) // 4), d) for d in self.data([(a, 4 * n) for a, n in reads])]

    def wait(self, secs):
        """The link's PINGs are answered meanwhile."""
        end = self.link.clock() + secs
        while self.link.clock() < end:
            self.link.pump(min(0.25, max(0.001, end - self.link.clock())))

    def close(self):
        try:
            self.link.send(self.U.T.BYE, b"")
        except Exception:                                    # the port is gone: nothing to say goodbye to
            pass
        self.port.close()


def md_lines(addr, ws):
    """The words as openocd's mdw prints them, eight a line."""
    return ["0x%08x: %s " % (addr + 4 * i, " ".join("%08x" % w for w in ws[i:i + 8])) for i in range(0, len(ws), 8)]


def read(cmds, path, lo, segs, opener=None):
    """The row's commands carried out over USB: (openocd's output, the summary's line)."""
    steps, reads = [], []
    for c in cmds:
        m = re.fullmatch(r"mdw 0x([0-9a-f]+) (\d+)", c)
        if m:
            reads.append((int(m.group(1), 16), int(m.group(2))))
            continue
        if reads:
            steps, reads = steps + [reads], []
        m = re.fullmatch(r"sleep (\d+)", c)
        if m:
            steps.append(int(m.group(1)))
        elif c not in ("init", "shutdown"):
            raise Refused("%r has no form over USB" % c)
    hashes = sector_hashes(lo, segs)
    U = usbctl()
    s = None
    try:
        s = Session(path, opener)
        s.hello()
        s.check_image(hashes)
        out = []
        for step in steps:
            if isinstance(step, int):
                s.wait(step / 1000)
            else:
                for (a, _), ws in zip(step, s.words(step)):
                    out += md_lines(a, ws)
    except U.RadioRefused as e:
        raise Refused(refusal(e))
    except (U.LinkLost, U.rx.Refused, OSError) as e:
        raise Failed("%s: %s" % (path, e))
    finally:
        if s:
            s.close()
    ks = sorted(hashes)
    return "\n".join(out) + "\n", "usb: %s, the image is the ELF's (sectors %d-%d by SHA-256)" % (path, ks[0], ks[-1])


def which(path, elfs, load, opener=None, named=None):
    """The first of the ELFs whose every sector is what the radio's own flash holds, by its hashes; None: none of them.
    No ST-Link, and no development image needed. load: an ELF's (first address, segments). named: given the name the
    radio's image calls itself, and whether it answers PEEK."""
    s, seen = Session(path, opener), {}
    try:
        ack = s.U.rx.hello(s.link, control=False)
        if named:
            named(ack.get("release") or "", bool(ack.get("caps2", 0) & CAP2_PEEK))
        for elf in elfs:
            for sector, want in sorted(sector_hashes(*load(elf)).items()):
                if sector not in seen:
                    p = s.ask(DIAG_GET, bytes((3, sector)), DIAG, 5.0)
                    seen[sector] = p[2:].hex() if p[:2] == bytes((3, sector)) else None
                if seen[sector] not in want:
                    break
            else:
                return elf
    finally:
        s.close()
    return None
