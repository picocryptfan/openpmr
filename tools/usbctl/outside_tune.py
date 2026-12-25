"""One carrier for an outside tuner, by the radio's own Hold TUNE: TUNER_CTL (0xD7) action 1 with settings row 1013 "Hold TUNE" on
Outside tuner and row 566 (the radio's own tuner) off. CW, 3 s at most, during which the radio's SWR trip acts only above 10
(docs/protocol.md; pmr171_tuner_glue.c out_ask, out_tick, out_end; read at 8e7682f23 and 75d157ec7). Its power: at 8e7682f23 the step
the radio knows for about 5 W; at 75d157ec7 7.0 W by its watts table, never over the power set. seven() says which, by the radio's own
words; for the second the caller sets SET_DW, reads it back, and has the next key-up's power back and read before that key-up.

carrier(s) sends one on an open, checked session and returns what it did. s is a mode_send.Sender that has, as beacon.Run has them:
unlock() (the last looks, the watchdog, the stop file, TX lock off, key_frames() let through the gate once), look(), settle(ups) (every
stop, TX lock on, both read back), `tuning` (None, or the carrier now watched), and passes on what comes in: take(), state(), over().
It needs add(M) once, before the first session and in the watchdog's process too: the stop among mode_send's stops, the two rows and
nothing else through its gate. Not here: setting the rows and putting them back (ROWS, WANT), the gap between key-ups.

tries() and note() keep the record of carriers that every program sending them shares, one line each: three an hour on a band. A line is
the band, the UTC time in whole seconds since 1970 and who sent it (mode_send, beacon, own-tx), with a tab between; the third may be
missing, in a line written by hand."""
import os
import re
import struct

TUNER_CTL, TUNER_STATE, CAP2_TUNE = 0xD7, 0xA8, 1 << 3
START, STOP = (TUNER_CTL, b"\x01"), (TUNER_CTL, b"\x00")
ROWS = {"hold_tune": 0x4000 + 1013, "own_tuner": 0x4000 + 566}   # 1013: 0 the radio's tuner, 1 an outside one; 566: 0 off, 1 on
WANT = {"own_tuner": 0, "hold_tune": 1}                          # in this order
CARRIER_S, OVER_S, SHORT_S = 3.0, 0.6, 2.5       # the radio ends it at 3 s; over 3.6 s stops the run; under 2.5 s was not its 3 s
START_S, END_S = 2.0, 1.0                        # to the key-up or a refusal (the radio gives its relays 1 s), and from the unkey to its word
SET_DW, SEVEN_MOST_W = 100, 8.5                   # for the 7 W carrier: the power set, 0.1 W, and the record's limit, on the owner's scale
SET_DESC, SET_DESC_R = 0x87, 0x88
SEVEN = (b"about 7 W", b"never over the power set")            # both in the Hold TUNE row's help from that image on
MOST_W = 8.0                                     # on the owner's scale; the radio keys no step it knows to be over it (TUN_OUT_MAX_DW)
TRIES, HOUR_S = 3, 3600.0                        # carriers on a band in an hour, whichever run sent them
CW = 2                                           # STATE's mode while it runs: the radio takes CW for it and gives the mode back after
TUNING = 2                                       # TUNER_STATE's state
DONE, POLICY, TRIPPED, STOPPED, PTT, UNKEYED, BUSY = 0, 6, 7, 8, 9, 11, 15        # its end reasons (tun_result_t)
ENDS = {POLICY: "its TX checks", TRIPPED: "a protection", STOPPED: "a stop, a dial move or its own tuner put on", PTT: "a PTT or a key",
        UNKEYED: "its key-up was refused", BUSY: "busy: relays or a change not finished"}
WHY = {(7, 1): "it is transmitting, or another's tune runs", (7, 2): "the SWR sweep runs", (7, 3): "a scan runs",
       (7, 4): "a frequency or mode change is not finished", (7, 5): "under 2 s after the last carrier",
       (7, 6): "under 30 s after three carriers without a match", (9, 2): "TX lock is on", (9, 33): "the SWR trip's hold",
       (9, 50): "TX is disabled", (9, 64): "the channel has its TX off", (9, 129): "its tuner's relays failed",
       (9, 130): "its tuner's relays are held off on this board", (9, 131): "outside its tuner's range", (9, 132): "FM from 28 MHz",
       (9, 133): "Watt protection is under what the carrier takes", (9, 134): "a tuner setting is out of range",
       (9, 135): "no step for about 5 W is known on this band", (9, 136): "its power is held down while the PA cools"}
KINDS = {1: "it has no tuner", 3: "it doesn't know this start", 4: "this program has no control", 7: "busy", 9: "TX refused",
         14: "a receive-only image"}


_lib = None                                      # mode_send, from add()


class NotStarted(Exception):
    """The radio would not send the carrier: nothing was keyed, everything is locked again."""


def tries(path, band, now):
    """The times of the carriers on the band in the last hour, [] with no such file. One later than now counts too: a clock was set back.
    ValueError for a line it can't read, OSError for a file it can't: then nothing is known, and no carrier may go."""
    try:
        with open(path) as f:
            rows = [x.split("\t") for x in f.read().splitlines()]
    except FileNotFoundError:
        return []
    if any(len(x) not in (2, 3) or len(x) == 3 and not re.fullmatch(r"[a-z][a-z0-9_-]*", x[2]) for x in rows):
        raise ValueError(f"{path} has a line that is no carrier")
    return [t for b, t in ((x[0], float(x[1])) for x in rows) if b == band and not now - t >= HOUR_S]


def note(path, band, now, who):
    """One more carrier, on the disk before it is keyed. One the radio then refuses still counts."""
    with open(path, "a") as f:
        f.write(f"{band}\t{now:.0f}\t{who}\n")
        f.flush()
        os.fsync(f.fileno())


def add(m):
    """The stop into mode_send's list, second (a caller may want its own first), and the two rows, 0 or 1, through its gate."""
    global _lib
    _lib = m
    if STOP not in m.STOPS:
        m.STOPS.insert(0, STOP)
    m.LOG_HEX.update((TUNER_CTL, TUNER_STATE))
    was = m.send_guard

    def send_guard(data, granted):
        if len(data) == 14 and data[:2] == m.rx.SYNC and data[2:4] == b"\x06\x00" and data[4] == m.T.SET_VALUE:
            item, v = struct.unpack("<Hi", data[6:-2])
            if item in ROWS.values() and v in (0, 1):
                return data[4]
        return was(data, granted)
    m.send_guard = send_guard


def seven(k):
    """Whether the image's carrier is the 7 W one that never goes over the power set, by what the radio says of its Hold TUNE row
    (SET_DESC). Any other words, or no such row, are taken for the older carrier: what is set for that one is safe with both."""
    try:
        p = k.request(SET_DESC, struct.pack("<HH", ROWS["hold_tune"], 0), {SET_DESC_R})
    except _lib.rx.RadioRefused as e:
        if e.code != 3:
            raise
        return False
    return p[:4] == struct.pack("<HH", ROWS["hold_tune"], 0) and all(x in p[10:] for x in SEVEN)


def why(code, detail):
    return WHY.get((code, detail)) or f"{KINDS.get(code, 'refused')} (ERROR {code}, detail {detail})"


def raw_most(limits, hz, watts=MOST_W):
    """The record's uncorrected watts at so many on the owner's meter (steplimit.py's two tables, between their steps); on a band not
    measured the lowest of the bands measured."""
    def at(name):
        rows = [(o, r) for o, r in zip(limits.OWNER_W[name], limits.RAW_W[name]) if o is not None and r is not None]
        i = next(i for i, (o, _) in enumerate(rows) if o >= watts)
        (o0, r0), (o1, r1) = rows[i - 1], rows[i]
        return r0 + (r1 - r0) * (watts - o0) / (o1 - o0)
    name = next((n for n, lo, hi in limits.BANDS if lo <= hz <= hi), None)
    return at(name) if name else min(at(n) for n, _, _ in limits.BANDS)


def over(limits, hz, peak_mw=None, shown_w=None, raw_w=MOST_W):
    """Why the carrier has more power than it may, or None; NaN is over. raw_w: the record's limit, SEVEN_MOST_W for the 7 W carrier."""
    for what, w, most, own in (("the record, uncorrected,", None if peak_mw is None else peak_mw / 1000, raw_most(limits, hz, raw_w), raw_w),
                               ("the meter", shown_w, MOST_W, MOST_W)):
        if w is not None and not w <= most:
            return f"more power than {own:g} W: {what} {w:.2f} W, at most {most:.2f} W"
    return None


class Watch:
    """What the radio says of the carrier this run asked for."""

    def __init__(self, base):
        self.seq, self.taken, self.end, self.swr, self.no, self.base, self.cw = None, False, None, None, "", base, False

    def take(self, m, seq, p):
        """A frame that came in; whether it was the tuner's."""
        if m == TUNER_STATE and len(p) >= 7:
            state, _, swr, _, end = struct.unpack_from("<BBHHB", p)
            self.taken = self.taken or self.seq is not None and seq == self.seq
            if self.taken and state != TUNING and self.end is None:
                self.end, self.swr = end, swr / 100 or None
            return True
        if m == _lib.T.ERROR and len(p) >= 4 and p[1] == TUNER_CTL and p[2] == self.seq:      # at once, or by its next tick after a yes
            self.no = why(p[0], p[3])
            return True
        return False

    def state(self, st):
        """STATE as if the mode and the step had stayed: for the carrier the radio itself puts CW on, and its own step, the one set or a
        lower one (RadioManagement_Tune). A step over the one set, the dial and the rest stay judged."""
        self.cw = st["mode"] == CW
        if self.cw:
            st["mode"] = self.base["mode"]
            if 1 <= st["power_step"] <= self.base["power_step"]:
                st["power_step"] = self.base["power_step"]


def carrier(s, stop, trip):
    """One carrier. stop and trip: the exceptions of the session for a stop for good (why, touched=) and for the SWR trip."""
    s.unlock()
    w = s.tuning = Watch(s.base)
    keyed = False
    try:
        s.look(0.0)
        _lib.signalled()
        s.wary = False                                   # the Mode row and those that follow it change with the carrier's CW
        w.seq = s.k.send(*START)
        if not s.look(START_S, lambda: s.keyed_any or w.no or w.end is not None):
            raise stop(f"the radio neither sent the carrier nor said why in {START_S:g} s")
        if s.keyed_any:                                  # past 3.6 s of it look() itself stops the run
            keyed = s.look(CARRIER_S + OVER_S + END_S, lambda: w.end is not None and s.on_t is None)
            if not keyed:
                raise stop("the radio never said how the carrier ended")
        else:
            s.look(0.0)                                  # its word came first: did it key all the same?
    except trip:
        keyed = True
    s.settle(ups=int(keyed or s.keyed_any))
    ms = s.w[3]
    if w.cw:
        raise stop("the radio did not go back from CW after the carrier")
    s.tuning = None
    if not keyed and not s.keyed_any:
        if w.end in (STOPPED, PTT):
            raise stop(f"the radio dropped the carrier before its key-up: {ENDS[w.end]}", touched=True)
        raise NotStarted("the radio would not send the tuner's carrier: "
                         + (w.no or ENDS.get(w.end) or f"it says {w.end}, and keyed nothing"))
    if not s.tripped and w.end != DONE:
        raise stop(f"the radio ended the carrier: {ENDS.get(w.end, w.end)}", touched=w.end in (STOPPED, PTT))
    if not s.tripped and ms < SHORT_S * 1000:
        raise stop(f"the carrier ended after {ms / 1000:.2f} s, before its time")
    f = s.fig
    return {"utc": f["utc"], "seconds": ms / 1000, "watts": f["watts"], "raw_w": s.w[4] / 1000, "swr": w.swr, "swr_most": f["swr"],
            "pa_c": f["pa_c"], "supply_v": f["supply_v"], "ended": "the SWR trip, over 10" if s.tripped else "its 3 s"}
