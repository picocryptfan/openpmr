"""run.py screen --usb: the panel's own pixels over the radio's USB cable instead of the probe (SCREEN_GET,
docs/protocol.md 0xD5), so nothing is wired to `P6` and the core is never halted. The radio must run a development image
(PMR171_DEV_PEEK=1 tools/build-uhsdr.sh firmware-pmr171); any other answers "not in this build".

The radio reads the panel between two passes of its main loop, a few hundred pixels an answer, and counts its own draws
on each strip of 8 rows. An answer can't be torn, but a strip takes several (six at full width): when the count moved
between them, the strip is read again, TRIES times at most, then named as drawn on meanwhile. Strips are read one after
the other, as the probe's bands are, so a picture that moves is not of one moment."""
import importlib.util
import os
import struct

SCREEN_GET, SCREEN_DATA = 0xD5, 0xD6
CAP2_SCREEN = 1 << 2
HEAD, ROWS = 10, 8                       # x, y, w, h, draws; rows in one ask at most (firmware/devpeek/scrread.h)
TRIES = 5                                # of a torn strip, and of an ask the radio couldn't serve just then
PAUSE_S = 0.05                           # before such an ask goes again
NOT_HERE = ("not in this build: SCREEN_GET is in a development image only "
            "(PMR171_DEV_PEEK=1 tools/build-uhsdr.sh firmware-pmr171)")
WRONG = {1: "it isn't inside the screen", 2: "no pixels asked for", 3: "more than one answer holds"}      # ERROR 3
BUSY = {1: "the radio is transmitting", 2: "the radio is tuning", 3: "the radio is asking about an update",
        4: "a key page is on the screen, or part of one still is: never read over USB",
        5: "it is still at an earlier ask", 6: "the panel's bus wasn't free", 7: "the panel's pixels didn't come in time"}
AGAIN = (5, 6, 7)                        # ERROR 7's details that pass by themselves


def load_usbpeek():
    spec = importlib.util.spec_from_file_location(
        "pmr171_usbpeek", os.path.join(os.path.dirname(os.path.abspath(__file__)), "usbpeek.py"))
    m = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(m)
    return m


P = load_usbpeek()
Refused, Failed = P.Refused, P.Failed


def refusal(e):
    """A RadioRefused in words."""
    if e.code == 1:
        return NOT_HERE
    if e.code == 15:
        return "only over the radio's own USB cable"
    why = {3: WRONG, 7: BUSY}.get(e.code, {}).get(e.detail)
    return why or "the radio answered ERROR %d, detail %d" % (e.code, e.detail)


def strips(region):
    """The region cut where the radio's draw counts are: at every 8th row of the screen."""
    x, y, w, h = region
    out, end = [], y + h
    while y < end:
        n = min(ROWS - y % ROWS, end - y)
        out.append((x, y, w, n))
        y += n
    return out


def asks(strip, limit):
    """A strip in the fewest windows of at most limit pixels: columns of equal width, each some rows at a time."""
    x, y, w, h = strip
    best = None
    for cols in range(1, w + 1):
        cw = (w + cols - 1) // cols
        rows = min(h, limit // cw)
        if rows:
            n = -(-w // cw) * -(-h // rows)
            if best is None or n < best[0]:
                best = n, cw, rows
        if best and cols >= best[0]:
            break                                            # more columns than asks already: never fewer
    _, cw, rows = best
    return [(cx, cy, min(cw, x + w - cx), min(rows, y + h - cy))
            for cx in range(x, x + w, cw) for cy in range(y, y + h, rows)]


def rgb(v):
    """RGB565 to 8 bits a channel, as screen.py makes them of the panel's 6 bits (whose 5-bit colours it fills so)."""
    r, g, b = v >> 11, v >> 5 & 63, v & 31
    return tuple((c << 2 | c >> 4) & 0xFF for c in (r << 1 | r >> 4, g, b << 1 | b >> 4))


class Session(P.Session):
    def hello(self):
        ack = self.U.rx.hello(self.link, control=False)
        self.most = min(1024, ack["max_payload"])
        if not ack.get("caps2", 0) & CAP2_SCREEN:
            raise Refused(NOT_HERE)
        if self.most < HEAD + 2:
            raise Failed("the radio's answers hold no pixel (%d bytes)" % self.most)

    def window(self, win):
        """One ask: (the draws counted, its pixels as RGB565)."""
        for left in range(TRIES - 1, -1, -1):
            try:
                p = self.ask(SCREEN_GET, struct.pack("<4H", *win), SCREEN_DATA)
                break
            except self.U.RadioRefused as e:
                if e.code != 7 or e.detail not in AGAIN:
                    raise Refused(refusal(e))
                if not left:
                    raise Failed("%s, %d times" % (refusal(e), TRIES))
            self.link.pump(PAUSE_S)
        n = win[2] * win[3]
        if p[:8] != struct.pack("<4H", *win) or len(p) != HEAD + 2 * n:
            raise Failed("the radio answered for another window")
        return struct.unpack_from("<H", p, 8)[0], struct.unpack_from("<%dH" % n, p, HEAD)

    def strip(self, s):
        """(its rows of RGB565, tries, whether nothing was drawn on it between its answers)"""
        for n in range(1, TRIES + 1):
            rows, seen = [[0] * s[2] for _ in range(s[3])], set()
            for win in asks(s, (self.most - HEAD) // 2):
                draws, px = self.window(win)
                seen.add(draws)
                if len(seen) > 1 and n < TRIES:
                    break                                    # torn already: the last try is read to its end
                x, y, w, h = win
                for r in range(h):
                    rows[y - s[1] + r][x - s[0]:x - s[0] + w] = px[r * w:(r + 1) * w]
            if len(seen) == 1:
                return rows, n, True
        return rows, TRIES, False


def read(path, region, opener=None):
    """The region's pixels: (rows of (r, g, b), the strips read more than once, the strips drawn on in every try)."""
    U = P.usbctl()
    s, rows, again, torn = None, [], [], []
    try:
        s = Session(path, opener)
        s.hello()
        for st in strips(region):
            got, n, whole = s.strip(st)
            rows += [[rgb(v) for v in r] for r in got]
            if not whole:
                torn.append(st)
            elif n > 1:
                again.append(st)
    except U.RadioRefused as e:
        raise Refused(refusal(e))
    except (U.LinkLost, U.rx.Refused, OSError) as e:
        raise Failed("%s: %s" % (path, e))
    finally:
        if s:
            s.close()
    return rows, again, torn


def rows_text(sts):
    """Strips as row ranges, those that touch joined: "0-15, 40-47"."""
    out = []
    for _, y, _, h in sts:
        if out and out[-1][1] == y:
            out[-1][1] = y + h
        else:
            out.append([y, y + h])
    return ", ".join("%d-%d" % (a, b - 1) for a, b in out)
