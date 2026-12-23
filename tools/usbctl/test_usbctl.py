"""Host tests for tools/usbctl: every row type against a fake radio (CAT and link on one fake port, a fake probe,
a fake clock), the refusals, the failed-unkey path, and CAT rows against tools/catsim (firmware/build/catsim)."""
import io
import os
import struct
import subprocess
import sys

import pytest

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import usbctl as U  # noqa: E402

T = U.T
REPO = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", ".."))
CATSIM = os.path.join(REPO, "firmware", "build", "catsim")


def fw_unit(wpm):
    """The CW unit in s as the firmware keys it: div_round(1200, wpm) whole ms (cwtext.c:40, :46)."""
    return (1200 + wpm // 2) // wpm / 1000


class Clock:
    def __init__(self):
        self.now = 1000.0

    def __call__(self):
        return self.now

    def sleep(self, s):
        self.now += max(0.0, s)


class FakeRadio:
    """CAT and the link on one port, as the firmware glue: a HELLO claims the port until it closes."""

    def __init__(self, clock):
        self.clock = clock
        self.fa, self.fb, self.ma, self.mb, self.vfo_b, self.split, self.step = 7074000, 14074000, 1, 1, 0, 0, 1
        self.settings = {169: [1, 0, 1], 437: [40, 40, 61], 490: [0, 0, 2], 433: [0, 0, 5], 426: [U.prot_defaults()["swr_trip"], 2, 10],
                         673: [U.prot_defaults()["watt_prot"], 1, 50], 878: [U.prot_defaults()["pa_limit"], 40, 70], 313: [1, 1, 25], 567: [0, 0, 10]}
        self.tx, self.src, self.since, self.last_ptt, self.meters, self.next_ts = False, None, 0, 0, False, 0
        self.keyups, self.txl_hz, self.keyed_ms, self.reason, self.trip_at = 0, 0, 0, 0, 0
        self.stuck, self.cat_close_unkeys, self.dial_off, self.cat_last = set(), True, 0, 0.0
        self.out, self.cat_buf, self.link_mode, self.dec = bytearray(), b"", False, U.rx.Decoder()
        self.sent, self.cw_side, self.refuse = [], False, set()
        self.noval = set()                   # store ids whose SETTING reply carries no value (flags bit 0 clear)
        self.caps, self.log_error, self.drop_after_link, self.drop_cat = 0xFFFFFFFF, False, 0, 0
        self.top, self.drop_0b = 25, 0     # the image's top power step; 0x0B frames to leave unanswered
        self.subs, self.gap, self.next_push, self.link_rx = {}, None, {}, 0.0
        self.settings.update({488: [73, 50, 80], 375: [2, 0, 5], 376: [20, -20, 120], 76: [0, 0, 15], 161: [160, 1, 200],
                              304: [12, 0, 20], 302: [0, 0, 56], 307: [0, 0, 56]})
        self.params = bytearray(30)
        self.params[2] = 15                  # mic gain: the Mic gain row holds 2-99, never 0 (radio-rx-6 started at 15)
        for pos, v in ((0, 16), (1, 23), (6, 40), (7, 40), (8, 12), (9, 3), (11, 160), (13, 15), (15, 10), (16, 20),
                       (21, 1), (22, 8), (24, 75), (25, 5), (26, 20), (27, 1), (28, 32)):
            self.params[pos] = v
        self.rit = self.xit = 0
        self.smeter, self.rfpower, self.tuner, self.blind_tuner = 18, 0.05, 1, False   # R10, R11
        self.nr, self.nb, self.filt, self.model, self.ident = False, False, 2, 3, b"OPMR\x01"   # R11, R12
        self.span, self.band_ignored, self.span_inverted, self.toggle_acts = 2, False, False, False   # R13-R15
        self.band_mem = {U.band_uhsdr(w): lo + 25000 for w, (lo, _) in U.BAND_WIRE.items()}   # VFO A's, inside
        self.hms, self.resets, self.down_until, self.never_back, self.level_fault = (12, 0, 0), 0, 0.0, False, False
        self.push_on, self.control, self.time_set, self.faults = False, False, None, set()   # R16-R19
        self.chans = {19: [145000000, 145000000, 6, b"TOP", 0]}   # R19: the top channel in use, 18 empty

    # --- TX
    def key(self, src):
        if self.settings[169][0] or self.tx or (self.reason == 2 and self.clock() - self.trip_at < 10):
            return False
        self.tx, self.src, self.since, self.last_ptt = True, src, self.clock(), self.clock()
        self.keyups, self.txl_hz, self.reason = self.keyups + 1, self.fa, 0
        return True

    def unkey(self, src, reason=0):
        if not self.tx or src in self.stuck:
            return False
        self.tx, self.keyed_ms = False, int(round((self.clock() - self.since) * 1000))
        self.reason, self.trip_at = reason, self.clock()
        return True

    def tick(self):
        now = self.clock()
        if self.link_mode and now - self.link_rx >= 5.0:   # no frame for 5 s: the session closes, as the firmware's
            self.unkey("link")                             # idle rule (rtsrule.h RTSRULE_IDLE_MS): streams stop
            self.link_mode, self.meters, self.subs = False, False, {}
        if self.tx and self.src == "link" and now - self.last_ptt > 1.0 and self.unkey("lapse"):
            self.push(T.PTT_STATE, bytes([0, 3, 0]))
        t = self.settings[437][0]
        if self.tx and t <= 60 and now - self.since >= t and self.unkey("timer", reason=2):
            self.push(T.PTT_STATE, bytes([0, 1, 34]))
        if self.tx and self.meters and self.link_mode and now >= self.next_ts:
            self.next_ts = now + 0.2
            self.push(U.TX_STATE, struct.pack("<BBHHHHHHhHIBB", 0, 3, 0, 0, 0, 5, 0, 110, 300, 13000, self.fa, 5, 0))
        for st, mt in ((U.Stream.METERS, T.METERS), (U.Stream.SPECTRUM, T.SPECTRUM)):   # R9's streams
            quiet = self.gap and self.gap[0] <= now < self.gap[1]
            if self.subs.get(U.Stream.SPECTRUM) and self.subs.get(st) and now >= self.next_push.get(st, 0) and not quiet:
                self.next_push[st] = now + 0.5
                self.push(mt, bytes(32))

    # --- frames
    def push(self, mtype, p, seq=0):
        if self.link_mode:
            self.out += U.frame(mtype, seq, p)

    def cat_reply(self, cmd, d):
        self.out += U.cat_frame(cmd, d)

    def status(self):
        s = bytearray(27)
        s[0], s[1], s[2] = int(self.tx), self.ma, self.mb
        s[3:11] = struct.pack(">II", self.fa, self.fb)
        s[11] = self.vfo_b
        s[18:21] = bytes(self.hms)
        s[12], s[15] = 1 if self.nr else 2 if self.nb else 0, self.filt
        s[21] = self.tuner << 6 if self.ident else 0
        s[16] = self.span if self.span_inverted else 5 - self.span
        return bytes(s)

    def write(self, data):
        self.clock.now += 0.002
        if self.link_mode or data[:2] == U.rx.SYNC:
            for m, seq, p in self.dec.feed(data, int(self.clock() * 1000)):
                self.sent.append(("link", m, p))
                self.on_link(m, seq, p)
            return
        if self.clock() - self.cat_last >= 0.5:
            self.cat_buf = b""    # a partial frame dropped after 500 ms idle
        self.cat_last = self.clock()
        self.cat_buf += data
        while True:
            i = self.cat_buf.find(U.CAT_SYNC)
            if i < 0 or len(self.cat_buf) < i + 6:
                return
            n = self.cat_buf[i + 4] + 5
            if n < 7:
                self.cat_buf = self.cat_buf[i + 4:]
                continue
            if len(self.cat_buf) < i + n:
                return
            f, self.cat_buf = self.cat_buf[i:i + n], self.cat_buf[i + n:]
            if self.drop_cat and U.cat_crc(f[4:-2]) == struct.unpack(">H", f[-2:])[0]:
                self.drop_cat -= 1      # rx-diag finding 3: a frame lost just after a link session
                continue
            if self.drop_0b and f[5] == 0x0B and U.cat_crc(f[4:-2]) == struct.unpack(">H", f[-2:])[0]:
                self.drop_0b -= 1       # usb-run-3: a 0x0B left unanswered (R1, R2 on radio-rx-2)
                continue
            if U.cat_crc(f[4:-2]) == struct.unpack(">H", f[-2:])[0]:
                self.sent.append(("cat", f[5], f[6:-2]))
                self.on_cat(f[5], f[6:-2])

    def on_cat(self, cmd, d):
        if cmd == 0x39:
            return self.spectrum()
        if cmd == 0x0B:
            return self.cat_reply(0x0B, self.status())
        if cmd == 0x2E:
            return self.cat_reply(0x2E, bytes(self.params))
        if cmd == 0x2D:
            return self.cat_reply(0x2D, bytes([self.smeter, 0]))
        if cmd in (0x27, 0x53, 0x66, 0xF0):
            r = {0x27: b"\x00", 0x53: bytes([self.model]), 0x66: bytes([self.model, 0, 0, 1, 2]), 0xF0: self.ident}[cmd]
            return self.cat_reply(cmd, r) if r else self.cat_reply(cmd, d)
        if cmd == 0x04 or cmd == 0x02 and d[:1] in (b"\x01", b"\x02"):
            return
        if cmd in (0x19, 0x1A):
            if not (cmd == 0x19 and self.ma == U.CAT_READS.get(U.CAT_FM, U.CAT_FM)):   # no NR in FM
                setattr(self, "nr" if cmd == 0x19 else "nb", d[0] != 0)
        elif cmd == 0x18:
            self.filt = min(max(d[0], 1), 87)   # the next path from d0 - 1 up: every path applies here
        elif cmd == 0x1D and d[0] in U.BAND_WIRE and not self.band_ignored:
            self.fa = self.band_mem[U.band_uhsdr(d[0])]   # the band's memory as stored (BAND-PULL off)
        elif cmd == 0x22:
            self.span = min(d[0], 5)
        elif cmd == 0x21 and d[0] in (0, 1):
            self.tuner ^= 1                  # a short TUNE press toggles, whatever d0 says
        if cmd in (0x41, 0x44):
            if struct.unpack(">H", d)[0] < 5:
                self.cat_reply(cmd, bytes(26))
            return
        if cmd in U.PANEL:
            pos = U.PANEL[cmd][9]
            self.params[pos] = d[0] if self.level_fault else U.level_read(cmd, d[0], self.params[10])
        elif cmd in (0x29, 0x2A):
            setattr(self, "rit" if cmd == 0x29 else "xit", (min(d[0], 120) - 60) * 10)
        elif cmd == 0x26:
            self.settings[302][0], self.settings[307][0] = d[0], d[1]
        elif cmd == 0x52:
            self.hms = (min(d[3], 23), min(d[4], 59), min(d[5], 59))
        if cmd == 0x09:
            self.fa, self.fb = struct.unpack(">II", d)
        elif cmd == 0x0A:
            reads = {d[0]: d[0]} if self.cw_side else U.CAT_READS   # cw_side: a fault, CW-L kept as 3
            self.ma = reads.get(d[0], self.ma)
            self.mb = reads.get(d[1], self.mb)
        elif cmd == 0x1B:
            if d[0] == 2:
                self.fb = self.fa
            else:
                self.vfo_b = d[0]
        elif cmd == 0x1C:
            self.split = int(d[0] != 0)
        elif cmd == 0x28:
            self.step = U.cat_power_step(0, d[0])
        elif cmd in (0x00, 0x07):
            if cmd == 0x00 or d[0] == 0:
                self.key("cat")
            else:
                self.unkey("cat")
            return self.cat_reply(0x07, bytes([0 if cmd == 0 else d[0]]))
        elif cmd == 0x21 and d[0] == 2:
            self.key("tune")
        self.cat_reply(cmd, d)

    def rigctl_rx(self, argv, **kw):
        """rigctl with the patched driver: one process, one argv; U TUNER presses only to change the state
        (blind_tuner: the old driver, which pressed on every set, as radio-hamlib-1 row 8 found)."""
        a, out, err, i = argv[7:], [], [], 0
        while i < len(a):
            c = a[i]
            if c == "l":
                out.append({"STRENGTH": "60", "RAWSTR": str(min(self.smeter, 33)), "RFPOWER": f"{self.rfpower:.6f}",
                            "RFPOWER_METER": "0.000000", "SWR": "0.000000"}[a[i + 1]])
            elif c == "L":
                self.rfpower = float(a[i + 2])
                self.step = U.cat_power_step(0, round(self.rfpower * 100))
            elif c == "u":
                out.append(str(self.tuner))
            elif c == "U":
                if self.blind_tuner or int(a[i + 2]) != self.tuner:
                    self.tuner ^= 1
            elif c == "t":
                out.append(str(int(self.tx)))
            elif c == "G":
                if self.toggle_acts:
                    self.vfo_b ^= 1
                else:
                    err.append("vfo_op: error = Feature not available")
            else:
                raise AssertionError(c)
            i += 1 + U.RIG_ARGS[c]
        return U.subprocess.CompletedProcess(argv, 0, "\n".join(out) + "\n", "\n".join(err))

    def push_states(self):
        if self.push_on:
            self.push(U.TUNER_STATE, bytes([0, 3]) + struct.pack("<HHB", 0, 0, 0))
            self.push(U.HOP_STATE, bytes([0, 0]) + struct.pack("<HBBQI", 0, 0, 0, 0, 0))
            self.push(U.CRYPT_STATE, bytes([0, 0]) + struct.pack("<HBHBII", 0, 0, 0, 0, 0, 0))

    def spectrum(self):
        f = U.CAT_SYNC + b"\x00\x39" + bytes(range(256)) * 2
        crc = U.cat_crc(f[4:]) ^ (1 if "spec_bad_crc" in self.faults else 0)
        self.out += (f + struct.pack(">H", crc)) * (2 if "spec_twice" in self.faults else 1)

    def mem(self, i):
        c = self.chans.get(i)
        if c is None:
            return struct.pack(U.MEM_FMT, i, 0, 0, 0, 0, 0, 0)
        return struct.pack(U.MEM_FMT, i, 1, c[0], c[1], c[2], 0, len(c[3])) + c[3]

    def chan(self, i):
        c = self.chans.get(i)
        if c is None:
            return struct.pack("<HBBI", i, 1, 4, 0)
        return (struct.pack("<HBBIBBIBBB", i, 1, 4, c[0], 2, 4, c[1], 3, 1, c[2]) + bytes([8, len(c[3])]) + c[3]
                + bytes([12, 1, c[4]]))

    def state(self):
        return struct.pack("<IIBBHHBhh", self.fa, self.fa, U.CAT_TO_LINK.get(self.ma, 6), 0, 2400, 0, self.step,
                           self.rit, self.xit)

    def on_link(self, m, seq, p):
        r = lambda mt, pl: self.push(mt, pl, seq)   # noqa: E731
        self.link_rx = self.clock()
        if m == T.HELLO:
            self.link_mode = True
            r(T.HELLO_ACK, struct.pack("<BBHBBIB", 1, 6, 1024, 1, 0, self.caps, 0))
            self.push_states()
        elif m == T.CONTROL:
            self.control = True
            r(T.ACCESS, bytes([2, 0]))
            self.push_states()
        elif m == T.STATE_GET:
            r(T.STATE, self.state())
        elif m == T.STATE_SET:
            off = 1
            for bit, name, fmt in ((1, "rx", "<I"), (2, "tx", "<I"), (4, "mode", "<B"), (8, "f", "<H"), (16, "p", "<H"),
                                   (32, "step", "<B")):
                if p[0] & bit:
                    v = struct.unpack_from(fmt, p, off)[0]
                    off += struct.calcsize(fmt)
                    if name == "rx":
                        self.fa = v
                    elif name == "mode":
                        self.ma = U.CAT_READS.get(U.LINK_TO_CAT.get(v), self.ma)
                    elif name == "step":
                        self.step = min(self.top, max(1, v))
            r(T.STATE, self.state())
        elif m in (T.SET_GET, T.SET_VALUE):
            store = struct.unpack_from("<H", p)[0] - U.ITEM
            s = self.settings.get(store)
            if s is None:
                return r(T.ERROR, bytes([3, m, seq, 0]))
            if m == T.SET_VALUE:
                if self.tx:
                    return r(T.ERROR, bytes([7, m, seq, 0]))
                v = struct.unpack_from("<i", p, 2)[0]
                if (store, v) in self.refuse or store == 490 and v == 1 and self.settings[433][0] == 0:
                    return r(T.ERROR, bytes([3, m, seq, 0]))   # the TX policy's refusal (txpolicy.c:27-29)
                s[0] = min(s[2], max(s[1], v))
            if store in self.noval:          # look_row's reply for a row that isn't a number: flags 0, all 0
                return r(T.SETTING, struct.pack("<HBiiiB", store + U.ITEM, 0, 0, 0, 0, 0))
            r(T.SETTING, struct.pack("<HBiiiB", store + U.ITEM, 1, s[0], s[1], s[2], 0))
        elif m == T.SUBSCRIBE:
            self.meters = self.meters or p[0] == U.Stream.METERS
            self.subs[p[0]] = p[1]
            r(T.SUBSCRIBED, p)
        elif m == T.PTT:
            if p[0]:
                was = self.tx
                if self.tx and self.src == "link":
                    self.last_ptt = self.clock()
                elif self.key("link"):
                    r(T.PTT_STATE, bytes([1, 0, 0]))
                elif not was:
                    r(T.PTT_STATE, bytes([0, 1, 50 if self.settings[169][0] else 51]))
            elif self.unkey("link"):
                r(T.PTT_STATE, bytes([0, 0, 0]))
        elif m == U.KEY_LIST:
            r(U.KEY_LIST, bytes([0]))
        elif m == U.LOG_GET and (self.log_error or not self.caps >> 7 & 1):
            r(T.ERROR, bytes([1, m, seq, 0]))      # the glue's unknown type (pmr171_oproto_glue.c:1291)
        elif m == U.LOG_GET:
            for i in range(2):
                r(U.LOG_REC, struct.pack("<I", i))
            r(U.LOG_END, b"")
        elif m == T.PING:
            r(T.PONG, p[:4])
        elif m == T.MENU_READ:
            first, count = struct.unpack_from("<HH", p)
            last = min(first + count, 40)
            for i in range(first, last):
                r(U.MENU_ITEM, struct.pack("<HHBBB", 0x1000 + i, 0, 1, 0, 1) + b"x")
            r(U.MENU_END, struct.pack("<H", last + ("menu_next_off" in self.faults)))
        elif m == U.SET_DESC:
            item, frm = struct.unpack_from("<HH", p)
            choices, step = {U.ITEM + 375: (6, 1), U.ITEM + 488: (0, 2)}.get(item, (0, 0))
            r(U.SET_DESC_R, struct.pack("<HHHi", item, frm, choices, step) + b"\x00\x04help"
              + b"\x04Slow" * choices)
        elif m == U.SET_STEP:
            store, steps = struct.unpack_from("<Hb", p)
            s = self.settings[store - U.ITEM]
            step = (2 if store - U.ITEM == 488 else 1) * (2 if "step_double" in self.faults else 1)
            s[0] = min(s[2], max(s[1], s[0] + steps * step))
            r(T.SETTING, struct.pack("<HBiiiB", store, 1, s[0], s[1], s[2], 0))
        elif m == U.TIME_SET:
            if not self.control and "time_set_listen" not in self.faults:
                r(T.ERROR, bytes([6, m, seq, 0]))
            elif self.control:
                self.time_set = struct.unpack("<QH", p)
        elif m == U.CHAN_INFO_GET:
            r(U.CHAN_INFO, struct.pack("<HBBI", 20, 16, 0, sum(1 << t for t in (1, 2, 3, 8, 12))) + bytes(20))
        elif m == U.CHAN_READ:
            first, count = struct.unpack_from("<HH", p)
            for i in range(first, min(first + count, 20)):
                r(U.CHAN, self.chan(i))
            r(U.CHAN_END, struct.pack("<H", min(first + count, 20)))
        elif m == U.MEM_GET:
            r(U.MEM, self.mem(struct.unpack_from("<H", p)[0]))
        elif m == U.MEM_SET:
            i, flags, rx, tx, mode, tone, nl = struct.unpack_from(U.MEM_FMT, p)
            if flags & 1:
                self.chans[i] = [rx, tx, mode, bytes(p[15:15 + nl]), 0]
            else:
                self.chans.pop(i, None)
            r(U.MEM, self.mem(i))
        elif m == U.CHAN_SET:
            i, tags = U.chan_tags(p)
            if 1 in tags and int.from_bytes(tags[1], "little") == 0:
                if "chan_no_clear" not in self.faults:
                    self.chans.pop(i, None)
            else:
                c = self.chans.get(i, [0, 0, 6, b"", 0])
                for t, k in ((1, 0), (2, 1)):
                    if t in tags:
                        c[k] = int.from_bytes(tags[t], "little")
                c[2], c[3], c[4] = tags.get(3, bytes([c[2]]))[0], tags.get(8, c[3]), tags.get(12, bytes([c[4]]))[0]
                self.chans[i] = c
            r(U.CHAN, self.chan(i))
        elif m == T.BYE:
            self.unkey("link")

    def close(self):
        if self.link_mode:
            self.unkey("link")
            self.drop_cat = self.drop_after_link
        elif self.cat_close_unkeys:
            self.unkey("cat")
        self.link_mode, self.meters, self.out, self.cat_buf = False, False, bytearray(), b""
        self.subs, self.control = {}, False
        self.dec = U.rx.Decoder()


class FakePort:
    def __init__(self, radio):
        if radio.clock() < radio.down_until:
            raise FileNotFoundError("the port is gone (the radio restarts)")
        self.r = radio

    def write(self, data):
        self.r.write(bytes(data))

    def read(self, timeout):
        self.r.tick()
        if not self.r.out:
            self.r.clock.now += max(timeout, 0.001)
            self.r.tick()
        out, self.r.out = bytes(self.r.out), bytearray()
        return out

    def close(self):
        self.r.close()


class FakeProbe:
    def __init__(self, radio):
        self.r = radio

    @property
    def steps(self):                  # what the image's ELF gives (Probe.steps)
        return self.r.top

    def read(self, name, timeout=None):
        self.r.__dict__.setdefault("probe_reads", []).append((name, timeout))
        return {"txrx": int(self.r.tx), "step": self.r.top - self.r.step, "dial": self.r.fa + self.r.dial_off,
                "split": 0x80 if self.r.split else 0, "mode": 0,
                "tune": self.r.top - getattr(self.r, "pre_tune_step", 1)}[name]

    def band_memory(self, band):
        return self.r.band_mem[band]

    def reset(self):
        r = self.r
        r.resets, r.tx, r.stuck = r.resets + 1, False, set()
        r.down_until = r.clock() + (1e9 if r.never_back else 5.0)

    def txlast(self):
        r = self.r
        w = [0x54584C32, r.keyups, r.txl_hz, r.keyed_ms] + [0] * 11
        w[11] = int(r.tx) | r.reason << 8
        return w


@pytest.fixture
def rig(tmp_path):
    clock = Clock()
    radio = FakeRadio(clock)

    def run(*argv, probe=True):
        out = io.StringIO()
        code = U.main(list(argv) + ["--run", str(tmp_path / "run"), "--port", "fake"],
                      opener=lambda path: FakePort(radio), clock=clock, sleep=clock.sleep, out=out,
                      probe=FakeProbe(radio) if probe else None, rig_run=radio.rigctl_rx)
        return code, out.getvalue()
    return radio, run


# --- the allowlists
@pytest.mark.parametrize("cmd,data", [(0x0C, b"\x00"), (0x67, b"\x01"), (0x40, b"\x01"), (0x34, b"\x01"),
                                      (0x54, b"\x01"), (0x55, b"\x01"), (0x64, b"\x02"), (0x2C, b"\x00"),
                                      (0x07, b"\x00"), (0x00, b""), (0x21, b"\x02")])
def test_cat_guard_refuses(cmd, data):
    with pytest.raises(U.Refused):
        U.cat_guard(U.cat_frame(cmd, data), tx=False)


def test_cat_guard_tx_and_unkey():
    assert U.cat_guard(U.cat_frame(0x07, b"\x01"), tx=False) == 0x07
    assert U.cat_guard(U.cat_frame(0x07, b"\x00"), tx=True) == 0x07
    for cmd, data in ((0x0C, b"\x00"), (0x67, b"\x01"), (0x55, b"\x01")):
        with pytest.raises(U.Refused):
            U.cat_guard(U.cat_frame(cmd, data), tx=True)


def test_link_and_rig_guards():
    for m, p in ((T.KEY_SET, b"\x00" * 4), (T.UPDATE_BEGIN, b"\x00" * 8), (T.SET_VALUE, struct.pack("<Hi", U.ITEM + 433, 1)),
                 (T.SET_VALUE, struct.pack("<Hi", U.ITEM + 506, 1)), (T.SET_STEP, b"\x00\x00\x01"), (T.KEY, b"\x00\x00\x00")):
        with pytest.raises(U.Refused):
            U.link_guard(U.frame(m, 1, p), tx=True)
    with pytest.raises(U.Refused):
        U.link_guard(U.frame(T.PTT, 1, b"\x01"), tx=False)
    assert U.link_guard(U.frame(T.PTT, 1, b"\x00"), tx=False) == T.PTT
    with pytest.raises(U.Refused):
        U.rig_guard(["set_powerstat", "0"], tx=True)
    with pytest.raises(U.Refused):
        U.rig_guard(["T", "1"], tx=False)
    with pytest.raises(U.Refused):
        U.raw_guard(U.cat_frame(0x0C, b"\x00")[:-1])
    U.rig_guard(["F", "7074000", "M", "USB", "0", "T", "0"], tx=False)


def test_level_and_tuner_guards():
    for args in (["L", "AF", "0.5"], ["L", "RFPOWER", "1.5"], ["L", "RFPOWER", "0"], ["L", "RFPOWER", "-0.1"],
                 ["l", "KEYSPD"], ["U", "TUNER", "2"], ["U", "NB", "1"], ["u", "NB"], ["G", "TUNE"]):
        with pytest.raises(U.Refused):
            U.rig_guard(args, tx=True)
    U.rig_guard(["l", "RAWSTR", "l", "SWR", "L", "RFPOWER", "0.05", "u", "TUNER"], tx=False)
    U.rig_guard(["U", "TUNER", "1"], tx=True)         # a press needs --tx now (it was let through without)
    for cmd, data in ((0x27, b""), (0x53, b""), (0x66, b""), (0xF0, b""), (0x02, b"\x02"), (0x03, b""), (0x04, b""),
                      (0x05, b"\x01"), (0x11, b"\x14"), (0x12, b"\x14")):
        assert U.cat_guard(U.cat_frame(cmd, data), tx=False) == cmd
    for cmd, data in ((0x27, b"\x01"), (0x53, b"\x01"), (0x02, b"\x03"), (0x03, b"\x00"), (0x05, b"\x00"), (0x21, b"\x02")):
        with pytest.raises(U.Refused):
            U.cat_guard(U.cat_frame(cmd, data), tx=False)


@pytest.mark.parametrize("row", ["R10", "R12", "R13", "R14", "R15"])   # R11: a TX row (test_R11_*)
def test_level_rows_pass(rig, row):
    radio, run = rig
    radio.nr, radio.step = True, 7
    code, out = run(row, "--paths", "cat,link,rig")
    assert code == 0, out
    assert out.startswith(row + " pass"), out
    assert radio.keyups == 0 and radio.tuner == 1 and radio.step == 7 and radio.nr
    assert not any(k == "cat" and (m in (0x00, 0x0C) or m == 0x21 and p[:1] == b"\x02") for k, m, p in radio.sent)


@pytest.mark.parametrize("ident", [None, b""])
def test_R11_skips_without_identify(krig, ident):
    radio, run = krig
    _r11_rig(radio)
    radio.ident = ident                      # radio-rx-6: usb-rerun-22dec gave 0xF0 no answer
    if ident is None:
        on_cat = radio.on_cat
        radio.on_cat = lambda cmd, d: None if cmd == 0xF0 else on_cat(cmd, d)
    code, out = run("R11", "--paths", "cat,link,rig")
    assert code == 4 and out.startswith("R11 skipped: no answer to CAT 0xF0"), out
    assert not any(m == 0x21 for k, m, p in radio.sent if k == "cat") and radio.tuner == 1


def test_mic_gain_ends_and_R12_in_fm(rig):
    assert [U.level_read(0x0F, d) for d in (0, 1, 2, 50, 99, 100, 101)] == [2, 2, 2, 50, 99, 99, 99]
    radio, run = rig
    radio.ma, radio.filt = U.CAT_READS.get(U.CAT_FM, U.CAT_FM), 1   # radio-rx-6: FM, path 1
    code, out = run("R12", "--paths", "cat,link,rig")
    assert code == 0 and out.startswith("R12 pass"), out
    assert radio.filt == 1 and not radio.nr


@pytest.mark.parametrize("fault", ["smeter", "bfm_acts"])   # R11's: test_R11_catches_faults
def test_level_rows_catch_faults(rig, fault):
    radio, run = rig
    row = {"smeter": "R10", "blind_tuner": "R11", "no_bit": "R11", "bfm_acts": "R12"}[fault]
    if fault == "smeter":
        radio.smeter = 0x85                  # a TX bit in receive
    elif fault == "blind_tuner":
        radio.blind_tuner = True             # the old driver: radio-hamlib-1 row 8's inversion
    elif fault == "no_bit":
        radio.ident = b"OPMR\x00"            # answers, but layout 0: no tuner bit
    else:
        on_cat = radio.on_cat

        def acts(cmd, d):
            if cmd == 0x05:
                radio.fa += 1000
            return on_cat(cmd, d)
        radio.on_cat = acts
    code, out = run(row, "--paths", "cat,link,rig")
    assert code != 0 and out.startswith(row + " FAIL"), out
    assert radio.keyups == 0 and radio.tuner == 1


# --- receive rows on the fake radio
@pytest.mark.parametrize("argv", [["R1", "--points", "4"], ["R2"], ["R3", "--count", "2"], ["R4"], ["R7"], ["R8"], ["R5"], ["R6"], ["L4", "--count", "4"],
                                  ["L1", "--count", "6"], ["L2"], ["L2", "--count", "350"], ["L3", "--count", "6"], ["L6"],
                                  ["L7", "--count", "20"], ["L8", "--secs", "5"]])
def test_receive_rows_pass(rig, argv):
    radio, run = rig
    code, out = run(*argv, "--paths", "cat,link")
    assert code == 0, out
    assert out.startswith(argv[0] + " pass"), out
    assert radio.keyups == 0
    assert not any(k == "cat" and m in (0x00, 0x0C) or k == "link" and m == T.PTT for k, m, _ in radio.sent)


def test_r2_cw_side_kept_fails(rig):
    radio, run = rig
    radio.cw_side = True
    code, out = run("R2", "--paths", "cat")
    assert code == 1 and "FAIL" in out


@pytest.mark.parametrize("region", [0, 2])
def test_r7_regional_needs_region(rig, region, tmp_path):
    radio, run = rig
    radio.settings[433][0] = region
    code, out = run("R7", "--paths", "link")
    assert code == 0, out
    csv = next((tmp_path / "run").glob("R7-*.csv")).read_text()
    assert ("refused: no region set" in csv) == (region == 0)
    assert radio.settings[490][0] == 0 and radio.settings[433][0] == region
    assert not any(k == "link" and m == T.SET_VALUE and p[:2] == bytes([0xB1, 0x41]) for k, m, p in radio.sent)


def test_r7_refusal_recorded_and_row_goes_on(rig, tmp_path):
    radio, run = rig
    radio.refuse = {(426, 4)}
    code, out = run("R7", "--paths", "link")
    assert code == 1 and "FAIL" in out
    csv = next((tmp_path / "run").glob("R7-*.csv")).read_text()
    assert "auto_tune 567 restored" in csv and radio.settings[426][0] == 3


@pytest.mark.parametrize("gap,code", [(None, 0), ((5.0, 8.0), 1)])
def test_r9_streams(rig, gap, code):
    radio, run = rig
    radio.gap = gap and (radio.clock() + gap[0], radio.clock() + gap[1])
    got, out = run("R9", "--secs", "20", "--paths", "link")
    assert got == code, out
    assert sum(k == "link" and m == T.SUBSCRIBE and p[1] == 0 for k, m, p in radio.sent) == 3   # each unsubscribed


def test_receive_row_mismatch_fails(rig):
    radio, run = rig
    radio.dial_off = 10
    code, out = run("R1", "--points", "2", "--paths", "cat")
    assert code == 1 and "FAIL" in out


def test_not_yet_and_t5(rig):
    _, run = rig
    assert run("L5")[0] == 3
    code, out = run("T5", "--tx")
    assert code == 3 and "refused" in out


# --- TX rows: the refusals
def test_tx_row_needs_tx_flag(rig):
    radio, run = rig
    radio.settings[169][0] = 0
    code, out = run("T2", "--paths", "link")
    assert code == 3 and "--tx" in out
    assert radio.keyups == 0 and not any(m == T.PTT for _, m, _ in radio.sent)


def test_tx_row_needs_probe(rig):
    radio, run = rig
    radio.settings[169][0] = 0
    code, out = run("T2", "--paths", "link", "--tx", probe=False)
    assert code == 3 and "--elf" in out and radio.keyups == 0


def test_tx_row_refuses_timer_off(rig):
    radio, run = rig
    radio.settings[169][0], radio.settings[437][0] = 0, 61
    code, out = run("T2", "--paths", "link", "--tx")
    assert code == 3 and "TX timer" in out and radio.keyups == 0


def test_tx_row_refuses_readback_mismatch(rig):
    radio, run = rig
    radio.settings[169][0], radio.dial_off = 0, 500
    code, out = run("T2", "--paths", "cat", "--tx")
    assert code == 3 and "probe dial" in out and radio.keyups == 0


def test_tx_row_refuses_short_gap(rig):
    radio, run = rig
    assert run("T2", "--paths", "cat", "--tx", "--gap", "5")[0] == 3


# --- TX rows on the fake radio
@pytest.mark.parametrize("path", ["link", "cat", "rig"])
def test_t2_keys_and_unkeys(trig, path):
    radio, run = trig
    radio.settings[169][0] = 0
    code, out = run("T2", "--paths", path, "--tx", "--count", "2")
    assert code == 0, out
    assert radio.keyups == 2 and not radio.tx and radio.txl_hz == 7165000


def test_t1_lock_on_nothing_keys(trig):
    radio, run = trig
    radio.settings[169][0] = 1
    code, out = run("T1", "--paths", "cat,link", "--tx", "--count", "2")
    assert code == 0, out
    assert radio.keyups == 0


def test_t1_lock_failed_stops(trig):
    radio, run = trig
    real = radio.key
    radio.settings[169][0] = 1
    radio.key = lambda src: (radio.settings.__setitem__(169, [0, 0, 1]), real(src))[1] if src == "cat" else False
    code, out = run("T1", "--paths", "cat,link", "--tx", "--count", "1")
    assert code == 2 and not radio.tx


def test_failed_unkey_sends_every_path(trig):
    radio, run = trig
    radio.settings[169][0] = 0
    radio.stuck = {"cat"}
    code, out = run("T2", "--paths", "cat", "--tx", "--count", "1")
    assert code == 2 and "STOPPED" in out and "OFF" in out
    assert not radio.tx
    assert any(k == "link" and m == T.PTT and p == b"\x00" for k, m, p in radio.sent)


def test_failed_unkey_everywhere_is_loud(trig, capsys):
    radio, run = trig
    radio.settings[169][0] = 0
    radio.stuck = {"cat", "link", "lapse", "timer"}
    code, out = run("T2", "--paths", "cat", "--tx", "--count", "1")
    assert code == 2 and "CHECK THE RADIO NOW" in out
    assert "!!! STOP" in capsys.readouterr().err


@pytest.mark.parametrize("case,code", [("repeats", 0), ("close", 0), ("cat", 0)])
def test_t3_link_loss(trig, case, code):
    radio, run = trig
    radio.settings[169][0] = 0
    got, out = run("T3", "--paths", "cat,link", "--tx", "--case", case, "--hold", "3")
    assert got == code, out
    assert not radio.tx


def test_t3_cat_close_not_unkeyed_is_recorded(trig):
    radio, run = trig
    radio.settings[169][0], radio.cat_close_unkeys = 0, False
    code, out = run("T3", "--paths", "cat,link", "--tx", "--case", "cat", "--hold", "3")
    assert "NOT by itself" in out and not radio.tx


def test_t4_refused_past_the_bounded_key_down(trig):
    radio, run = trig        # was test_t4_tx_timer: a 40 s key-up, past the 3-5 s every keyed row keeps to now
    code, out = run("T4", "--paths", "link", "--tx")
    assert code == 3 and radio.keyups == 0, out


# --- CAT rows against tools/catsim (the firmware's own CAT code on a pty)
@pytest.fixture
def catsim(tmp_path):
    if not os.access(CATSIM, os.X_OK):
        pytest.skip("firmware/build/catsim not built (make -C firmware build/catsim)")
    p = subprocess.Popen([CATSIM, "60"], stdin=subprocess.DEVNULL, stdout=subprocess.PIPE,
                         stderr=open(tmp_path / "sim.log", "w"), text=True)
    line = p.stdout.readline().split()
    assert line[0] == "PTY"
    yield line[1]
    p.terminate()
    p.wait(timeout=5)


@pytest.mark.parametrize("argv", [["R2"], ["R3", "--count", "2"], ["L2"], ["L6"], ["L7", "--count", "20"],
                                  ["R1", "--points", "3"], ["L4", "--count", "3"]])
def test_catsim_cat_rows(catsim, tmp_path, argv):
    out = io.StringIO()
    code = U.main(argv + ["--run", str(tmp_path / "run"), "--port", catsim, "--paths", "cat"], out=out)
    assert code == 0, out.getvalue()


def test_catsim_rig_path(catsim, tmp_path):
    if not U.shutil.which("rigctl"):
        pytest.skip("no rigctl")
    out = io.StringIO()
    code = U.main(["R1", "--points", "2", "--run", str(tmp_path / "run"), "--port", catsim, "--paths", "cat,rig"],
                  out=out)
    assert code == 0, out.getvalue()


# --- the probe: run.py symbol's lines to a field's value, and a failed read stops the row
class _Swd:
    @staticmethod
    def nm_symbol(elf, sym):
        return {"ts": 0x24009000, "df": 0x2400BD00}[sym], 0x800, 0


def _probe(stdout, code=0):
    calls = []

    def run(argv, **kw):
        calls.append(argv)
        return subprocess.CompletedProcess(argv, code, stdout=stdout)
    p = U.Probe.__new__(U.Probe)
    p.elf, p.run, p.swd, p.base = "x.elf", run, _Swd, {}
    p.addr = {"txrx": (0x2400938A, 1), "dial": (0x2400BD38, 4), "step": (0x2400940C, 1)}
    return p, calls


def test_probe_field_from_symbol_lines():
    p, calls = _probe("symbol: ts+0x388 at 0x24009388, 1 words\n+388: 00010000\n")
    assert p.read("txrx") == 1                       # byte 2 of the word at ts+0x388
    assert calls[0][calls[0].index("--offset") + 1] == "0x388" and calls[0][-1] == "1"
    p, _ = _probe("+038: 006d5390\n")
    assert p.read("dial") == 7164816


def test_probe_failed_read_stops():
    p, _ = _probe("openocd: no device\n", code=1)
    with pytest.raises(U.Stop):
        p.read("txrx")


# --- usb-run-3: R5, R6, R8's channel and key reads, L4, L5, the reset backstop, run.py's reset-run row
def test_level_model():
    assert [U.level_read(0x16, d) for d in (0, 1, 2, 5, 6, 9)] == [1, 1, 2, 5, 0, 0]     # AGC: OFF reads 0
    assert [U.level_read(0x20, d) for d in (0, 1, 3, 20, 21)] == [4, 5, 15, 100, 100]   # peak: Hz / 50
    assert U.level_read(0x13, 90, ab=1) == 48 and U.level_read(0x13, 90) == 90         # RF gain: B is 0-48
    assert [U.level_read(0x2F, d) for d in (0, 1, 2, 3)] == [1, 2, 0, 0]               # key mode reads 1, 2, 0
    assert all(U.level_read(c, U.level_wire(c, b)) == b for c, b in ((0x16, 0), (0x16, 3), (0x20, 15), (0x2F, 0),
                                                                     (0x31, 75), (0x0E, 23)))
    assert [U.level_read(0x24, d) for d in (0, 1, 30, 31, 32)] == [1, 1, 30, 31, 30]   # 31 off, 32 the stock's 30
    assert [U.level_read(0x23, d) for d in (0, 1, 20, 21)] == [1, 1, 20, 20]          # REF reads back as set
    assert U.sample(0, 29) == list(range(30)) and len(U.sample(0, 30)) == 20 and len(U.sample(0, 200)) == 20 and U.sample(5, 48)[-1] == 48


def test_r5_wrong_readback_fails(rig):
    radio, run = rig
    radio.level_fault = True
    code, out = run("R5", "--paths", "cat")
    assert code == 1 and out.startswith("R5 FAIL"), out


def test_r8_channel_and_key_reads(rig):
    radio, run = rig
    code, out = run("R8", "--paths", "cat,link")
    assert code == 0, out
    assert sum(k == "cat" and m == 0x41 for k, m, _ in radio.sent) == 10
    assert any(k == "link" and m == U.KEY_LIST for k, m, _ in radio.sent)
    assert any(k == "link" and m == U.LOG_GET for k, m, _ in radio.sent)


@pytest.mark.parametrize("caps,log_error,code", [(0x3F9FFE7F, False, 0), (0xFFFFFFFF, True, 1)])
def test_r8_log_get_error_1_needs_cap_bit_7_clear(rig, tmp_path, caps, log_error, code):
    radio, run = rig
    radio.caps, radio.log_error = caps, log_error
    got, out = run("R8", "--paths", "cat,link")
    assert got == code, out
    csv = next((tmp_path / "run").glob("R8-*.csv")).read_text()
    assert "ERROR code 1 to 0x" in csv and ("no log: cap bit 7 clear" in csv) == (code == 0)


@pytest.mark.parametrize("drops,code,seen", [(0, 0, ""), (1, 0, "answered on try 2"), (9, 1, "no answer in 5 tries")])
def test_cat_after_link_session_retried(rig, tmp_path, drops, code, seen):
    radio, run = rig
    radio.drop_after_link = drops
    got, out = run("R6", "--paths", "cat,link")
    assert got == code, out
    csv = next((tmp_path / "run").glob("R6-*.csv")).read_text()
    assert (seen in csv) if seen else "after a link session" not in csv
    if code == 0:                              # RIT and XIT d0 0 each reached the radio once
        assert sum(k == "cat" and m in (0x29, 0x2A) and p == b"\x00" for k, m, p in radio.sent) == 2


def test_new_guards():
    for out in (U.cat_frame(0x41, b"\x00"), U.cat_frame(0x44, b"\x00\x01\x02"), U.cat_frame(0x40, b"\x00\x01")):
        with pytest.raises(U.Refused):
            U.cat_guard(out, tx=True)
    assert U.cat_guard(U.cat_frame(0x41, b"\x00\x01"), tx=False) == 0x41
    for m, p in ((U.KEY_LIST, b"\x00"), (U.LOG_GET, b"\x00" * 5)):
        with pytest.raises(U.Refused):
            U.link_guard(U.frame(m, 1, p), tx=True)
    assert U.link_guard(U.frame(T.SET_VALUE, 1, struct.pack("<Hi", U.ITEM + 376, 0)), tx=False) == T.SET_VALUE


def test_l5_reset_and_back(rig):
    radio, run = rig
    code, out = run("L5", "--reset", "--paths", "cat,link")
    assert code == 0, out
    assert radio.resets == 1


def test_l5_not_back_fails(rig):
    radio, run = rig
    radio.never_back = True
    code, out = run("L5", "--reset", "--paths", "cat")
    assert code == 1 and radio.resets == 1, out


def test_l5_needs_reset_and_probe(rig):
    radio, run = rig
    assert run("L5")[0] == 3
    assert run("L5", "--reset", probe=False)[0] == 3
    assert radio.resets == 0


def test_reset_only_after_every_unkey_failed(trig):
    radio, run = trig
    radio.settings[169][0] = 0
    code, out = run("T2", "--paths", "cat", "--tx", "--reset", "--count", "1")
    assert code == 0 and radio.resets == 0, out
    radio.stuck = {"cat", "link", "lapse", "timer"}
    code, out = run("T2", "--paths", "cat", "--tx", "--reset", "--count", "1")
    assert code == 2 and radio.resets == 1 and not radio.tx, out


def test_run_py_reset_run_row():
    import sys
    sys.path.insert(0, os.path.join(REPO, "tools", "swd"))
    import txrows
    R = txrows.run
    assert "reset-run" in R.RESET_ROWS
    R.check_ops("reset-run", R.RESET_RUN_CMDS)
    with pytest.raises(R.Refused):
        R.check_ops("reset-run", ["init", "reset halt", "shutdown"])


# --- row X: own TX keyed by Hamlib, watched by the probe (fake radio, fake rigctl, the probe's watch faked)
RIG_NAMES = {v: k for k, v in U.RIG_MODES.items()}


class XRadio(FakeRadio):
    def __init__(self, clock):
        super().__init__(clock)
        self.settings[169][0], self.settings[433][0] = 0, 1
        self.prange, self.swr, self.pa, self.mv, self.fwd, self.flags_x = 0, 1.2, 30, 13000, 4.0, 0
        self.swr_trips, self.events, self.bad_read, self.rig_cmds, self.key_at = 0, [], False, [], []

    def key(self, src):
        ok = super().key(src)
        if ok:
            self.flags_x = 0
            self.key_at.append(self.clock())
            if self.swr_trips:
                self.swr_trips -= 1
                self.events.append((0.3, lambda r: (r.unkey("swr", reason=1), setattr(r, "flags_x", 4))))
        return ok

    def on_cat(self, cmd, d):
        if cmd == 0x28:
            self.step = U.cat_power_step(self.prange, d[0])     # the firmware's map, not the base fake's
            return self.cat_reply(cmd, d)
        return super().on_cat(cmd, d)

    def rigctl(self, argv, **kw):
        args, out, i = argv[7:], [], 0
        self.rig_cmds.append(args)
        while i < len(args):
            c = args[i]
            if c == "F":
                self.fa, i = int(args[i + 1]), i + 2
            elif c == "M":
                self.ma, i = U.RIG_MODES[args[i + 1]], i + 3
            elif c == "f":
                out, i = out + [str(self.fa)], i + 1
            elif c == "m":
                out, i = out + [RIG_NAMES.get(self.ma, "USB"), "15000"], i + 1
            elif c == "T":
                self.key("rig") if args[i + 1] == "1" else self.unkey("rig")
                i += 2
            elif c == "t":
                out, i = out + [str(int(self.tx))], i + 1
            else:
                raise AssertionError(c)
        self.clock.now += 0.1
        return subprocess.CompletedProcess(argv, 0, "\n".join(out) + "\n", "")


class XWatch:
    def __init__(self, r):
        self.r = r

    def next(self, timeout):
        r = self.r
        r.clock.now += 0.1
        r.tick()
        el = r.clock() - r.since if r.tx else None
        for ev in list(r.events):
            if el is not None and el >= ev[0]:
                r.events.remove(ev)
                ev[1](r)
        if r.bad_read and r.tx:
            raise U.Stop("a failed probe read: openocd reported an error or a word was missing")
        w = [0x54584C33, r.keyups, r.txl_hz, r.keyed_ms, int(r.fwd * 1000), 0, int(r.swr * 100)] + [0] * 8
        w[11], w[12] = int(r.tx) | r.reason << 8 | r.flags_x, (r.pa & 0xFFFF) << 16 | (r.pa & 0xFFFF)
        v = {"txrx": int(r.tx), "step": 25 - r.step, "dial": r.fa + r.dial_off,
                           "mode": 5 if r.ma == 6 else r.ma, "swr": r.swr, "fwd": r.fwd if r.tx else 0.0, "pa": r.pa,
                           "pa_known": 1, "volts": r.mv // 10, "range": r.prange, "txl": w}
        for k in (U.X_OPTIONAL if getattr(r, "no_live", False) else ()):
            del v[k]                                  # an image without them: txlast's words
        return r.clock(), v

    def close(self):
        hook = getattr(self.r, "close_hook", None)
        if hook is not None and self.r.keyups:     # a close after a key-up: the test's hang or failure
            hook()


class XProbe(FakeProbe):
    def plans(self):
        return {1: [(7000000, 7200000, "40 m"), (14000000, 14350000, "20 m")], 2: [], 3: [], 4: [], 5: []}

    def watch(self, cap_s, clock=None):
        return XWatch(self.r)


@pytest.fixture
def xrig(tmp_path):
    clock = Clock()
    radio = XRadio(clock)

    def run(*argv, tx=True):
        out = io.StringIO()
        code = U.main(["X", "--run", str(tmp_path / "run"), "--port", "fake", "--gap-file", str(tmp_path / "gap")] + (["--tx"] if tx else []) + list(argv),
                      opener=lambda path: FakePort(radio), clock=clock, sleep=clock.sleep, out=out,
                      probe=XProbe(radio), rig_run=radio.rigctl, wall=clock, boot=clock)
        return code, out.getvalue()
    return radio, run


def x_keyups(tmp_path):
    import csv
    import glob
    (f,) = glob.glob(str(tmp_path / "run" / "X-*-keyups.csv"))
    return list(csv.DictReader(open(f)))


def test_x_one_keyup_and_only_allowed_frames(xrig, tmp_path):
    radio, run = xrig
    code, out = run("--secs", "3")
    assert code == 0, out
    assert radio.keyups == 1 and not radio.tx and radio.txl_hz == 7165000 and radio.ma == 6
    assert radio.settings[437][0] == 40 and radio.step == 1
    rows = x_keyups(tmp_path)
    assert len(rows) == 1 and rows[0]["band"] == "40m" and rows[0]["stop"] == "" and rows[0]["tries"] == "1"
    assert list(rows[0]) == U.X_COLS
    for kind, m, p in radio.sent:
        if kind == "cat":
            assert m in (0x0B, 0x28) or (m == 0x07 and p[:1] == b"\x01"), hex(m)
        else:
            assert not (m == T.PTT and p[:1] == b"\x01")
            assert m != T.SET_VALUE or struct.unpack_from("<H", p)[0] == U.ITEM + 437
    assert ["T", "1"] in radio.rig_cmds and ["T", "0"] in radio.rig_cmds
    assert all(a[0] in "FfT" for a in radio.rig_cmds)


def test_x_cat_list_refuses_keyups_even_with_tx(xrig):
    radio, _ = xrig
    c = U.Cat(FakePort(radio), True, only=U.X_CAT)
    for cmd, d in ((0x00, b""), (0x07, b"\x00"), (0x21, b"\x02"), (0x0A, b"\x06\xff")):
        with pytest.raises(U.Refused):
            c.send(cmd, d)
    assert radio.keyups == 0


@pytest.mark.parametrize("setup,argv", [
    (None, ["--no-tx"]), ({169: 1}, []), ({426: 0}, []), ({433: 0}, []), ({433: 2}, []),
    (None, ["--bands", "40m=7300000"]), (None, ["--bands", "20m"]), (None, ["--gap", "29"]), (None, ["--secs", "6"]),
    (None, ["--secs", "2"]), (None, ["--max-step", "26"]), (None, ["--tot", "39"]), (None, ["--tot", "61"]),
    (None, ["--paths", "cat,link"])])
def test_x_refusals(xrig, setup, argv):
    radio, run = xrig
    for k, v in (setup or {}).items():
        radio.settings[k][0] = v
    tx = "--no-tx" not in argv
    code, out = run(*[x for x in argv if x != "--no-tx"], tx=tx)
    assert code == 3, out
    assert radio.keyups == 0 and not any(k == "cat" and m == 0x28 for k, m, _ in radio.sent)


STOPS = {"swr": (1.5, lambda r: setattr(r, "swr", 3.5)), "pa": (1.5, lambda r: setattr(r, "pa", 50)),
         "volts": (1.5, lambda r: setattr(r, "mv", 11400)), "read": (1.5, lambda r: setattr(r, "bad_read", True)),
         "panel": (1.5, lambda r: setattr(r, "dial_off", 1000)), "step": (1.5, lambda r: setattr(r, "step", 5)),
         "self-unkey": (1.5, lambda r: r.unkey("panel")), "trip": (1.5, lambda r: r.unkey("heat", reason=3)),
         "early-other-trip": (0.3, lambda r: r.unkey("bat", reason=4)), "refused": (0.0, lambda r: r.unkey("policy"))}


@pytest.mark.parametrize("case", list(STOPS) + ["stuck"])
def test_x_stops_and_unkeys(xrig, tmp_path, case, capsys):
    radio, run = xrig
    if case == "stuck":
        radio.stuck = {"rig"}
    elif case.endswith("-txlast"):
        radio.no_live = True
        radio.events.append(STOPS[case.split("-")[0]])
    else:
        radio.events.append(STOPS[case])
    code, out = run()
    assert code == 2, out
    assert not radio.tx
    assert "!!! STOP X" in capsys.readouterr().err
    rows = x_keyups(tmp_path)
    assert rows[-1]["stop"] and "unkey sent on every path, probe reads TX OFF" in rows[-1]["stop"]
    assert any(k == "cat" and m == 0x07 and p[:1] == b"\x01" for k, m, p in radio.sent)


def test_x_swr_trip_retries_then_keys(xrig, tmp_path):
    radio, run = xrig
    radio.swr_trips = 2
    code, out = run()
    assert code == 0, out
    rows = x_keyups(tmp_path)
    assert [r["tries"] for r in rows] == ["1", "2", "3"] and rows[2]["stop"] == ""
    assert "keying again" in rows[0]["stop"] and rows[0]["reason"] == "1"
    assert radio.key_at[1] - radio.key_at[0] < 30 and radio.keyups == 3


def test_x_no_match_goes_to_next_band_after_the_gap(xrig, tmp_path):
    radio, run = xrig
    radio.swr_trips = 3
    code, out = run("--bands", "40m,20m=14250000")
    assert code == 0, out
    assert "no match on 40m" in out
    rows = x_keyups(tmp_path)
    assert [(r["band"], r["tries"]) for r in rows] == [("40m", "1"), ("40m", "2"), ("40m", "3"), ("20m", "1")]
    assert "no match" in rows[2]["stop"] and radio.txl_hz == 14250000
    assert radio.key_at[3] - radio.key_at[2] >= 30


def test_x_steps_go_up_one_per_keyup(xrig, tmp_path):
    radio, run = xrig
    code, out = run("--max-step", "3", "--tot", "60")
    assert code == 0, out
    assert [r["step"] for r in x_keyups(tmp_path)] == ["1", "2", "3"] and radio.settings[437][0] == 60
    assert all(b - a >= 30 for a, b in zip(radio.key_at, radio.key_at[1:]))


def test_x_power_step_map():
    assert [U.x_d0(0, s) for s in (1, 2, 3, 25)] == [0, 10, 15, 100]
    assert U.x_d0(1, 2) == 10 and U.cat_power_step(1, 100) == 25
    with pytest.raises(U.Refused):
        U.x_d0(1, 3)


class _Popen:
    def __init__(self, lines):
        self.stdout, self.argv = iter(lines), None

    def __call__(self, argv, **kw):
        self.argv = argv
        return self

    def poll(self):
        return 0

    def wait(self, timeout=None):
        return 0

    def kill(self):
        pass


def test_watch_reads_passes_and_stops_on_error():
    txl = " ".join("%08x" % i for i in range(8)), " ".join("%08x" % i for i in range(8, 15))
    good = ["Info : connected", "ux", "0x24000100: 00000100", "0x24000200: 40600000", "0x24000204: fffe0000",
            "0x24000300: " + txl[0], "0x24000320: " + txl[1], "ux-end"]
    p = _Popen(good + ["ux", "0x24000100: 00000100", "Error: read failed", "ux-end"])
    spans = {"txrx": (0x24000101, 1), "swr": (0x24000200, 4), "pa": (0x24000206, 2), "txl": (0x24000300, 60)}
    w = U.Watch(spans, 2.0, ["-f", "x.cfg"], popen=p, clock=lambda: 5.0)
    assert "mdw 0x24000100 1" in w.loop and "mdw 0x24000300 15" in w.loop and "mdw 0x24000204 1" in w.loop
    assert p.argv[-4:] == ["-c", w.loop, "-c", "shutdown"]
    t, v = w.next(1.0)
    assert v == {"txrx": 1, "swr": 3.5, "pa": -2, "txl": list(range(15))}
    with pytest.raises(U.Stop):
        w.next(1.0)                                   # the pass with openocd's error
    with pytest.raises(U.Stop):
        w.next(1.0)                                   # the session ended
    w.close()
    with pytest.raises(U.Refused):
        U.watch_guard(w.loop.replace("mdw", "mww"))
    with pytest.raises(U.Refused):
        U.watch_guard(w.loop.replace("sleep 100", "reset run"))


def test_x_parse_gdb_lines():
    lines = []
    for i in range(len(U.X_FIELDS)):
        lines += [f"@@{i}", f"${2 * i + 1} = (uint8_t *) 0x{0x24001000 + 4 * i:x} <x>", f"${2 * i + 2} = {4 if i else 1}"]
    lines[1] = "$1 = (uint8_t *) 0x8001000 <flash>"           # not RAM: no address
    lines += ["@@p1", '$40 = {{lo_hz = 7000000, hi_hz = 7200000, name = 0x8012345 "40 m"}, '
              '{lo_hz = 14000000, hi_hz = 14350000, name = 0x8012349 "20 m"}}', "@@p2", "$41 = {}"]
    fields, plans = U.x_parse("\n".join(lines) + "\n")
    assert fields["txrx"] is None and fields["step"] == (0x24001004, 4) and fields["pa"] is None
    pa = list(U.X_FIELDS).index("pa")
    assert U.x_parse("\n".join(lines) + "\n", {"pa": 0x10})[0]["pa"] == (0x24001010 + 4 * pa, 4)
    assert plans[1] == [(7000000, 7200000, "40 m"), (14000000, 14350000, "20 m")] and plans[2] == [] and plans[5] == []


# --- usb-run-3: the image's top power step, and a lost 0x0B reply
def _steps_elf(tmp_path, n, levels_bytes=None):
    """An ELF32 with one PT_LOAD holding pmr171_step_levelsInfo {levels, n}, and the symbols nm would give."""
    base, info_at, lev_at = 0x08000000, 0x08000100, 0x08000200
    body = bytearray(0x400)
    struct.pack_into("<II", body, 0x100, lev_at, n)
    hdr = bytearray(52)
    hdr[:6] = b"\x7fELF\x01\x01"
    struct.pack_into("<I", hdr, 28, 52)
    struct.pack_into("<HH", hdr, 42, 32, 1)
    ph = struct.pack("<8I", 1, 84, base, base, len(body), len(body), 5, 4)
    p = tmp_path / f"steps{n}.elf"
    p.write_bytes(bytes(hdr) + ph + bytes(body))
    return str(p), {U.STEPS_SYM: [(info_at, 8)], U.STEPS_LEVELS_SYM: [(lev_at, levels_bytes or n * 8)]}


@pytest.mark.parametrize("n", [25, 30])
def test_steps_top_read_from_the_elf(tmp_path, monkeypatch, n):
    elf, syms = _steps_elf(tmp_path, n)
    monkeypatch.setattr(U, "nm_sized", lambda e: syms)
    assert U.read_steps_top(elf)[0] == n
    assert U.steps_top(elf)[0] == n


@pytest.mark.parametrize("case", ["no nm", "no symbol", "levels size differs"])
def test_steps_top_missing_is_refused(tmp_path, monkeypatch, case):
    elf, syms = _steps_elf(tmp_path, 30, 25 * 8 if case == "levels size differs" else None)
    if case == "no nm":
        syms = {}
    elif case == "no symbol":
        syms = {U.STEPS_LEVELS_SYM: syms[U.STEPS_LEVELS_SYM]}
    monkeypatch.setattr(U, "nm_sized", lambda e: syms)
    assert U.read_steps_top(elf)[0] is None
    with pytest.raises(U.Refused, match="never assumed"):
        U.steps_top(elf)
    out = io.StringIO()
    assert U.main(["R4", "--elf", elf, "--run", str(tmp_path / "run"), "--port", "fake"], out=out) == 3
    assert "never assumed" in out.getvalue()


@pytest.mark.parametrize("top", [25, 30])
def test_r4_steps_follow_the_image(rig, tmp_path, top):
    radio, run = rig
    radio.top = top
    code, out = run("R4", "--paths", "cat,link")
    assert code == 0, out
    csv = next((tmp_path / "run").glob("R4-*.csv")).read_text()
    assert csv.count("step by STATE_SET, STATE") == top
    assert csv.count(f"step, probe {top} - power_level") == top


def test_r4_without_the_image_is_refused(rig):
    radio, run = rig
    code, out = run("R4", "--paths", "cat,link", probe=False)
    assert code == 3 and "never assumed" in out, out


@pytest.mark.parametrize("drops,code,seen", [(1, 1, "answered on a second 0x0B"), (2, 1, "none to a second 0x0B")])
def test_lost_0x0b_reply_recorded(rig, tmp_path, drops, code, seen):
    radio, run = rig
    radio.drop_0b = drops
    got, out = run("R1", "--points", "2", "--paths", "cat,link")
    assert got == code, out
    run_dir = tmp_path / "run"
    csv = next(run_dir.glob("R1-*.csv")).read_text()
    assert seen in csv
    assert ("LinkLost" in out) == (drops == 2), out       # one lost reply no longer ends the row
    frames = next(run_dir.glob("R1-*.frames.jsonl")).read_text()
    assert '"path": "cat", "dir": "out", "cmd": 11' in frames and '"run_t"' in frames


def test_band_span_toggle_restored_and_guarded(rig):
    assert sorted(U.BAND_WIRE) == list(range(1, 14)) and all(lo < hi for lo, hi in U.BAND_WIRE.values())
    for args in (["G", "CPY"], ["G", "XCHG"], ["G"]):
        with pytest.raises(U.Refused):
            U.rig_guard(args, tx=False)
    U.rig_guard(["G", "TOGGLE"], tx=False)
    radio, run = rig
    radio.span = 4
    fa, ma, vfo = radio.fa, radio.ma, radio.vfo_b
    for row in ("R13", "R14", "R15"):
        code, out = run(row, "--paths", "cat,link,rig")
        assert code == 0 and out.startswith(row + " pass"), out
    assert (radio.fa, radio.ma, radio.span, radio.vfo_b) == (fa, ma, 4, vfo) and radio.keyups == 0
    spans = [p[0] for k, m, p in radio.sent if k == "cat" and m == 0x22]
    bands = [p[0] for k, m, p in radio.sent if k == "cat" and m == 0x1D]
    assert spans == [0, 1, 2, 3, 4, 5, 6, 9, 4] and bands == list(range(1, 14)) + [0, 14, 255]


def test_r13_band_memory_out_of_band(rig, monkeypatch):
    assert [U.band_uhsdr(w) for w in (1, 2, 11, 12, 13)] == [16, 0, 9, 11, 12]
    radio, run = rig
    radio.band_mem[11] = 225000000                  # 2 m's memory as the radio held it (radio-rx-7, 21 Dec 2026)
    code, out = run("R13", "--paths", "cat")        # probe: VFO A equals the stored memory, a pass
    assert code == 0 and out.startswith("R13 pass") and "not read" not in out, out
    code, out = run("R13", "--paths", "cat", probe=False)
    assert code == 0 and out.startswith("R13 pass") and "1 out of band with the stored memory not read" in out, out
    monkeypatch.setattr(FakeProbe, "band_memory", lambda self, b: self.r.band_mem[b] + (b == 11))
    code, out = run("R13", "--paths", "cat")        # out of band and not the stored memory: a fail
    assert code != 0 and out.startswith("R13 FAIL"), out


@pytest.mark.parametrize("fault", ["band_ignored", "span_inverted", "toggle_acts"])
def test_band_span_toggle_rows_catch_faults(rig, fault):
    radio, run = rig
    setattr(radio, fault, True)
    row = {"band_ignored": "R13", "span_inverted": "R14", "toggle_acts": "R15"}[fault]
    code, out = run(row, "--paths", "cat,link,rig")
    assert code != 0 and out.startswith(row + " FAIL"), out


# --- R16-R19: CAT 0x39, the link's settings, pushes, TIME_SET and channels
def test_r16_r19_guards():
    assert U.link_guard(U.frame(U.SET_STEP, 1, struct.pack("<Hb", U.ITEM + 488, 1)), tx=False) == U.SET_STEP
    for p in (struct.pack("<Hb", U.ITEM + 169, 1), struct.pack("<Hb", U.ITEM + 488, 2)):
        with pytest.raises(U.Refused):
            U.link_guard(U.frame(U.SET_STEP, 1, p), tx=False)
    chan, mem = struct.pack("<HBBI", 7, 1, 4, 145000000), struct.pack(U.MEM_FMT, 7, 1, 1, 1, 6, 0, 0)
    for m, p in ((U.CHAN_SET, chan), (U.MEM_SET, mem)):
        for spare in ((), {8}):
            with pytest.raises(U.Refused):
                U.link_guard(U.frame(m, 1, p), tx=False, spare=spare)
        assert U.link_guard(U.frame(m, 1, p), tx=False, spare={7}) == m
    with pytest.raises(U.Refused):
        U.link_guard(U.frame(U.CHAN_SET, 1, struct.pack("<HBBB", 7, 0x7F, 1, 0)), tx=False, spare={7})
    for m, p in ((U.TIME_SET, bytes(10)), (U.MEM_GET, b"\x07\x00"), (U.CHAN_INFO_GET, b""), (U.CHAN_READ, bytes(4))):
        assert U.link_guard(U.frame(m, 1, p), tx=False) == m


def test_r16_r19_pass(rig):
    radio, run = rig
    radio.push_on = True
    chans, vol = {i: list(c) for i, c in radio.chans.items()}, radio.settings[488][0]
    for row in ("R16", "R17", "R18", "R19"):
        code, out = run(row, "--paths", "cat,link")
        assert code == 0 and out.startswith(row + " pass"), out
    assert radio.chans == chans and radio.settings[488][0] == vol and radio.keyups == 0 and radio.time_set
    sets = {struct.unpack_from("<H", p)[0] for k, m, p in radio.sent if k == "link" and m in (U.MEM_SET, U.CHAN_SET)}
    assert sets == {18}


@pytest.mark.parametrize("fault,row", [("spec_bad_crc", "R16"), ("spec_twice", "R16"), ("menu_next_off", "R17"),
                                       ("step_double", "R17"), ("time_set_listen", "R18"), ("no_push", "R18"),
                                       ("chan_no_clear", "R19")])
def test_r16_r19_catch_faults(rig, fault, row):
    radio, run = rig
    radio.push_on = fault != "no_push"
    radio.faults.add(fault)
    code, out = run(row, "--paths", "cat,link")
    assert code != 0 and out.startswith(row + " FAIL"), out
    assert radio.settings[488][0] == 73 and 18 not in radio.chans


# --- K1-K4: the keyed gaps (meters, short and long tune, the CW keyer) on X's pattern, against the fake radio
class KRadio(XRadio):
    def __init__(self, clock):
        super().__init__(clock)
        self.ident, self.meter, self.wpm, self.brk = b"OPMR\x01", 0.04, 20, None   # tuner-bit's identify (R11)
        self.settings[89] = [8, 0, 50]       # TX to RX delay, UHSDR's default
        self.tune_s, self.short_keys, self.cleared, self.texts = 2.0, False, 0, []
        self.slow_meter, self.late_key, self.late_at, self.late_reason = 0, 0, None, None

    def break_s(self):
        """The keyer's break-in as cw_gen.c keys it: the stored delay x 50 + 1 ticks of 1500 a second."""
        if self.brk is not None:
            return self.brk
        return (self.settings[89][0] * 50 + 1) / 1500 if 89 in self.settings else 0.3

    def rigctl(self, argv, **kw):
        args = argv[7:]
        if args[0] not in ("U", "l"):
            return super().rigctl(argv, **kw)
        self.rig_cmds.append(args)
        out, i = [], 0
        while i < len(args):
            if args[i] == "U":
                if int(args[i + 2]) != self.tuner:
                    self.tuner ^= 1
                    if self.short_keys:
                        self.key("tune")
                self.clock.now += getattr(self, "slow_send", 0)   # a send that takes this long
                if self.late_key:
                    self.late_at = self.clock() + self.late_key
                i += 3
            else:
                if self.slow_meter:                   # a rigctl that hangs: killed at the caller's timeout
                    t = kw.get("timeout", 30)
                    self.clock.now += min(t, self.slow_meter)
                    if t < self.slow_meter:
                        raise subprocess.TimeoutExpired(argv, t)
                out.append(str(self.meter) if args[i + 1] == "RFPOWER_METER" else f"{self.swr:.2f}")
                i += 2
        self.clock.now += 0.1
        return subprocess.CompletedProcess(argv, 0, "\n".join(out) + "\n", "")

    def on_cat(self, cmd, d):
        if cmd == 0x21 and d[0] == 2 and self.tune_s is not None:
            self.events.append((self.tune_s, lambda r: r.unkey("tune")))
        if cmd == 0x21 and d[0] in (0, 1) and self.short_keys:
            self.key("tune")
        return super().on_cat(cmd, d)

    def on_link(self, m, seq, p):
        if m not in (U.TEXT_SEND, U.TEXT_STATE_GET):
            return super().on_link(m, seq, p)
        self.link_rx = self.clock()
        text = p[2:].decode() if m == U.TEXT_SEND else ""
        if m == U.TEXT_SEND and not text:
            self.cleared += 1
            self.unkey("cw")
        elif text and self.ma == 3 and self.key("cw"):
            self.texts.append(text)
            self.events.append(((U.cw_units(text) + 3) * fw_unit(self.wpm) + self.break_s(),    # the last letter gap
                                lambda r: r.unkey("cw")))                                   # (cwtext.c:139) keys
        self.push(U.TEXT_STATE, struct.pack("<BBHH", 1, self.wpm, len(text), 40 - len(text)), seq)


class KWatch(XWatch):
    def next(self, timeout):
        r = self.r
        t_last = getattr(self, "t_last", None)
        if t_last is not None and r.clock() - t_last > 0.15:    # the passes openocd queued during a slow send,
            self.t_last = t_last + 0.1                          # each timed when it was taken (Watch's queue)
            return self.t_last, dict(self.v_last)
        t, v = self._next(timeout)
        self.t_last, self.v_last = t, v
        return t, v

    def _next(self, timeout):
        r = self.r
        if r.late_at is not None and r.clock() >= r.late_at:     # a press that keys late
            r.late_at = None
            r.key("tune")
        if r.late_reason and not r.tx:                           # a trip reason that lands passes after TX drops
            if r.late_reason[1] == 0:
                r.reason, r.late_reason = r.late_reason[0], None
            else:
                r.late_reason = (r.late_reason[0], r.late_reason[1] - 1)
        t, v = super().next(timeout)
        if self.r.ma == 3:
            v["mode"] = U.DMOD_CW
        st = getattr(r, "tune_step", 1) if r.tx and r.src == "tune" else getattr(r, "pre_tune_step", 1)
        if st is not None:
            v["tune"] = r.top - st          # the glue's ts.tune_power_level: the band's step only while a tune keys
        return t, v


class KProbe(XProbe):
    def watch(self, cap_s, clock=None):
        return KWatch(self.r)


@pytest.fixture
def krig(tmp_path):
    clock = Clock()
    radio = KRadio(clock)

    def run(row, *argv, tx=True, wall=None, boot=None):
        out = io.StringIO()
        code = U.main([row, "--run", str(tmp_path / "run"), "--port", "fake", "--gap-file", str(tmp_path / "gap")] + (["--tx"] if tx else []) + list(argv),
                      opener=lambda path: FakePort(radio), clock=clock, sleep=clock.sleep, out=out,
                      probe=KProbe(radio), rig_run=radio.rigctl, wall=wall or clock, boot=boot or clock)
        return code, out.getvalue()
    return radio, run


def k_frames_ok(radio, row):
    for kind, m, p in radio.sent:
        if kind == "cat":
            assert m in (0x0B, 0x28) or (m == 0x07 and p[:1] == b"\x01") or (
                row in ("K2", "K3") and m == 0x21 and p[:1] in ((b"\x02",) if row == "K3" else (b"\x00", b"\x01"))), hex(m)
        else:
            assert not (m == T.PTT and p[:1] == b"\x01")
            assert m != U.TEXT_SEND or row == "K4"


@pytest.mark.parametrize("row", ["K1", "K2", "K3", "K4"])
def test_k_rows_pass_with_only_their_frames(krig, row):
    radio, run = krig
    b0 = radio.tuner
    code, out = run(row)
    assert code == 0, out
    assert not radio.tx and radio.settings[437][0] == 40 and radio.step == 1
    assert radio.keyups == (0 if row == "K2" else 1)
    k_frames_ok(radio, row)
    if row == "K1":
        assert ["l", "RFPOWER_METER", "l", "SWR"] in radio.rig_cmds
    if row == "K2":
        assert radio.tuner == b0 and sum(a[0] == "U" for a in radio.rig_cmds) == 2
        assert sum(k == "cat" and m == 0x21 for k, m, _ in radio.sent) == 2
    if row == "K3":
        assert abs(radio.keyed_ms - 2000) <= 200
    if row == "K4":
        (text,) = radio.texts
        on = (U.cw_units(text) + 3) * fw_unit(radio.wpm) + radio.break_s()
        assert 3.0 <= on <= 3.75 - U.K4_MARGIN_S and radio.ma == 3 and radio.txl_hz == 7030000


GUARDS = [(None, ["--no-tx"]), ({169: 1}, []), ({426: 0}, []), ({433: 0}, []), (None, ["--bands", "40m=7300000"]),
          (None, ["--bands", "20m"]), (None, ["--gap", "29"]), (None, ["--secs", "6"]), (None, ["--secs", "2"]),
          (None, ["--tot", "39"]), (None, ["--paths", "cat,link"]), ("mv", []), ("pa", []), ("panel", []),
          ("split", []), ("vfo_b", []), ("xit", []), (None, ["--bands", "40m=7199500"])]


@pytest.mark.parametrize("row", ["K1", "K2", "K3", "K4"])
@pytest.mark.parametrize("setup,argv", GUARDS)
def test_k_guards_stop_before_any_keyup(krig, row, setup, argv):
    radio, run = krig
    if setup == "mv":
        radio.mv = 11400
    elif setup == "pa":
        radio.pa = 50
    elif setup == "panel":
        radio.dial_off = 1000
    elif setup in ("split", "vfo_b", "xit"):
        setattr(radio, setup, 100 if setup == "xit" else 1)
    else:
        for k, v in (setup or {}).items():
            radio.settings[k][0] = v
    code, out = run(row, *[x for x in argv if x != "--no-tx"], tx="--no-tx" not in argv)
    assert code == 3, out
    assert radio.keyups == 0 and not radio.texts and radio.rig_cmds.count(["T", "1"]) == 0
    assert not any(k == "cat" and m == 0x21 for k, m, _ in radio.sent)
    assert not any(a[0] == "U" for a in radio.rig_cmds)


def test_k4_refused_on_a_receive_only_image(krig):
    radio, run = krig
    radio.caps = 0x1BAE4F
    code, out = run("K4")
    assert code == 3 and "receive-only" in out and radio.keyups == 0


@pytest.mark.parametrize("row", ["K1", "K3", "K4"])
@pytest.mark.parametrize("case", ["swr", "trip", "pa", "volts", "read"])
def test_k_trip_or_limit_stops_and_unkeys(krig, row, case, capsys):
    radio, run = krig
    radio.events.append(STOPS[case] if case != "swr" else (1.2, lambda r: setattr(r, "swr", 3.5)))
    code, out = run(row)
    assert code == 2, out
    assert not radio.tx and radio.keyups == 1
    assert f"!!! STOP {row}" in capsys.readouterr().err
    assert any(k == "cat" and m == 0x07 and p[:1] == b"\x01" for k, m, p in radio.sent)
    if row == "K4":
        assert radio.cleared >= 1


def test_k2_stops_at_the_first_press_that_keys(krig):
    radio, run = krig
    radio.short_keys = True
    code, out = run("K2")
    assert code == 1 and "a short tune keys: U TUNER" in out, out
    assert not radio.tx and radio.keyups == 1 and sum(a[0] == "U" for a in radio.rig_cmds) == 1
    assert not any(k == "cat" and m == 0x21 for k, m, _ in radio.sent)


def test_k2_presses_keep_the_gap(krig):
    radio, run = krig
    t = []
    orig = radio.rigctl

    def rigctl(argv, **kw):
        if argv[7] == "U":
            t.append(radio.clock())
        return orig(argv, **kw)
    radio.rigctl = rigctl
    code, out = run("K2")
    assert code == 0, out
    assert len(t) == 2 and t[1] - t[0] >= 30


@pytest.mark.parametrize("row,attr", [("K3", ("tune_s", None)), ("K4", ("brk", 3.0))])
def test_k_cap_unkeys_within_5_s(krig, row, attr):
    radio, run = krig
    setattr(radio, *attr)
    code, out = run(row)
    assert code == 1, out
    assert not radio.tx and 0 < radio.keyed_ms <= 5000
    assert (radio.cleared >= 1) if row == "K4" else any(k == "cat" and m == 0x07 and p[:1] == b"\x01"
                                                        for k, m, p in radio.sent)


@pytest.mark.parametrize("row", ["K1", "K3", "K4"])
def test_k_three_tries_then_the_gap_to_the_next_band(krig, row, tmp_path):
    radio, run = krig
    radio.swr_trips = 3
    code, out = run(row, "--bands", "40m=7030000,20m=14050000")
    assert code == 0 and "no match on 40m" in out, out
    assert radio.keyups == 4 and radio.txl_hz == 14050000
    gaps = [b - a for a, b in zip(radio.key_at, radio.key_at[1:])]
    assert all(g < 30 for g in gaps[:2]) and gaps[2] >= 30


def test_k1_gap_between_steps_and_meter_checks(krig):
    radio, run = krig
    code, out = run("K1", "--max-step", "2")
    assert code == 0, out
    assert radio.keyups == 2 and radio.key_at[1] - radio.key_at[0] >= 30
    radio.meter = 0.0
    code, out = run("K1")
    assert code == 1, out


def test_link_guard_text_send_cw_only():
    clear = U.frame(U.TEXT_SEND, 1, bytes([1, 2]))
    assert U.link_guard(clear, False) == U.TEXT_SEND
    assert U.link_guard(U.frame(U.TEXT_STATE_GET, 1, b"\x01"), False) == U.TEXT_STATE_GET
    good = U.frame(U.TEXT_SEND, 1, bytes([1, 3]) + b"TEST TE")
    assert U.link_guard(good, True, text=b"TEST TE") == U.TEXT_SEND
    for f, tx, text in ((good, True, b""), (good, True, b"TEST T"), (good, True, b"TEST TEST"),
                        (U.frame(U.TEXT_SEND, 1, bytes([2, 3]) + b"TEST"), True, b"TEST"),
                        (U.frame(U.TEXT_SEND, 1, bytes([1, 1]) + b"TEST"), True, b"TEST"),
                        (U.frame(U.TEXT_SEND, 1, bytes([1, 3]) + b"CQ"), True, b"CQ"),
                        (U.frame(U.TEXT_SEND, 1, bytes([1, 3]) + b"T" * 41), True, b"T" * 41)):
        with pytest.raises(U.Refused):
            U.link_guard(f, tx, text=text)


@pytest.mark.parametrize("wpm", [10, 15, 20, 25, 30, 40])
def test_cw_text_keys_3_to_4_s(wpm):
    text, secs = U.cw_text(wpm)
    assert text and 3.0 <= secs <= 4.0 and abs(U.cw_units(text) * fw_unit(wpm) - secs) < 1e-9
    assert U.cw_units("TEST") == 21 and U.cw_text(2, 3.1, 3.5)[0] is None   # no odd count of 0.6 s units


def test_cw_text_lands_in_k4s_window_at_every_speed():
    for wpm, delay in ((w, d) for w in range(5, 61) for d in range(0, 51)):
        brk = (delay * 50 + 1) / 1500
        tail = 3 * fw_unit(wpm)                        # the letter gap after the last element keys too
        lo, hi = 3.0 - brk - tail, 3.75 - brk - U.K4_MARGIN_S - tail
        text, secs = U.cw_text(wpm, lo, hi)
        assert text and lo - 1e-9 <= secs <= hi + 1e-9 and set(text) <= set("TES ") and len(text) <= U.CW_TEXT_MAX, \
            (wpm, delay)
        on = (U.cw_units(text) + 3) * fw_unit(wpm) + brk    # TX on as the radio keys it: whole-ms units
        assert 3.0 - 1e-9 <= on <= 3.75 - U.K4_MARGIN_S + 1e-9, (wpm, delay, on)
        # no leading or trailing space; "S" alone is right at 5-6 WPM with the longest break-in (5 units, as "EE")
        assert text == text.strip() and abs(U.cw_units(text) * fw_unit(wpm) - secs) < 1e-9


@pytest.mark.parametrize("delay", [0, 50, None, "range"])
def test_k4_text_and_break_in_key_3_s_to_the_hold(krig, delay):
    radio, run = krig
    if delay is None:
        del radio.settings[89]
    elif delay == "range":
        radio.settings[89] = [8, 0, 60]
    else:
        radio.settings[89][0] = delay
    code, out = run("K4")
    (text,) = radio.texts
    on = (U.cw_units(text) + 3) * fw_unit(radio.wpm) + radio.break_s()
    assert code == 0 and radio.keyups == 1 and 3.0 <= on <= 3.75 - U.K4_MARGIN_S, out
    if delay in (None, "range"):
        assert 3.0 <= (U.cw_units(text) + 3) * fw_unit(radio.wpm) <= 3.75 - U.K4_BREAKIN_S - U.K4_MARGIN_S


def test_k4_refuses_when_no_text_fits(krig):
    radio, run = krig
    radio.settings[89] = [8, 0, 60]     # not 0-50: the reserve; the text 2.28-2.53 s beside the 0.72 s letter gap
    radio.wpm = 5                       # at 5 WPM, where no odd count of 0.24 s units lands (9 is 2.16 s, 11 2.64 s)
    code, out = run("K4")
    assert code == 3 and "no text of" in out and radio.keyups == 0 and not radio.texts


# --- usbctl-keyed-2: the keyed rows' review findings (review-keyed, 22 Dec 2026)
def test_k1_slow_meter_read_keeps_the_5_s_cap(krig):
    radio, run = krig
    radio.slow_meter = 30
    code, out = run("K1", "--secs", "5")
    assert code == 2, out
    assert not radio.tx and radio.keyups == 1 and 0 < radio.keyed_ms <= 5000


@pytest.mark.parametrize("second", ["X", "K1", "K3", "K4"])
def test_gap_held_across_rows_and_runs(krig, second):
    radio, run = krig
    assert run("K1")[0] == 0
    code, out = run(second)
    assert code == 0, out
    assert len(radio.key_at) == 2 and radio.key_at[1] - radio.key_at[0] >= 30


@pytest.mark.parametrize("text", [None, "garbage\n", "nan\n", "-inf\n", "1e18\n"])
def test_gap_file_missing_or_unreadable_waits_the_whole_gap(krig, tmp_path, text):
    radio, run = krig
    gap = tmp_path / "gap"
    if text is None:
        gap.unlink(missing_ok=True)
    else:
        gap.write_text(text)
    t0 = radio.clock()
    code, out = run("K1")
    assert code == 0, out
    assert radio.key_at[0] - t0 >= 30


@pytest.mark.parametrize("row", ["K1", "K3", "K4"])
def test_k_cap_counts_the_unkey_latency(krig, row):
    radio, run = krig
    radio.tune_s, radio.brk = None, 3.0
    code, out = run(row, "--secs", "5")
    assert not radio.tx and 0 < radio.keyed_ms <= 5000 - 1000, out


@pytest.mark.parametrize("row", ["X", "K1", "K2", "K3", "K4"])
def test_no_live_pa_field_refuses_before_any_keyup(krig, row):
    radio, run = krig
    radio.no_live = True
    code, out = run(row)
    assert code == 3 and radio.keyups == 0, out


@pytest.mark.parametrize("before,during,code", [(1, 3, 2), (1, None, 2), (3, 1, 0)])
def test_k3_checks_the_step_the_tune_keys_at(krig, before, during, code):
    radio, run = krig                         # the glue sets the band's step at the tune's start, restores after
    radio.pre_tune_step, radio.tune_step = before, during
    got, out = run("K3")
    assert got == code and radio.keyups == 1 and not radio.tx, out
    assert code == 0 or "the tune keys at step" in out, out


def test_k3_trip_reason_after_the_radio_ends_the_tune_stops(krig, capsys):
    radio, run = krig
    radio.tune_s = None
    radio.events.append((2.0, lambda r: (r.unkey("tune"), setattr(r, "late_reason", (1, 2)))))
    code, out = run("K3")
    assert code == 2 and "!!! STOP K3" in capsys.readouterr().err, out
    assert not radio.tx


def test_k2_key_up_after_the_watch_is_unkeyed_on_the_stop(krig):
    radio, run = krig
    radio.late_key = 2.5
    code, out = run("K2")
    assert code == 2, out
    assert not radio.tx and radio.keyups == 1


# --- review-keyed-2: signals, the machine's gap lock and record, the last pass's SWR, K3's step, a refusal keyed
@pytest.fixture(autouse=True)
def _key_dir(tmp_path, monkeypatch):
    monkeypatch.setattr(U, "KEY_DIR", str(tmp_path / "keys"))     # the machine's lock and record, kept out of ~
    monkeypatch.setattr(U, "GAP_FILE", str(tmp_path / "keys" / U.KEY_RECORD))   # --gap-file's default too, or the tests write the real record


@pytest.mark.parametrize("sig", ["SIGTERM", "SIGHUP"])
def test_signal_while_keyed_unkeys(krig, sig):
    import signal
    radio, run = krig
    s, hit = getattr(signal, sig), []

    def mine(*_):                                  # stands in for the default: the process ends, TX left on
        hit.append(1)
    old = signal.signal(s, mine)
    try:
        radio.events.append((1.0, lambda r: os.kill(os.getpid(), s)))
        code, out = run("K1")
        assert code == 2 and not radio.tx and not hit and f"signal {sig}" in out, out
        assert signal.getsignal(s) is mine          # put back after the run
    finally:
        signal.signal(s, old)


@pytest.mark.parametrize("gap", ["29", "nan", "inf"])
def test_gap_under_30_or_not_finite_refused(krig, gap, capsys):
    radio, run = krig
    code, out = run("K1", "--gap", gap)
    said = capsys.readouterr().out             # main prints this refusal to stdout
    assert code == 3 and radio.keyups == 0 and "--gap under 30 s or not a finite number" in said, out + said


@pytest.mark.parametrize("which,step", [("wall", 1e6), ("boot", 1e6), ("wall", -1e6), ("boot", -1e6)])
def test_gap_held_when_one_clock_steps(krig, which, step):
    radio, run = krig
    assert run("K1")[0] == 0
    clock = radio.clock
    code, out = run("K1", **{which: lambda: clock() + step})    # one clock steps, the other runs on
    assert code == 0, out
    assert len(radio.key_at) == 2 and radio.key_at[1] - radio.key_at[0] >= 30, out


@pytest.mark.parametrize("close", ["hangs", "raises"])
def test_stop_unkeys_before_the_watch_closes(krig, close):
    radio, run = krig
    seen, unkey = {}, radio.unkey

    def first_unkey(src, reason=0):
        if radio.tx:                           # the first unkey of the key-up, not an earlier one with TX off
            seen.setdefault("unkey_at", radio.clock())
        return unkey(src, reason)

    def hook():
        seen.setdefault("tx_at_close", radio.tx)
        radio.clock.now += 10                  # Watch.close's wait(timeout=10)
        if close == "raises":
            raise subprocess.TimeoutExpired("openocd", 10)
    radio.unkey, radio.close_hook = first_unkey, hook
    radio.events.append((0.3, lambda r: (seen.setdefault("stop_at", r.clock()), setattr(r, "dial_off", 1000))))
    code, out = run("K1")
    assert code == 2 and not radio.tx and radio.keyups == 1, out
    assert seen["tx_at_close"] is False and seen["unkey_at"] - seen["stop_at"] < 1.0, (seen, out)


def test_second_keyed_run_refused_while_one_holds_the_lock(krig):
    import fcntl
    radio, run = krig
    os.makedirs(U.KEY_DIR, exist_ok=True)
    fd = os.open(os.path.join(U.KEY_DIR, U.KEY_LOCK), os.O_RDWR | os.O_CREAT)
    try:
        fcntl.flock(fd, fcntl.LOCK_EX | fcntl.LOCK_NB)
        code, out = run("K1")
        assert code == 3 and radio.keyups == 0 and "another keyed run" in out, out
    finally:
        os.close(fd)
    assert run("K1")[0] == 0 and radio.keyups == 1


def test_gap_held_whatever_gap_file_a_run_names(krig, tmp_path):
    radio, run = krig
    assert run("K1")[0] == 0
    other = tmp_path / "other-gap"
    other.write_text("0.000 0.000 off\n")         # its own record: a key-up long past
    code, out = run("K1", "--gap-file", str(other))
    assert code == 0, out
    assert len(radio.key_at) == 2 and radio.key_at[1] - radio.key_at[0] >= 30


def test_a_run_that_stopped_keyed_waits_the_tx_timer_and_the_gap(krig, tmp_path):
    radio, run = krig
    now = radio.clock()
    (tmp_path / "gap").write_text(f"{now:.3f} {now:.3f} on\n")
    code, out = run("K1")
    assert code == 0, out
    assert radio.key_at[0] - now >= 40 + 30


def test_gap_read_again_after_the_sleep(krig, tmp_path):
    radio, run = krig
    clock, marks, real = radio.clock, [], radio.clock.sleep

    def sleep(s):
        if not marks and s >= 20:                  # another run's key-up ends during this run's wait
            real(10)
            marks.append(clock())
            (tmp_path / "gap").write_text(f"{clock():.3f} {clock():.3f} off\n")
            s -= 10
        real(s)
    clock.sleep = sleep
    code, out = run("K1")
    assert code == 0 and marks, out
    assert radio.key_at[0] - marks[0] >= 30


def test_swr_over_3_in_the_last_pass_stops(krig):
    radio, run = krig
    unkey = radio.unkey

    def high(src, reason=0):                       # the SWR txlast holds goes over 3 as TX drops
        radio.swr = 3.5 if radio.tx else radio.swr
        return unkey(src, reason)
    radio.unkey = high
    code, out = run("K1")
    assert code == 2 and not radio.tx and radio.keyups == 1, out


def test_late_reason_after_an_swr_retry_stops(krig):
    radio, run = krig
    radio.events.append((0.3, lambda r: (r.unkey("swr", reason=1), setattr(r, "flags_x", 4),
                                         setattr(r, "late_reason", (2, 1)))))
    code, out = run("K1")
    assert code == 2 and not radio.tx and radio.keyups == 1, out



# --- Aram's review of #215 (f42ef671): the T rows on X's machinery
@pytest.fixture
def trig(tmp_path):
    clock = Clock()
    radio = XRadio(clock)

    def run(*argv):
        out = io.StringIO()
        code = U.main(list(argv) + ["--run", str(tmp_path / "run"), "--port", "fake", "--gap-file", str(tmp_path / "gap")],
                      opener=lambda path: FakePort(radio), clock=clock, sleep=clock.sleep, out=out,
                      probe=XProbe(radio), rig_run=radio.rigctl, wall=clock, boot=clock)
        return code, out.getvalue()
    return radio, run


def _interrupt(r):
    raise KeyboardInterrupt


T_STOPS = dict(STOPS, supply0=(1.5, lambda r: setattr(r, "mv", 0)), ctrlc=(1.5, _interrupt))


@pytest.mark.parametrize("path", ["cat", "rig", "link"])
@pytest.mark.parametrize("case", ["swr", "pa", "volts", "supply0", "read", "trip", "self-unkey", "ctrlc"])
def test_t2_live_stop_rules_on_every_path(trig, path, case, capsys):
    radio, run = trig                        # item 2, 3: live, fail closed, on the CAT and Hamlib key-ups too
    radio.events.append(T_STOPS[case])
    code, out = run("T2", "--paths", path, "--tx", "--count", "1")
    assert code == 2 and "probe reads TX OFF" in out, out
    assert not radio.tx and radio.keyed_ms <= 2500
    assert "!!! STOP T2" in capsys.readouterr().err


@pytest.mark.parametrize("case", ["read", "ctrlc", "pa"])
def test_failed_unkey_is_loud_whatever_stopped_the_row(trig, case, capsys):
    radio, run = trig                        # item 1: a Stop or Ctrl-C first, then an unkey that fails
    radio.stuck = {"cat", "link", "lapse", "timer", "rig"}
    radio.events.append(T_STOPS[case])
    code, out = run("T3", "--paths", "cat,link,rig", "--tx", "--case", "repeats", "--hold", "3")
    assert code == 2 and "CHECK THE RADIO NOW" in out, out
    assert "!!! STOP T3" in capsys.readouterr().err
    assert sum(k == "cat" and m == 0x07 and p[:1] == b"\x01" for k, m, p in radio.sent) >= 2 * U.UNKEY_ROUNDS


def test_refused_with_tx_on_and_a_failed_unkey_is_loud(trig, capsys):
    radio, run = trig                        # item 1: a Refused while TX reads on
    radio.stuck = {"cat", "link", "lapse", "timer", "rig"}
    radio.key("cat")
    code, out = run("T2", "--paths", "cat", "--tx", "--count", "1")
    assert code == 2 and "CHECK THE RADIO NOW" in out, out
    assert "!!! STOP T2" in capsys.readouterr().err


@pytest.mark.parametrize("hold", ["2", "6", "50"])
def test_t3_hold_bounded(trig, hold):
    radio, run = trig                        # item 4: T3's --hold is the key-down's cap, 3-5 s
    code, out = run("T3", "--paths", "cat,link", "--tx", "--case", "repeats", "--hold", hold)
    assert code == 3 and radio.keyups == 0, out


def test_t3_cat_not_unkeyed_is_capped(trig):
    radio, run = trig                        # item 4 and the low item: the runner's own unkey at the cap
    radio.cat_close_unkeys = False
    code, out = run("T3", "--paths", "cat,link", "--tx", "--case", "cat", "--hold", "5")
    assert "NOT by itself" in out and not radio.tx, out
    assert radio.keyed_ms <= 5000


@pytest.mark.parametrize("argv", [["T2", "--paths", "link", "--hz", "145500000"],
                                  ["T3", "--paths", "cat,link", "--hz", "50200000"]])
def test_vuhf_needs_load(trig, argv):
    radio, run = trig                        # item 5: above HF only with --load naming the load
    code, out = run(*argv, "--tx")
    assert code == 3 and "--load" in out and radio.keyups == 0, out


@pytest.mark.parametrize("setup,word", [(lambda r: r.settings[673].__setitem__(0, 0), "watt protection"),
                                        (lambda r: r.settings[878].__setitem__(0, 90), "PA temperature limit"),
                                        (lambda r: r.settings[426].__setitem__(0, 0), "SWR trip"),
                                        (lambda r: setattr(r, "split", True), "split")])
def test_t2_refuses_a_protection_off_or_split(trig, setup, word):
    radio, run = trig                        # items 5, 6: every protection and the TX path read before the key-up
    setup(radio)
    code, out = run("T2", "--paths", "cat", "--tx", "--count", "1")
    assert code == 3 and word in out and radio.keyups == 0, out


def test_link_watch_zero_supply_stops():
    meters = struct.pack("<hHHHh", 0, 0, 120, 0, 300)    # item 2: a supply of 0 mV is not "fine"
    with pytest.raises(U.Stop):
        U.watch(None, [(U.T.METERS, meters)])


# --- review-keyed-4: one gate for every row that keys or presses the tuner (each test failed at 69b84e35)
def _r11_rig(radio):
    """R11 on krig: u and U TUNER by the receive rows' rigctl (the driver's inversion fault too), the rest by KRadio's."""
    x, rx_ = radio.rigctl, radio.rigctl_rx

    def rc(argv, *a, **kw):
        return (rx_ if any(c in ("u", "U") for c in argv) else x)(argv, *a, **kw)
    radio.rigctl = rc


def _record_off_now(radio, path):
    now = radio.clock()
    with open(path, "w") as f:
        f.write(f"{now:.3f} {now:.3f} off\n")
    return now


@pytest.mark.parametrize("drops", [0, 2, 4])
def test_t3_unkey_ahead_of_the_settle(trig, drops):
    radio, run = trig                       # T3's fault (no unkey on the lapse or the link's close), and CAT
    radio.settings[169][0] = 0              # dropping frames after a link session (rx-diag finding 3)
    radio.stuck = {"lapse", "link"}
    radio.drop_after_link = drops
    code, out = run("T3", "--paths", "cat,link", "--tx", "--case", "repeats", "--hold", "5")
    assert radio.keyed_ms <= 5000 and not radio.tx, (radio.keyed_ms, out)


def _first_cat_after_key_up(radio):
    """The first CAT message the radio took after the first PTT on by the link (dropped frames never reach sent)."""
    sent = radio.sent
    on = next(i for i, (k, m, p) in enumerate(sent) if k == "link" and m == T.PTT and bytes(p)[:1] == b"\x01")
    return next((m for k, m, p in sent[on:] if k == "cat"), None)


@pytest.mark.parametrize("drops", [2, 4])
def test_d_t3_own_unkey_ahead_of_any_settle(trig, monkeypatch, drops):
    radio, run = trig                        # review-keyed-4 D: T3's unkey at the cap, with the link stuck and CAT
    radio.settings[169][0] = 0               # dropping frames: no 0x2E read ahead of it, the 0x07 sent enough times
    radio.stuck = {"lapse", "link"}          # that one gets through, so no stop is needed to unkey
    radio.drop_after_link = drops
    orig = U.Ctx.new_link

    def new_link(self, *a, **kw):            # T3's held link session marks a link session as the CAT settle sees it
        self.after_link = True
        return orig(self, *a, **kw)
    monkeypatch.setattr(U.Ctx, "new_link", new_link)
    code, out = run("T3", "--paths", "cat,link", "--tx", "--case", "repeats", "--hold", "5")
    assert code == 1 and "unkeyed by the runner" in out and "STOP" not in out, out
    assert not radio.tx and radio.resets == 0 and _first_cat_after_key_up(radio) == 0x07, radio.sent[-12:]


@pytest.mark.parametrize("drops", [2, 4])
def test_d_unkey_paths_unkeys_ahead_of_any_settle(trig, drops):
    radio, run = trig                        # review-keyed-4 D: a stop while the link keys, the link stuck; unkey_paths'
    radio.settings[169][0] = 0               # CAT unkey goes first, sent enough times that one gets through
    radio.stuck = {"lapse", "link"}
    radio.drop_after_link = drops
    radio.events.append(T_STOPS["ctrlc"])
    code, out = run("T2", "--paths", "link", "--tx", "--count", "1")
    assert code == 2 and "probe reads TX OFF" in out, out
    assert not radio.tx and radio.resets == 0 and radio.keyed_ms <= 2500, (radio.keyed_ms, out)
    assert _first_cat_after_key_up(radio) == 0x07, radio.sent[-12:]


@pytest.mark.parametrize("row", ["X", "K1", "K2", "K3", "K4", "R11"])
@pytest.mark.parametrize("item,val", [(673, 0), (878, 90)])
def test_a_protection_off_refuses_every_keyed_row(xrig, krig, row, item, val):
    radio, run = xrig if row == "X" else krig
    if row == "R11":
        _r11_rig(radio)
    radio.settings[169][0] = 0
    radio.settings[item][0] = val           # watt protection off, or the PA temperature limit out of its range
    code, out = run() if row == "X" else run(row, "--paths", "cat,link,rig") if row == "R11" else run(row)
    assert code == 3 and radio.keyups == 0 and not radio.tx, out
    assert ("watt protection" if item == 673 else "PA temperature limit") in out, out
    assert not any(k == "cat" and m == 0x21 for k, m, p in radio.sent), out


def test_t3_gap_from_the_last_key_up(trig, tmp_path):
    radio, run = trig
    radio.settings[169][0] = 0
    t_rec = _record_off_now(radio, tmp_path / "gap")
    code, out = run("T3", "--paths", "cat,link", "--tx", "--case", "repeats", "--hold", "3")
    assert radio.keyups == 1 and radio.since - t_rec >= 30, out


def test_t1_gap_and_watch_when_the_lock_fails(trig, tmp_path):
    radio, run = trig
    radio.settings[169][0] = 1
    orig = radio.key

    def leaky(src):                         # the fault T1 looks for: the lock lets a key-up through
        lock = radio.settings[169][0]
        radio.settings[169][0] = 0
        try:
            return orig(src)
        finally:
            radio.settings[169][0] = lock
    radio.key = leaky
    t_rec = _record_off_now(radio, tmp_path / "gap")
    code, out = run("T1", "--paths", "link", "--tx", "--count", "1")
    assert code == 2 and radio.keyups == 1 and not radio.tx, out
    assert radio.since - t_rec >= 30, out
    with open(tmp_path / "gap") as f:       # the key-up marked: the next run waits --tot and the gap
        assert f.read().split()[2] in ("on", "off")


def _rig_times(radio, cmd):
    orig, seen = radio.rigctl, []

    def rc(*args, **kw):
        argv = list(args[0]) if args else []
        if cmd in argv:
            seen.append((radio.clock(), kw.get("timeout"), argv))
        return orig(*args, **kw)
    radio.rigctl = rc
    return seen


def test_rig_key_and_press_time_limited(trig, krig):
    radio, run = trig                       # T1's `T 1` and K2's `U TUNER`: never rigctl's 30 s (E, F)
    radio.settings[169][0] = 1
    seen = _rig_times(radio, "T")
    code, out = run("T1", "--paths", "cat,link,rig", "--tx", "--count", "1")
    assert code == 0 and seen and all(t <= U.X_RIG_KEY_S for _, t, a in seen if "1" in a), (seen, out)
    radio, run = krig
    radio.settings[169][0] = 0
    seen = _rig_times(radio, "U")
    code, out = run("K2")
    assert seen and all(t <= U.X_RIG_KEY_S for _, t, _a in seen), (seen, out)


def test_R11_needs_tx(krig):
    radio, run = krig
    _r11_rig(radio)
    code, out = run("R11", "--paths", "cat,link,rig", tx=False)
    assert code == 3 and "--tx" in out, out
    assert not any(k == "cat" and m == 0x21 for k, m, p in radio.sent) and radio.tuner == 1


def test_R11_passes_through_the_gate(krig, tmp_path):
    radio, run = krig
    _r11_rig(radio)
    radio.settings[169][0] = 1              # TX lock on or off: R11 runs with either
    t_rec = _record_off_now(radio, tmp_path / "gap")
    seen = _rig_times(radio, "U")
    code, out = run("R11", "--paths", "cat,link,rig")
    assert code == 0 and out.startswith("R11 pass"), out
    assert radio.keyups == 0 and radio.tuner == 1
    times = [t for t, _, _a in seen]
    assert times and times[0] - t_rec >= 30 and all(b - a >= 30 for a, b in zip(times, times[1:])), (times, t_rec)


def test_R11_press_that_keys_stops(krig):
    radio, run = krig
    _r11_rig(radio)
    radio.settings[169][0] = 0
    orig = radio.rigctl

    def keys(*args, **kw):                  # a short press that keys (the question K2 answers on the radio)
        out = orig(*args, **kw)
        if "U" in list(args[0]):
            radio.key("cat")
        return out
    radio.rigctl = keys
    code, out = run("R11", "--paths", "cat,link,rig")
    assert code == 2 and "a short press keys" in out and not radio.tx, out


@pytest.mark.parametrize("fault", ["blind_tuner", "no_bit"])
def test_R11_catches_faults(krig, fault):
    radio, run = krig
    _r11_rig(radio)
    if fault == "blind_tuner":
        radio.blind_tuner = True             # the old driver: radio-hamlib-1 row 8's inversion
    else:
        radio.ident = b"OPMR\x00"            # answers, but layout 0: no tuner bit
    code, out = run("R11", "--paths", "cat,link,rig")
    assert code != 0 and out.startswith("R11 FAIL"), out
    assert radio.keyups == 0 and not radio.tx


def test_stop_signals_cover_sigint():
    import signal
    old = U.stop_signals()                  # review-keyed-4 G: a second Ctrl-C can't cut the unkey short
    try:
        assert signal.SIGINT in old
        h = signal.getsignal(signal.SIGINT)
        with pytest.raises(KeyboardInterrupt):
            h(signal.SIGINT, None)
        assert h(signal.SIGINT, None) is None
    finally:
        for sig, x in old.items():
            signal.signal(sig, x)


def test_tuner_press_needs_tx():
    for args in (["U", "TUNER", "1"], ["U", "TUNER", "0"]):    # rig_guard: a press can key TX
        with pytest.raises(U.Refused):
            U.rig_guard(args, tx=False)
        U.rig_guard(args, tx=True)
    U.rig_guard(["u", "TUNER"], tx=False)                     # the read stays a receive read
    for d0 in (0, 1):                                         # CAT 0x21 d0 0/1: the same short TUNE press
        with pytest.raises(U.Refused):
            U.cat_guard(U.cat_frame(0x21, bytes([d0])), tx=False)
        assert U.cat_guard(U.cat_frame(0x21, bytes([d0])), tx=True) == 0x21


@pytest.mark.parametrize("tot", ["30", "-5", "0"])
def test_tot_under_the_tx_timer_refused(trig, tot):
    radio, run = trig                        # review-keyed-4 H: the radio's timer at 60, --tot under it
    radio.settings[437][0] = 60
    code, out = run("T2", "--paths", "cat", "--tx", "--count", "1", "--tot", tot)
    assert code == 3 and radio.keyups == 0, out


def test_gap_after_an_on_mark_waits_the_larger_timer(tmp_path, monkeypatch):
    import types
    monkeypatch.setattr(U, "KEY_DIR", str(tmp_path / "keys"))
    now = [1000.0]
    ctx = types.SimpleNamespace(a=types.SimpleNamespace(tot=40, gap_file=str(tmp_path / "gap")), tx_timer=60,
                                wall=lambda: now[0], boot=lambda: now[0])
    U.gap_mark(ctx, True)
    left, _ = U.gap_left(ctx, 30.0)
    assert left == pytest.approx(90.0)       # the radio's 60 s timer, not --tot 40, plus the gap


def test_probe_read_on_the_unkey_path_is_bounded():
    p = object.__new__(U.Probe)              # review-keyed-4 I: never Probe's 120 s read between unkey rounds
    got = {}

    def run(argv, **kw):
        got["timeout"] = kw["timeout"]
        return subprocess.CompletedProcess(argv, 0, "+000: 00000001\n", "")
    p.elf, p.run, p.swd, p.addr = "x.elf", run, None, {"txrx": (0x100, 1)}
    p.base = {U.Probe.FIELDS["txrx"].split(".")[0]: 0x100}
    assert p.read("txrx", timeout=U.UNKEY_READ_S) == 1 and got["timeout"] == U.UNKEY_READ_S <= 10


def test_unkey_rounds_read_the_probe_bounded(trig):
    radio, run = trig
    radio.stuck = {"cat", "link", "lapse", "timer"}
    code, out = run("T2", "--paths", "cat", "--tx", "--count", "1")
    assert code == 2 and "CHECK THE RADIO NOW" in out, out
    bounded = [t for n, t in radio.probe_reads if n == "txrx" and t is not None]
    assert len(bounded) >= U.UNKEY_ROUNDS and max(bounded) <= 10, radio.probe_reads


@pytest.mark.parametrize("what,val", [("pa", 55), ("mv", 11000)])
@pytest.mark.parametrize("path", ["cat", "rig"])
def test_passes_after_the_hold_checked_for_pa_and_supply(trig, what, val, path, capsys):
    radio, run = trig                        # review-keyed-4 K: the passes the unkey loop drains
    real = radio.unkey

    def unkey(src, reason=0):
        was = radio.tx
        real(src, reason)
        if was and not radio.tx:
            setattr(radio, what, val)
    radio.unkey = unkey
    code, out = run("T2", "--paths", path, "--tx", "--count", "1")
    assert code == 2 and "after the hold" in out and "probe reads TX OFF" in out, out
    assert not radio.tx


def test_full_disk_on_the_unkey_path_sends_every_unkey(trig, monkeypatch):
    radio, run = trig                        # review-keyed-4 L: records raise OSError (a full disk) once keyed
    radio.stuck = {"cat", "link", "lapse", "timer"}

    def full():
        return bool(radio.key_at)

    class Log:
        def __init__(self, f):
            self.f = f

        def write(self, s):
            if full():
                raise OSError(28, "No space left on device")
            return self.f.write(s)

        def __getattr__(self, name):
            return getattr(self.f, name)

    real_open, real_rec = open, U.Ctx.rec
    monkeypatch.setattr(U, "open", lambda p, *a, **k: Log(real_open(p, *a, **k)) if str(p).endswith(".frames.jsonl")
                        else real_open(p, *a, **k), raising=False)

    def rec(self, *a, **k):
        if full():
            raise OSError(28, "No space left on device")
        return real_rec(self, *a, **k)
    monkeypatch.setattr(U.Ctx, "rec", rec)
    try:
        run("T2", "--paths", "cat", "--tx", "--reset", "--count", "1")
    except OSError:
        pass                                 # what main does with a full disk after the unkeys is not this test's
    assert radio.resets >= 1 and not radio.tx
    assert sum(k == "link" and m == T.PTT and p == b"\x00" for k, m, p in radio.sent) >= U.UNKEY_ROUNDS


def test_t2_cat_settles_before_the_key_up(trig):
    radio, run = trig                        # review-keyed-4 J: CAT drops frames after x_tx_path's link session
    radio.drop_after_link = 2
    code, out = run("T2", "--paths", "cat", "--tx", "--count", "1")
    assert code == 0, out


# --- review-keyed-5 (M-U) and Aram's review of 2fba1780: each fails on the code before its fix
def _r11_presses(radio, at, how):
    orig, n = radio.rigctl, [0]

    def rc(*args, **kw):
        is_u = "U" in list(args[0])
        if is_u:
            n[0] += 1
            if n[0] == at and how == "signal":
                raise KeyboardInterrupt("signal SIGTERM")     # the first stop signal, during the press
        out = orig(*args, **kw)
        if is_u and n[0] == at and how == "keys":
            radio.key("cat")                                  # a short press that keys
        return out
    radio.rigctl = rc
    return n


@pytest.mark.parametrize("how", ["keys", "signal"])
def test_r11_a_stop_never_presses(krig, how):
    radio, run = krig                        # M: no 4th press, the tuner reported unrestored, the real cause named
    _r11_rig(radio)
    radio.settings[169][0] = 0
    n = _r11_presses(radio, 3, how)
    code, out = run("R11", "--paths", "cat,link,rig")
    assert n[0] == 3 and not radio.tx and code in (1, 2), out
    assert "tuner left unrestored" in out, out
    assert how != "keys" or "a short press keys" in out, out


def test_k2_press_unkeys_before_the_watch_closes(krig):
    radio, run = krig                        # N: unkey on every path first, then the watch closed
    radio.short_keys = True
    seen = []
    radio.close_hook = lambda: seen.append(radio.tx)
    code, out = run("K2")
    assert code == 1 and "a short tune keys" in out and not radio.tx, out
    assert seen and not any(seen), seen


def test_signal_during_mains_unkey_is_ignored_loudly(krig, capsys):
    radio, run = krig                        # O: a first signal in main's own unkey can't cut it short
    calls, orig = [], U.unkey_all

    def ua(ctx, close=None):
        calls.append(1)
        if len(calls) == 2:                  # stop_unkey's is the first; main's the second
            os.kill(os.getpid(), signal.SIGTERM)
        return orig(ctx, close)
    import signal
    old = signal.getsignal(signal.SIGTERM)
    try:
        U.unkey_all = ua
        radio.events.append((0.3, lambda r: setattr(r, "dial_off", 1000)))
        code, out = run("K1")
    finally:
        U.unkey_all = orig
        signal.signal(signal.SIGTERM, old)
    assert code == 2 and not radio.tx and len(calls) == 2, out
    assert "SIGTERM ignored: the unkey on every path goes on" in capsys.readouterr().err


def test_on_mark_carries_its_runs_timer_and_tot(tmp_path):
    import types
    now = [1000.0]

    def ctx(tot, timer):
        return types.SimpleNamespace(a=types.SimpleNamespace(tot=tot, gap_file=str(tmp_path / "gap")), tx_timer=timer,
                                     wall=lambda: now[0], boot=lambda: now[0])
    U.gap_mark(ctx(40, 40), True)            # Q: a 40 s run's mark, read by a 60 s run
    assert open(tmp_path / "gap").read().split()[2:] == ["on", "40", "40.000"]
    assert U.gap_left(ctx(60, 60), 30.0)[0] == pytest.approx(70.0)
    for f in U.gap_files(ctx(40, 40)):       # a mark with none: 30 s plus the longest timer, 60 s
        open(f, "w").write(f"{now[0]:.3f} {now[0]:.3f} on\n")
    assert U.gap_left(ctx(40, 40), 30.0)[0] == pytest.approx(90.0)


def test_protection_in_range_but_not_as_found_refused(xrig):
    radio, run = xrig                        # Aram's 2: watt protection 30 is in range, not the default 25
    radio.settings[169][0] = 0
    radio.settings[673][0] = 30
    code, out = run()
    assert code == 3 and radio.keyups == 0 and "watt protection as R7 found it" in out, out


def test_r7_records_and_restores_item_by_item(rig, tmp_path):
    import json
    radio, run = rig                         # Aram's 2: a failed restore recorded; the later items still restored
    radio.refuse = {(426, 3)}                # the SWR trip's restore refused, on both sessions
    code, out = run("R7", "--paths", "link")
    rec = json.load(open(os.path.join(U.KEY_DIR, U.R7_RECORD)))
    assert code == 1 and rec.get("swr_trip") == {"v": 3, "restored": False}, (rec, out)
    assert rec.get("pa_limit") == {"v": 70, "restored": True} and radio.settings[878][0] == 70, (rec, out)
    csv = next((tmp_path / "run").glob("R7-*.csv")).read_text()
    assert "auto_tune 567 restored" in csv



@pytest.mark.parametrize("row", ["X", "K1", "K2", "K3", "K4", "R11"])
@pytest.mark.parametrize("item,name,val", [(673, "watt_prot", 0), (878, "pa_limit", 90)])
def test_a_record_off_or_out_of_range_refuses_every_keyed_row(xrig, krig, row, item, name, val):
    radio, run = xrig if row == "X" else krig    # Aram's re-review at f5b4fe27: R7's record of a protection off or
    if row == "R11":                             # out of range, and the radio as recorded: still refused
        _r11_rig(radio)
    radio.settings[169][0] = 0
    radio.settings[item][0] = val
    U.r7_write({name: {"v": val, "restored": True}})
    code, out = run() if row == "X" else run(row, "--paths", "cat,link,rig") if row == "R11" else run(row)
    assert code == 3 and radio.keyups == 0 and not radio.tx, out
    assert "(off or out)" in out, out
    assert not any(k == "cat" and m == 0x21 for k, m, p in radio.sent), out


@pytest.mark.parametrize("item,name,val", [(673, "watt_prot", 0), (878, "pa_limit", 90)])
def test_r7_refuses_to_record_a_protection_off_or_out_of_range(rig, item, name, val):
    import json
    radio, run = rig                         # Aram's re-review at f5b4fe27: R7 records only what a key-up may accept
    radio.settings[item][0] = val
    code, out = run("R7", "--paths", "link")
    rec = json.load(open(os.path.join(U.KEY_DIR, U.R7_RECORD)))
    assert code == 1 and name not in rec and radio.settings[item][0] == val, (rec, out)
    assert rec.get("swr_trip") == {"v": 3, "restored": True}, (rec, out)


def test_c_value_reads_only_a_plain_define_and_one_value(tmp_path, monkeypatch):
    d = tmp_path / "firmware"                # Aram's low 4: an expression, or two values, is not known (None)
    d.mkdir()
    (d / "a.h").write_text("#define CV_EXPR 2 * 10\n#define CV_ONE (25u) // watts\n#define CV_TWO 3\n"
                           "enum { CV_ENUM = 7, };\n")
    (d / "b.h").write_text("#if X\n#define CV_TWO 4\n#endif\n")
    monkeypatch.setattr(U, "FW_ROOT", str(tmp_path))
    assert [U.c_value(t) for t in ("CV_EXPR", "CV_ONE", "CV_TWO", "CV_ENUM", "12")] == [None, 25, None, 7, 12]


def test_prot_defaults_all_read_from_the_source():
    d = U.prot_defaults()                    # Aram's low 4: FakeRadio takes these, so a parse error shows here
    assert all(isinstance(d[n], int) for n in U.PROTECTIONS), d
    assert all(d[n] > 0 for n in U.PROTECTIONS if n != "tx_range"), d


def test_gap_left_a_bad_on_mark_waits_the_longest_timer(rig, tmp_path):
    radio, run = rig                         # Aram's low 5: an "on" mark with a field not a number keeps the margin
    ctx = type("C", (), {})()
    ctx.a = type("A", (), {"tot": 45})()
    ctx.wall = ctx.boot = lambda: 1000.0
    f = tmp_path / "mark"
    f.write_text("1000 1000 on x y")
    import unittest.mock
    with unittest.mock.patch.object(U, "gap_files", lambda c: [str(f)]):
        left, _ = U.gap_left(ctx, 30)
    assert left >= 30 + U.TIMER_LONGEST_S, left


def test_k2_watch_covers_the_send(krig, monkeypatch):
    radio, run = krig                        # Aram's 3: the watch's cap holds the send's time and 2 s after it
    caps, orig = [], KProbe.watch

    def spy(self, cap, *a, **kw):
        caps.append(cap)
        return orig(self, cap, *a, **kw)
    monkeypatch.setattr(KProbe, "watch", spy)
    code, out = run("K2")
    presses = [c for c in caps if c > 1.0]   # the 1 s one is a read before the presses
    assert presses and all(c >= U.K2_WATCH_S + U.X_RIG_KEY_S + U.X_UNKEY_S + 6 for c in presses), (caps, out)


def test_k2_watch_runs_its_time_past_a_slow_send(krig):
    radio, run = krig                        # Aram's 3: a 1.8 s U TUNER, keying 1.5 s after it ends: K2's own
    radio.slow_send, radio.late_key = 1.8, 1.5   # watch sees it (not the stop after the watch, as at 2.5 s)
    code, out = run("K2")
    assert code != 2 and "a short tune keys: U TUNER" in out, out
    assert not radio.tx and radio.keyups == 1, out


def test_prot_defaults_follow_the_firmware_table(xrig, monkeypatch, tmp_path):
    import re as _re                         # usbctl-keyed-10: the defaults from the source, #236's 20 W too
    h = open(os.path.join(U.FW_ROOT, "firmware", "txprotect", "txprotect.h")).read()
    watt, temp = (int(_re.search(r"#define\s+%s\s+(\d+)" % m, h).group(1))
                  for m in ("TXPR_WATT_HF_DEFAULT", "TXPR_TEMP_DEFAULT"))
    monkeypatch.setattr(U, "_prot_defaults", None)
    assert U.prot_defaults() == {"swr_trip": 3, "watt_prot": watt, "pa_limit": temp, "tx_range": 0}
    radio, run = xrig
    radio.settings[169][0] = 0
    monkeypatch.setattr(U, "_prot_defaults", None)
    monkeypatch.setattr(U, "FW_ROOT", str(tmp_path))   # no source: no default, so no key-up without R7's record
    assert set(U.prot_defaults().values()) == {None}
    code, out = run()
    assert code == 3 and radio.keyups == 0 and "watt protection as R7 found it, or the default" in out, out


def test_prot_defaults_follow_a_changed_source(monkeypatch, tmp_path):
    import re as _re                         # usbctl-keyed-12 DEF: a source whose defaults differ from this tree's
    import shutil as _sh
    for f in U.PROT_DEFAULT_SRC:
        d = tmp_path / os.path.dirname(f)
        d.mkdir(parents=True, exist_ok=True)
        _sh.copy(os.path.join(U.FW_ROOT, f), str(d))
    h = open(os.path.join(U.FW_ROOT, "firmware", "txprotect", "txprotect.h")).read()
    h, n = _re.subn(r"(#define\s+TXPR_WATT_HF_DEFAULT\s+)\d+", r"\g<1>17", h)
    h, m = _re.subn(r"(#define\s+TXPR_TEMP_DEFAULT\s+)\d+", r"\g<1>55", h)
    assert n == m == 1
    (tmp_path / "firmware" / "txprotect").mkdir(parents=True)
    (tmp_path / "firmware" / "txprotect" / "txprotect.h").write_text(h)
    monkeypatch.setattr(U, "FW_ROOT", str(tmp_path))
    monkeypatch.setattr(U, "_prot_defaults", None)
    got = U.prot_defaults()
    assert got["watt_prot"] == 17 and got["pa_limit"] == 55, got


def test_blocking_during_never_holds_the_watch():
    import time as _t
    stop = []

    def during(el, v, left):                 # Aram's 4: a read that blocks 0.6 s
        _t.sleep(0.6)
        if stop:
            raise U.Stop("from the read")
    during.blocks = True
    b = U.Beside(during)
    t0 = _t.monotonic()
    b.poll(0, {}, 3)
    b.poll(0.1, {}, 2.9)
    assert _t.monotonic() - t0 < 0.45        # two passes, each waiting one watch pass at most
    b.finish()                               # the first read ends clean
    stop.append(1)
    b.poll(0.2, {}, 2.8)
    with pytest.raises(U.Stop):
        b.finish()


def test_unkey_paths_clears_cw_text_ahead_of_ptt_off(trig):
    radio, run = trig                        # Aram's 5: TEXT_SEND clear, then PTT off, in the unkey's link session
    radio.stuck = {"cat", "link", "lapse", "timer"}
    code, out = run("T2", "--paths", "cat", "--tx", "--count", "1")
    seq = [(m, bytes(p)) for k, m, p in radio.sent if k != "cat"]
    clears = [i for i, s in enumerate(seq) if s == (U.TEXT_SEND, bytes([U.CW_TARGET, U.TS_CLEAR]))]
    assert code == 2 and clears, out
    assert all(i + 1 < len(seq) and seq[i + 1][0] == T.PTT and seq[i + 1][1][:1] == b"\x00" for i in clears), seq


def test_tx_lock_read_before_each_key_up(xrig):
    radio, run = xrig                        # Aram's low 2: the lock turned on after the first key-up stops the row
    radio.settings[169][0] = 0
    radio.events.append((1.0, lambda r: r.settings[169].__setitem__(0, 1)))
    code, out = run("--max-step", "2")
    assert code == 2 and radio.keyups == 1 and "TX lock as at the start" in out, out


def test_t3_sessions_built_through_ctx(trig, monkeypatch):
    radio, run = trig                        # Aram's low 3: T3's held CAT and link sessions get Ctx's narrowing
    made = []
    for name in ("new_cat", "new_link"):
        orig = getattr(U.Ctx, name)
        monkeypatch.setattr(U.Ctx, name, (lambda o, n: lambda self, *a, **kw: (made.append(n), o(self, *a, **kw))[1])(orig, name))
    radio.settings[169][0] = 0
    run("T3", "--paths", "cat,link", "--tx", "--case", "cat", "--hold", "3")
    run("T3", "--paths", "cat,link", "--tx", "--case", "close", "--hold", "3")
    assert "new_cat" in made and "new_link" in made


def test_t3_every_port_gets_ctx_narrowing(trig, monkeypatch):
    radio, run = trig                        # usbctl-keyed-12, Aram's low 3: each port T3 opens, its held ones too,
    opened, given = [], []                   # gets its Cat or Link from Ctx's new_cat or new_link
    init = FakePort.__init__

    def counted(self, *a, **kw):
        init(self, *a, **kw)
        opened.append(self)
    monkeypatch.setattr(FakePort, "__init__", counted)
    for name in ("new_cat", "new_link"):
        orig = getattr(U.Ctx, name)
        monkeypatch.setattr(U.Ctx, name, (lambda o: lambda self, port, *a, **kw: (given.append(port), o(self, port, *a, **kw))[1])(orig))
    radio.settings[169][0] = 0
    for case in ("cat", "close"):
        del opened[:], given[:]
        run("T3", "--paths", "cat,link", "--tx", "--case", case, "--hold", "3")
        missed = [p for p in opened if not any(p is g for g in given)]
        assert opened and not missed, (case, len(opened), len(missed))


@pytest.mark.parametrize("case", ["repeats", "close"])
def test_t3_next_cat_session_settles_after_the_held_link(trig, monkeypatch, case):
    radio, run = trig                        # usbctl-keyed-13 (#215): T3's held link session closes in drop(); the
    seen = []                                # next CAT session on the same Ctx reads 0x2E first, as after ctx.link()
    row = U.ROWS["T3"]

    def then_cat(ctx):
        res = row(ctx)
        n = len(radio.sent)
        with ctx.cat() as c:
            c.send(0x0B)
        seen.extend(m for k, m, p in radio.sent[n:] if k == "cat")
        return res
    monkeypatch.setitem(U.ROWS, "T3", then_cat)
    radio.settings[169][0] = 0
    code, out = run("T3", "--paths", "cat,link", "--tx", "--case", case, "--hold", "3")
    assert seen[:1] == [0x2E] and 0x0B in seen, (seen, out)
    assert not radio.tx


def test_t1_tries_go_through_k2_press_watch(trig, tmp_path):
    radio, run = trig                        # review-keyed-5 T: the probe's watch names the leaked key-up
    radio.settings[169][0] = 1
    orig = radio.key

    def leaky(src):
        lock = radio.settings[169][0]
        radio.settings[169][0] = 0
        try:
            return orig(src)
        finally:
            radio.settings[169][0] = lock
    radio.key = leaky
    code, out = run("T1", "--paths", "link", "--tx", "--count", "1")
    assert code == 2 and "(probe: TX" in out, out


def test_press_rows_are_tx_rows(krig):
    import fcntl
    radio, run = krig                        # review-keyed-5 U: R11 takes the key lock (PRESS_ROWS)
    _r11_rig(radio)
    os.makedirs(U.KEY_DIR, exist_ok=True)
    fd = os.open(os.path.join(U.KEY_DIR, U.KEY_LOCK), os.O_RDWR | os.O_CREAT)
    try:
        fcntl.flock(fd, fcntl.LOCK_EX | fcntl.LOCK_NB)
        code, out = run("R11", "--paths", "cat,link,rig")
        assert code == 3 and "another keyed run" in out, out
    finally:
        os.close(fd)


def test_cat_press_flag_follows_tx():
    import types
    for tx in (False, True):                 # review-keyed-5 U: ctx.cat's press flag is --tx, never forced
        ctx = types.SimpleNamespace(a=types.SimpleNamespace(tx=tx), cat_only=None, cat_keys=False, clock=lambda: 0.0,
                                    log=None, t0=0.0)
        assert U.Ctx.new_cat(ctx, FakePort(FakeRadio(Clock()))).press is tx


def test_main_refuses_tot_not_positive(xrig, capsys):
    radio, run = xrig                        # review-keyed-5 U: main's own --tot check, before any set-up
    code, out = run("--tot", "0")
    assert code == 3 and "--tot not a positive finite number" in capsys.readouterr().out + out
    assert radio.keyups == 0


# --- review-keyed-6: a reply with no value, T1-T3 and every protection, R7's record left by a run cut short
KEYED_ROWS = ["X", "K1", "K2", "K3", "K4", "R11", "T1", "T2", "T3"]
PROT_ITEMS = [(426, "SWR trip", 0), (490, "TX range", 3), (673, "watt protection", 0), (878, "PA temperature limit", 90)]


def _keyed(xrig, krig, trig, row):
    """One keyed row's rig, run and the presses it tried: the radio's key() counted, the TX lock's refusal too."""
    radio, run = xrig if row == "X" else trig if row[0] == "T" else krig
    if row == "R11":
        _r11_rig(radio)
    radio.settings[169][0] = 1 if row == "T1" else 0
    presses, key = [], radio.key
    radio.key = lambda src: (presses.append(src), key(src))[1]
    args = {"X": (), "R11": ("R11", "--paths", "cat,link,rig"),
            "T1": ("T1", "--paths", "link", "--tx", "--count", "1"),
            "T2": ("T2", "--paths", "link", "--tx", "--count", "1"),
            "T3": ("T3", "--paths", "cat,link", "--tx", "--case", "repeats", "--hold", "3")}.get(row, (row,))
    return radio, presses, lambda: run(*args)


@pytest.mark.parametrize("row", KEYED_ROWS)
@pytest.mark.parametrize("item,what,val", PROT_ITEMS)
def test_each_protection_off_or_out_refuses_every_keyed_row(xrig, krig, trig, row, item, what, val):
    radio, presses, run = _keyed(xrig, krig, trig, row)   # review-keyed-6 low 3: T1-T3, the SWR trip, the TX range
    radio.settings[item][0] = val
    code, out = run()
    assert code == 3 and radio.keyups == 0 and not radio.tx and not presses, (presses, out)
    assert f"{what} on" in out and "(off or out)" in out, out


@pytest.mark.parametrize("row", KEYED_ROWS)
@pytest.mark.parametrize("item,what,val", PROT_ITEMS)
def test_a_protection_reply_with_no_value_refuses_every_keyed_row(xrig, krig, trig, row, item, what, val):
    radio, presses, run = _keyed(xrig, krig, trig, row)   # review-keyed-6 low 1: the TX range's 0, 0, 0 passed
    radio.noval = {item}
    code, out = run()
    assert code == 3 and radio.keyups == 0 and not radio.tx and not presses, (presses, out)
    assert f"{what} on" in out and "(no value" in out, out


def _r7_out(tmp_path, out):
    return out + "".join(f.read_text() for f in (tmp_path / "run").glob("R7-*.csv"))


@pytest.mark.parametrize("item,name,bad", [(426, "swr_trip", 0), (673, "watt_prot", 0), (878, "pa_limit", 90)])
def test_r7_cut_record_off_says_what_is_wrong_and_how_to_clear_it(rig, tmp_path, item, name, bad):
    import json
    radio, run = rig                         # review-keyed-6 low 2: setting the radio alone never cleared it
    live = radio.settings[item][0]
    U.r7_write({name: {"v": bad, "restored": False}})
    code, out = run("R7", "--paths", "link")
    rec = json.load(open(os.path.join(U.KEY_DIR, U.R7_RECORD)))
    assert code == 1 and rec[name] == {"v": bad, "restored": False} and radio.settings[item][0] == live, (rec, out)
    text = _r7_out(tmp_path, out)
    assert U.R7_RECORD in text and "cut short" in text and "--r7-redo" in text, text


@pytest.mark.parametrize("item,name,bad", [(426, "swr_trip", 0), (673, "watt_prot", 0), (878, "pa_limit", 90)])
def test_r7_redo_replaces_a_cut_record_off_with_the_radio_value(rig, item, name, bad):
    import json
    radio, run = rig
    live = radio.settings[item][0]
    U.r7_write({name: {"v": bad, "restored": False}})
    code, out = run("R7", "--paths", "link", "--r7-redo")
    rec = json.load(open(os.path.join(U.KEY_DIR, U.R7_RECORD)))
    assert code == 0 and rec[name] == {"v": live, "restored": True} and radio.settings[item][0] == live, (rec, out)


@pytest.mark.parametrize("item,name,bad", [(426, "swr_trip", 0), (673, "watt_prot", 0), (878, "pa_limit", 90)])
def test_r7_redo_never_records_an_off_value(rig, tmp_path, item, name, bad):
    import json
    radio, run = rig
    radio.settings[item][0] = bad
    U.r7_write({name: {"v": bad, "restored": False}})
    code, out = run("R7", "--paths", "link", "--r7-redo")
    rec = json.load(open(os.path.join(U.KEY_DIR, U.R7_RECORD)))
    assert code == 1 and rec[name] == {"v": bad, "restored": False} and radio.settings[item][0] == bad, (rec, out)
    assert "not recorded, not changed" in _r7_out(tmp_path, out), out


def test_r7_redo_keeps_a_cut_record_on_and_in_range(rig):
    import json
    radio, run = rig                         # only a record off or out is replaced: one in range is restored as before
    radio.settings[426][0] = 10
    U.r7_write({"swr_trip": {"v": 4, "restored": False}})
    code, out = run("R7", "--paths", "link", "--r7-redo")
    rec = json.load(open(os.path.join(U.KEY_DIR, U.R7_RECORD)))
    assert rec["swr_trip"] == {"v": 4, "restored": True} and radio.settings[426][0] == 4, (rec, out)


LOCK_TIMER = [(169, "TX lock"), (437, "TX timer")]


@pytest.mark.parametrize("row", KEYED_ROWS)
@pytest.mark.parametrize("item,what", LOCK_TIMER)
def test_a_lock_or_timer_reply_with_no_value_refuses_every_keyed_row(xrig, krig, trig, row, item, what):
    radio, presses, run = _keyed(xrig, krig, trig, row)   # usbctl-lows round 2: a lock with no value is never off
    radio.noval = {item}
    code, out = run()
    assert code == 3 and radio.keyups == 0 and not radio.tx and not presses, (presses, out)
    assert "(no value" in out, out
