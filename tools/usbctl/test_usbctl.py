"""Host tests for tools/usbctl: every row type against a fake radio (CAT and link on one fake port, a fake probe,
a fake clock), the refusals, the failed-unkey path, and CAT rows against tools/catsim (firmware/build/catsim)."""
import errno
import io
import json
import os
import re
import struct
import types
import subprocess
import sys
import warnings

import pytest

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import usbctl as U  # noqa: E402

T = U.T
REPO = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", ".."))
RIGCTL_CHECK = U.rigctl_check                  # the real one: _key_dir puts a stand-in in its place
CATSIM = os.path.join(REPO, "firmware", "build", "catsim")


def fw_unit(wpm):
    """The CW unit in s as the firmware keys it: div_round(1200, wpm) whole ms (cwtext.c:40, :46)."""
    return (1200 + wpm // 2) // wpm / 1000


SAID = ("--owner-said-tune", "1970-01-01T00:16Z")      # the made-up clock starts at 1000 s, 00:16:40


class Clock:
    def __init__(self):
        self.now = 1000.0

    def __call__(self):
        return self.now

    def sleep(self, s):
        self.now += max(0.0, s)


def port_rule(radio, rigctl):
    """As the radio and the port are: while a link session is open every packet goes to the link, so rigctl gets no answer,
    and while another program holds the port exclusively rigctl can't open it. radio.rig_shut keeps those calls."""
    def ruled(argv, **kw):
        if radio.link_mode or radio.excl is not None:
            radio.rig_shut.append(argv[7:])
            return subprocess.CompletedProcess(argv, 2, "", "no answer: the port is another's")
        return rigctl(argv, **kw)
    return ruled


class FakeRadio:
    """CAT and the link on one port, as the firmware glue: a HELLO claims the port until it closes."""

    def __init__(self, clock):
        self.clock, self.excl, self.rig_shut = clock, None, []
        for n in ("rigctl", "rigctl_rx"):
            if hasattr(self, n):
                setattr(self, n, port_rule(self, getattr(self, n)))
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
        self.fm_top = None                 # usbctl-steptop: FM's top; set, STATE carries both tops (bytes 19, 20)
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
            reads = {**U.CAT_READS, 3: 2} if self.cw_side else U.CAT_READS   # cw_side: a fault, CW-L read back as 2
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
            if c == "l" and getattr(self, "no_levels", False):
                out.append("Invalid parameter")     # Hamlib 4.7.2: no levels in the driver, on stdout, exit 0
            elif c == "l":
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

    watts_max, step_ends_watts = 200, True          # the watt protection; False: an image before watts-power

    def state(self):
        return struct.pack("<IIBBHHBhh", self.fa, self.fb if self.split else self.fa, U.CAT_TO_LINK.get(self.ma, 6),
                           self.split << 1, 2400, 0, self.step,
                           self.rit, self.xit) + (b"" if self.fm_top is None else bytes([self.top, self.fm_top]))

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
                    elif name == "p" and U.POWER_WATTS in self.settings:
                        if v > self.watts_max:
                            return r(T.ERROR, bytes([3, m, seq, 0]))
                        self.settings[U.POWER_WATTS][0] = v
                    elif name == "step":
                        if U.POWER_WATTS in self.settings and self.step_ends_watts:
                            self.settings[U.POWER_WATTS][0] = 0          # watts-power: the last one set is the power
                        fm = self.fm_top is not None and self.ma == U.CAT_FM
                        self.step = min(self.fm_top if fm else self.top, max(1, v))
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
        if radio.excl is not None:
            raise OSError(errno.EBUSY, "the port is held exclusively")
        self.r = radio

    def excl(self):
        self.r.excl = self

    def share(self):
        if self.r.excl is self:
            self.r.excl = None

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
        self.share()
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

    def image_differs(self):
        return getattr(self.r, "other_image", None)

    def watch(self, cap_s, clock=None):       # one pass before anything is set (look); XProbe and KProbe have more
        r = self.r

        class One:
            def next(self, timeout):
                return r.clock(), {"txrx": int(r.tx)}

            def close(self):
                pass
        return One()

    def fm_hi(self):                  # Probe.fm_hi: None, an image without #318
        return getattr(self.r, "fm_hi", None)

    def meter_curve(self):            # Probe.meter_curve: False, an image that scales its record's watts
        return getattr(self.r, "curve", False)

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


def test_r2_cw_code_not_kept_fails(rig):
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


def slow_unkey(radio, src, ms):
    """The radio takes ms to unkey on src's PTT off."""
    real, tick, due = radio.unkey, radio.tick, []

    def unkey(s, reason=0):
        if s != src or not radio.tx:
            return real(s, reason)
        if not due:
            due.append(radio.clock() + ms / 1000)
        return False

    def late():
        tick()
        if due and radio.tx and radio.clock() >= due[0]:
            real(src)
            if src == "link":
                radio.push(T.PTT_STATE, bytes([0, 0, 0]))
    radio.unkey, radio.tick = unkey, late


@pytest.mark.parametrize("ms,want", [(250, 0), (420, 1), (5000, 2)])
def test_t2_judges_the_unkey_by_what_the_passes_allow(trig, ms, want):
    """Passes 100 ms apart: off at 250 ms is first read at 300, which is no late unkey; on at 400 is one; staying on stops."""
    radio, run = trig
    radio.settings[169][0] = 0
    slow_unkey(radio, "cat", ms)
    code, out = run("T2", "--paths", "cat", "--tx", "--count", "1")
    assert code == want and not radio.tx, out


@pytest.mark.parametrize("on,off,good", [(None, 40, True), (224, 393, True), (299, 525, True), (299, 526, False),
                                         (300, 340, False), (None, 526, False), (None, None, False)])
def test_t2_unkey_figures(on, off, good):
    ctx = types.SimpleNamespace(rec=lambda path, what, want, got, ok, note="": ok)
    assert U.t_off(ctx, "link", {"on_ms": on, "unkey_ms": off}) is good


def test_t2_a_refused_ptt_ends_with_the_radio_s_reason(trig):
    radio, run = trig
    radio.settings[169][0] = 0
    radio.key = lambda src: False
    code, out = run("T2", "--paths", "link", "--tx", "--count", "1")
    assert code == 2 and "refused by the TX check (PTT_STATE reason 1, check 51)" in out and radio.keyups == 0, out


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
@pytest.fixture(scope="session")
def catsim_built():
    """Built here (a few files, the host's compiler), never skipped: a test left out in silence proves nothing."""
    p = subprocess.run(["make", "-s", "-C", os.path.join(REPO, "firmware"), "build/catsim"], stdin=subprocess.DEVNULL,
                       stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True, timeout=600)
    assert p.returncode == 0 and os.access(CATSIM, os.X_OK), "make -C firmware build/catsim failed: " + p.stdout[-800:]


@pytest.fixture
def catsim(tmp_path, catsim_built):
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


def test_catsim_rig_path(catsim, tmp_path, monkeypatch):
    if not U.shutil.which("rigctl"):
        warnings.warn("test_catsim_rig_path not run: it needs Hamlib's rigctl on PATH")   # said without -rs too
        pytest.skip("needs Hamlib's rigctl on PATH")
    monkeypatch.setenv("OPENPMR_TEST_RIGCTL", U.shutil.which("rigctl"))   # named, and only on catsim's pty
    out = io.StringIO()
    code = U.main(["R1", "--points", "2", "--run", str(tmp_path / "run"), "--port", catsim, "--paths", "cat,rig"],
                  out=out)
    assert code == 0, out.getvalue()


# --- tools/testguard.py: in a test no real port, rigctl or openocd is opened or started
@pytest.mark.parametrize("kind", ["device", "file", "link"])
def test_a_test_opens_only_a_pty(tmp_path, monkeypatch, kind):
    f = tmp_path / "ttyACM0"
    f.write_bytes(b"")
    (tmp_path / "l").symlink_to(f)
    port = {"device": "/dev/ttyACM0", "file": str(f), "link": str(tmp_path / "l")}[kind]
    real = os.open                           # the radio lock (tools/radiolock.py) is opened before the port is looked at
    monkeypatch.setattr(U.rx.os, "open", lambda p, *a, **k: real(p, *a, **k) if os.path.basename(p) == "radio.lock"
                        else pytest.fail(f"opened {p}"))
    out = io.StringIO()
    assert U.main(["R2", "--run", str(tmp_path / "run"), "--port", port, "--paths", "cat"], out=out) == 3
    assert "refused: in a test, and " in out.getvalue()
    with pytest.raises(U.rx.Refused, match="is not a pty"):
        U.rx.Port(port)


@pytest.mark.parametrize("port,named", [("/dev/pts/0", False), ("/dev/ttyACM0", True), ("/dev/pts/0", "gone")])
def test_a_test_runs_only_a_named_rigctl_on_a_pty(tmp_path, monkeypatch, port, named):
    """A tripwire rigctl first on PATH, as a real one would be: never run, by a call or by answer()."""
    ran, f = tmp_path / "ran", tmp_path / "rigctl"
    f.write_text(f"#!/bin/sh\necho x >>{ran}\n")
    f.chmod(0o755)
    monkeypatch.setenv("PATH", str(tmp_path))
    monkeypatch.delenv("OPENPMR_TEST_RIGCTL", raising=False)
    if named:
        monkeypatch.setenv("OPENPMR_TEST_RIGCTL", str(tmp_path / "none") if named == "gone" else str(f))
    r = U.Rig(port)
    for call in (r, r.answer):
        with pytest.raises(U.Refused, match="in a test"):
            call("f")
    assert not ran.exists()


def test_a_test_watches_only_with_the_standin(tmp_path, monkeypatch):
    ran, f = tmp_path / "ran", tmp_path / "openocd"
    f.write_text(f"#!/bin/sh\necho x >>{ran}\n")
    f.chmod(0o755)
    monkeypatch.setenv("PATH", str(tmp_path))
    for v in (None, str(tmp_path / "none"), str(f)):
        monkeypatch.delenv("OPENPMR_TEST_OPENOCD", raising=False)
        if v:
            monkeypatch.setenv("OPENPMR_TEST_OPENOCD", v)
        with pytest.raises(U.Stop, match="in a test"):
            w = U.Watch({"txrx": (0x24000100, 1)}, 1, [])
            w.p.wait(5)
    assert not ran.exists()


def test_an_injected_runner_gets_no_name_it_could_start(tmp_path, monkeypatch):
    """A test's own run or popen that passes its argv on: nothing on PATH is started."""
    ran = tmp_path / "ran"
    for name in ("rigctl", "openocd"):
        (tmp_path / name).write_text(f"#!/bin/sh\necho x >>{ran}\n")
        (tmp_path / name).chmod(0o755)
    monkeypatch.setenv("PATH", str(tmp_path))
    r = U.Rig("/dev/pts/0", run=lambda argv, **kw: subprocess.run(argv, **kw))
    for call in (r, r.answer):
        with pytest.raises((OSError, U.Stop, U.Refused)):
            call("f")
    with pytest.raises((OSError, U.Stop)):
        w = U.Watch({"txrx": (0x24000100, 1)}, 1, [], popen=lambda argv, **kw: subprocess.Popen(argv, **kw))
        w.p.wait(5)
    assert not ran.exists()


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
        self.prange, self.swr, self.pa, self.mv, self.fwd, self.flags_x = 0, 1.2, 30, 13000, 0.1, 0
        self.swr_trips, self.events, self.bad_read, self.rig_cmds, self.key_at = 0, [], False, [], []
        self.key_ma, self.exit_unkeys = [], True
        self.touch = {"keys": 7, "detents": 40, "knob": 2, "ptt": 3}      # the firmware's counts since start

    def key(self, src):
        self.touch["ptt"] += 1               # Pmr171Ptt_Press: every source, a refused one too
        ok = super().key(src)
        if ok:
            self.flags_x = 0
            self.key_at.append(self.clock())
            self.key_ma.append(self.ma)      # the mode keyed: the row puts the radio's own back after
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
        """One process a call, or a line to the held one. As Hamlib: `t` after a `T` in one call answers what was set, not what the radio did
        (its driver saves every set); rig_reads: a driver that reads the radio after the set and gives a refusal back."""
        args, out, err, i, mem = argv[7:], [], [], 0, None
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
                mem = args[i + 1]
                if getattr(self, "rig_reads", False) and mem == "1" and not self.tx:
                    mem = "0"
                    err.append("set_ptt: error = Command rejected by the rig")
                i += 2
            elif c == "t":
                out, i = out + [str(int(self.tx)) if mem is None else mem], i + 1
            else:
                raise AssertionError(c)
        self.clock.now += 0.1
        if not kw.get("held") and self.src == "rig" and self.exit_unkeys and "rig" not in self.stuck:
            self.unkey("dtr")                    # a one-shot rigctl's exit drops DTR: the radio ends its key-up
        return subprocess.CompletedProcess(argv, 0, "\n".join(out) + "\n", "\n".join(err))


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
        if r.clock() >= getattr(r, "swr_said_at", float("inf")):   # the record's reason, later than TX off
            r.reason, r.swr_said_at = 1, float("inf")
        if r.bad_read and r.tx:
            raise U.Stop("a failed probe read: openocd reported an error or a word was missing")
        w = [0x54584C33, r.keyups, r.txl_hz, r.keyed_ms, int(r.fwd * 1000), 0, int(r.swr * 100)] + [0] * 8
        w[10] = getattr(r, "scale", 100) << 16 | 100   # the forward trim and the meter scale, percent
        w[11], w[12] = int(r.tx) | r.reason << 8 | r.flags_x, (r.pa & 0xFFFF) << 16 | (r.pa & 0xFFFF)
        v = {"txrx": int(r.tx), "step": 25 - r.step, "dial": r.fa + r.dial_off,
                           "mode": 5 if r.ma == 6 else r.ma, "swr": r.swr, "fwd": r.fwd if r.tx else 0.0, "pa": r.pa,
                           "pa_known": 1, "volts": r.mv // 10, "range": r.prange, "txl": w, **r.touch}
        for k in (U.X_OPTIONAL if getattr(r, "no_live", False) else ()):
            v.pop(k, None)                            # an image without them: txlast's words
        return r.clock(), v

    def close(self):
        hook = getattr(self.r, "close_hook", None)
        if hook is not None and self.r.keyups:     # a close after a key-up: the test's hang or failure
            hook()


class XProbe(FakeProbe):
    def plans(self):
        return {1: [(7000000, 7200000, "40 m"), (14000000, 14350000, "20 m"), (28000000, 29700000, "10 m")], 2: [], 3: [], 4: [], 5: []}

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


def timer_sets(radio):
    return [struct.unpack_from("<i", p, 2)[0] for k, m, p in radio.sent
            if k != "cat" and m == T.SET_VALUE and struct.unpack_from("<H", p)[0] == U.ITEM + 437]


def x_keyups(tmp_path):
    import csv
    import glob
    (f,) = glob.glob(str(tmp_path / "run" / "X-*-keyups.csv"))
    return list(csv.DictReader(open(f)))


def test_x_one_keyup_and_only_allowed_frames(xrig, tmp_path):
    radio, run = xrig
    code, out = run("--secs", "3")
    assert code == 0, out
    assert radio.keyups == 1 and not radio.tx and radio.txl_hz == 7165000 and radio.key_ma == [6]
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
    code, out = run(*SAID)
    assert code == 0, out
    rows = x_keyups(tmp_path)
    assert [r["tries"] for r in rows] == ["1", "2", "3"] and rows[2]["stop"] == ""
    assert rows[0]["stop"].startswith("the radio's SWR trip in the first second; keying again") and rows[0]["reason"] == "1"
    assert radio.key_at[1] - radio.key_at[0] < 30 and radio.keyups == 3


@pytest.mark.parametrize("late,ends", [(0.2, "the radio's SWR trip in the first second; keying again"), (3.0, "the radio unkeyed by itself")])
def test_x_reads_on_for_a_trip_recorded_late(xrig, tmp_path, late, ends):
    """24 Dec 2026, 20 m: the probe read TX off a pass before the radio's record gave the SWR trip as the reason."""
    radio, run = xrig
    radio.events.append((0.3, lambda r: (r.unkey("swr"), setattr(r, "swr_said_at", r.clock() + late))))
    code, out = run(*SAID)
    rows = x_keyups(tmp_path)
    assert rows[0]["stop"].startswith(ends), (code, rows[0]["stop"])
    assert not radio.tx and (radio.keyups == 2 if late < 1 else code == 2 and radio.keyups == 1)


def test_x_counts_a_late_trip_from_when_tx_went_off(xrig, tmp_path):
    """Aram's review of #414: a trip just before 1 s, its reason read after it, was taken as one past the first second."""
    radio, run = xrig
    radio.events.append((0.8, lambda r: (r.unkey("swr"), setattr(r, "swr_said_at", r.clock() + 0.35))))
    code, out = run(*SAID)
    rows = x_keyups(tmp_path)
    assert rows[0]["stop"].startswith("the radio's SWR trip in the first second; keying again"), (code, rows[0]["stop"])
    assert not radio.tx and radio.keyups == 2


def test_x_says_when_its_own_swr_limit_ended_the_keyup(xrig, tmp_path):
    """24 Dec 2026: the row said the radio had tripped, but its record said "no trip": this script's limit came first."""
    radio, run = xrig
    radio.swr = 5.0
    code, out = run()
    rows = x_keyups(tmp_path)
    assert rows[0]["stop"].startswith("SWR 5.00, over this script's limit of 3, in the first second"), (code, out)
    assert rows[0]["reason"] == "0" and "the radio's SWR trip" not in out


def test_x_no_match_goes_to_next_band_after_the_gap(xrig, tmp_path):
    radio, run = xrig
    radio.swr_trips = 3
    code, out = run(*SAID, "--bands", "40m,20m=14250000")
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
    assert [r["step"] for r in x_keyups(tmp_path)] == ["1", "2", "3"] and 60 in timer_sets(radio)
    assert all(b - a >= 30 for a, b in zip(radio.key_at, radio.key_at[1:]))


def test_x_power_step_map():
    assert [U.x_d0(0, s) for s in (1, 2, 3, 25)] == [0, 10, 15, 100]
    assert U.x_d0(1, 2) == 10 and U.cat_power_step(1, 100) == 25
    with pytest.raises(U.Refused):
        U.x_d0(1, 3)


class _Popen:
    """openocd's output for the watch's loop: a word only where the loop echoes its mdw, with the empty line after it, for
    a bare mdw inside a loop prints nothing (openocd 0.12, on the radio and in the test below)."""
    def __init__(self, lines):
        self.lines, self.stdout, self.argv = lines, None, None

    def __call__(self, argv, **kw):
        self.argv = argv
        said = [(int(a, 16), int(n)) for a, n in re.findall(r"echo \[mdw (0x[0-9a-f]{8}) (\d+)\]", " ".join(argv))]
        self.stdout = iter([x for ln in self.lines for x in ([ln] if not ln.startswith("0x") else [ln, ""] if any(
            a <= int(ln[:10], 16) < a + 4 * n for a, n in said) else [])])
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
    assert all(f"echo [mdw {r}]" in w.loop for r in ("0x24000100 1", "0x24000300 15", "0x24000204 1"))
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
    for bad in ("mdw 0x24000100 1", "echo [mdw 0x24000100 1; halt]", "echo [mdw 0x24000100 [halt]]", "echo [mww 0x24000100 1]"):
        with pytest.raises(U.Refused):
            U.watch_guard(w.loop.replace("echo [mdw 0x24000100 1]", bad))


# openocd's mdw as a proc that gives its text back, as the real one does; each word reads as its own address
MDW_PROC = ('proc mdw {a n} {set o ""; for {set i 0} {$i < $n} {incr i} {set x [expr {$a + 4 * $i}]; if {$i % 8 == 0} '
            '{append o [format "0x%08x: " $x]}; append o [format "%08x " $x]; if {$i % 8 == 7 || $i == $n - 1} '
            '{append o "\\n"}}; return $o}')


def test_the_watch_reads_through_the_real_openocd(monkeypatch, tmp_path):
    """The watch's own command line on the real openocd, its dummy adapter and no target, so mdw is MDW_PROC. `version`,
    a command of openocd's own, shows the rule: bare in a loop it prints nothing, echoed it prints."""
    exe = U.shutil.which("openocd")
    if not exe:
        import warnings
        warnings.warn("test_the_watch_reads_through_the_real_openocd not run: it needs openocd on PATH")
        pytest.skip("needs openocd on PATH")
    cfg = ["-c", "adapter driver dummy", "-c", "transport select jtag", "-c", "gdb_port disabled; tcl_port disabled; "
           "telnet_port disabled", "-c", MDW_PROC]
    said = []
    for cmd in ("version", "echo [version]"):
        p = subprocess.run([exe, *cfg, "-c", 'for {set i 0} {$i < 1} {incr i} { echo "ux"; %s; echo "ux-end" }' % cmd,
                            "-c", "shutdown"], stdin=subprocess.DEVNULL, stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
                           text=True, timeout=30).stdout
        assert "ux\n" in p and "ux-end" in p, p[-600:]
        said.append(p.split("ux\n", 1)[1].split("ux-end")[0].strip())
    assert said[0] == "" and "Open On-Chip Debugger" in said[1]
    dummy = tmp_path / "ocd-dummy"           # the one script tools/testguard.py lets start it, the dummy adapter first
    dummy.write_text('#!/bin/sh\nexec %s -c "adapter driver dummy" "$@"\n' % os.path.realpath(exe))
    dummy.chmod(0o755)
    monkeypatch.setenv("OPENPMR_TEST_OPENOCD", str(dummy))
    w = U.Watch({"txrx": (0x24000101, 1), "txl": (0x24000300, 60)}, 0.5, cfg)
    try:
        for _ in range(3):
            _, v = w.next(20.0)
            assert v == {"txrx": 1, "txl": [0x24000300 + 4 * i for i in range(15)]}
    finally:
        w.close()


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


def test_parse_state_step_tops():
    base = struct.pack("<IIBBHHBhh", 7074000, 7074000, 5, 0, 2400, 0, 25, 0, 0)
    s = U.parse_state(base + bytes([30, 25]))
    assert (s["power_step"], s["step_top"], s["step_fm_top"]) == (25, 30, 25)
    s = U.parse_state(base)                      # an older, shorter frame
    assert s["step_top"] is None and s["step_fm_top"] is None and s["power_step"] == 25


def test_r4_fm_holds_at_its_top_and_checks_the_rest_outside_fm(rig, tmp_path):
    radio, run = rig
    radio.top, radio.fm_top, radio.ma = 30, 25, U.CAT_FM
    code, out = run("R4", "--paths", "link")
    assert code == 0, out
    csv = next((tmp_path / "run").glob("R4-*.csv")).read_text()
    assert csv.count("held at the FM top") == 2 * 5             # STATE and probe rows of steps 26-30
    assert csv.count("step by STATE_SET, STATE, outside FM") == 5
    assert "35/35 steps read back, 5 held at the mode's top" in out, out
    assert radio.ma == U.CAT_FM and radio.step == 1             # the mode and step put back


def test_r4_fm_top_missed_fails(rig, tmp_path):
    radio, run = rig
    radio.top, radio.ma = 30, U.CAT_FM
    radio.fm_top = 26                           # a radio letting step 26 through in FM while STATE says 25
    radio.state = lambda: FakeRadio.state(radio)[:-1] + bytes([25])
    code, out = run("R4", "--paths", "link")
    assert code != 0, out


@pytest.mark.parametrize("fm_top", [10, 26, 0])
def test_r4_a_wrong_fm_top_told_by_state_fails(rig, tmp_path, fm_top):
    radio, run = rig
    radio.top, radio.ma, radio.fm_top = 30, U.CAT_FM, fm_top    # held where STATE says, so only the cross-check sees it
    code, out = run("R4", "--paths", "link")
    assert code != 0, out
    assert "STATE's FM top" in next((tmp_path / "run").glob("R4-*.csv")).read_text()


def test_r4_a_top_of_0_fails(rig, tmp_path):
    radio, run = rig
    radio.fm_top = 25
    radio.state = lambda: FakeRadio.state(radio)[:-2] + bytes([0, 25])
    code, out = run("R4", "--paths", "link")
    assert code != 0, out                       # a reported 0 is a value, not a frame without the tops


def test_r4_fm_put_back_when_the_mode_change_gets_no_answer(rig, monkeypatch):
    radio, run = rig
    radio.top, radio.fm_top, radio.ma = 30, 25, U.CAT_FM
    real, lost = U.Link.state_set, []

    def state_set(self, hz=None, mode=None, step=None):
        got = real(self, hz=hz, mode=mode, step=step)
        if mode == U.LINK_USB and not lost:
            lost.append(radio.ma)               # the radio took it, the answer never came
            raise U.LinkLost("no answer")
        return got
    monkeypatch.setattr(U.Link, "state_set", state_set)
    code, out = run("R4", "--paths", "link")
    assert code != 0 and lost and lost[0] != U.CAT_FM, out
    assert radio.ma == U.CAT_FM, out


@pytest.mark.parametrize("ends", [True, False])
@pytest.mark.parametrize("row,paths", [("R4", "link"), ("R4", "cat,link"), ("R10", "cat,link,rig")])
def test_power_found_in_watts_is_put_back_in_watts(rig, row, paths, ends):
    """watts-app: the step a row sets ends watts, so the step alone put back left the radio at another power"""
    radio, run = rig
    radio.settings[U.POWER_WATTS], radio.step, radio.step_ends_watts = [55, 0, 200], 7, ends
    code, out = run(row, "--paths", paths)
    assert code == 0, out
    assert radio.settings[U.POWER_WATTS][0] == 55 and radio.step == 7, out


@pytest.mark.parametrize("row,paths", [("R4", "link"), ("R10", "cat,link,rig")])
def test_watts_the_radio_wont_take_back_fail_loudly(rig, row, paths):
    radio, run = rig
    radio.settings[U.POWER_WATTS], radio.watts_max = [55, 0, 200], 40       # the watt protection lowered meanwhile
    code, out = run(row, "--paths", paths)
    assert code == 1 and "THE POWER IS NOT AS FOUND, it was 5.5 W" in out, out


@pytest.mark.parametrize("row,paths", [("R4", "link"), ("R10", "cat,link,rig")])
def test_watts_that_cant_be_read_set_nothing(rig, row, paths):
    radio, run = rig
    radio.settings[U.POWER_WATTS], radio.step = [55, 0, 200], 7
    radio.noval.add(U.POWER_WATTS)
    code, out = run(row, "--paths", paths)
    assert code == 3 and "could not be put back" in out and radio.step == 7, out


def test_R10_skips_when_100_percent_means_20_w(rig):
    radio, run = rig
    radio.settings[U.PCT_WATTS], radio.step = [1, 0, 1], 7
    code, out = run("R10", "--paths", "cat,link,rig")
    assert code == 4 and "100 % means 20 W" in out and radio.step == 7, out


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


@pytest.mark.parametrize("row", ["R10", "R12", "R13", "R14", "R15", "R16", "R17", "R18", "R19"])
def test_gap_rows_cannot_key(row):
    """usbctl-gaps: the remote-ctl-plan gap rows run without --tx, and without it every key-up and tuner press
    on every path is refused before it is sent; R11 (U TUNER, CAT 0x21 d0 0/1) stays a TX row."""
    assert not U.tx_row(row) and U.tx_row("R11")
    for cmd, data in ((0x00, b""), (0x07, b"\x00"), (0x21, b"\x00"), (0x21, b"\x01"), (0x21, b"\x02")):
        with pytest.raises(U.Refused):
            U.cat_guard(U.cat_frame(cmd, data), tx=False)
    for mtype, p in ((T.PTT, b"\x01"), (U.TEXT_SEND, bytes([U.CW_TARGET, U.TS_NOW | U.TS_CLEAR]) + b"TEST")):
        with pytest.raises(U.Refused):
            U.link_guard(U.frame(mtype, 1, p), tx=False)
    for args in (["T", "1"], ["U", "TUNER", "0"], ["U", "TUNER", "1"], ["U", "TUNER", "2"], ["G", "TUNE"]):
        with pytest.raises(U.Refused):
            U.rig_guard(args, tx=False)


def test_R10_skips_a_hamlib_with_no_levels(rig):
    """usbctl-gaps: stock Hamlib 4.7.2 answers "Invalid parameter" to every `l` (on stdout, exit 0); R10 skips
    with that reason and sets nothing, where it crashed on float('error')."""
    radio, run = rig
    radio.no_levels, radio.step, radio.rfpower = True, 7, 0.33
    code, out = run("R10", "--paths", "cat,link,rig")
    assert code == 4 and out.startswith("R10 skipped: ") and "Invalid parameter" in out, out
    assert radio.step == 7 and radio.rfpower == 0.33 and radio.keyups == 0     # no `L RFPOWER` sent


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
        elif text and self.ma in (2, 3) and self.key("cw"):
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
        if self.r.ma in (2, 3):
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
        code = U.main([row, "--run", str(tmp_path / "run"), "--port", "fake", "--gap-file", str(tmp_path / "gap")] + (["--tx"] if tx else [])
                      + ([*SAID] if row == "K3" else []) + list(argv),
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
        assert 3.0 <= on <= 3.75 - U.K4_MARGIN_S and radio.key_ma == [2] and radio.txl_hz == 7030000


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
    if (row, case) == ("K3", "swr"):         # a tuning carrier: only the radio's own trip ends it for its SWR
        assert code == 1 and radio.keyups == 1 and not radio.tx and radio.keyed_ms <= 3000, out
        return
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
    code, out = run(row, *SAID, "--bands", "40m=7030000,20m=14050000")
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


def B_READY(monkeypatch):
    """The rows' own tests start after the test key-up: an SWR of 1.2 read just now, before each key-up. The gate in x_keyup is
    the real one here too. test_swr_rule.py runs the test key-up, the carriers and the refusals."""
    def ready(ctx, name, hz, *a, **k):
        ctx.swr_at = {"swr": 1.2, "watts": 3.0, "hz": hz, "t": ctx.clock(), "slept": ctx.boot() - ctx.clock()}
        return True
    monkeypatch.setattr(U, "swr_ready", ready)
    monkeypatch.setattr(U, "test_steps", lambda a: {"": 1})


# --- review-keyed-2: signals, the machine's gap lock and record, the last pass's SWR, K3's step, a refusal keyed
@pytest.fixture(autouse=True)
def _key_dir(tmp_path, monkeypatch):
    monkeypatch.setattr(U, "rigctl_check", lambda: ("rigctl", "a stand-in"))
    monkeypatch.setattr(U, "KEY_DIR", str(tmp_path / "keys"))     # the machine's lock and record, kept out of ~
    B_READY(monkeypatch)
    monkeypatch.setenv("OPENPMR_RADIO_LOCK", str(tmp_path / "radio.lock"))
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


def _t1_reads(tmp_path):
    """T1's Hamlib tries in the row's record: (read, ok, note)."""
    import csv
    import glob
    (f,) = [n for n in glob.glob(str(tmp_path / "run" / "T1-*.csv")) if "keyups" not in n]
    return [(r[4], r[5], r[6]) for r in csv.reader(open(f)) if r[1] == "rig" and r[2] == "T 1"]


@pytest.mark.parametrize("reads,note", [(False, "no error from Hamlib"), (True, "refused, by Hamlib")])
def test_t1_hamlibs_memory_of_a_refused_t1_is_not_a_key_up(trig, tmp_path, reads, note):
    radio, run = trig                       # 23 Dec 2026, on the radio: `T 1`, `t` in one rigctl read 1 with no key-up
    radio.settings[169][0], radio.rig_reads = 1, reads
    code, out = run("T1", "--paths", "cat,link,rig", "--tx", "--count", "2")
    assert code == 0 and radio.keyups == 0, out
    assert _t1_reads(tmp_path) == [("0x0B d0 0", "1", note)] * 2


def _t1_leak(radio, pulse=None):
    """TX lock on, and Hamlib's `T 1` keys all the same; with pulse, the radio lets go by itself after that many
    seconds, before anything can read it on."""
    radio.settings[169][0] = 1
    orig, real = radio.key, radio.rigctl

    def key(src):
        lock, radio.settings[169][0] = radio.settings[169][0], 0 if src == "rig" else 1
        try:
            return orig(src)
        finally:
            radio.settings[169][0] = lock

    def rigctl(argv, **kw):
        p = real(argv, **kw)
        if pulse and radio.tx and "1" in argv[7:]:
            radio.clock.now = radio.since + pulse
            radio.unkey("pulse")
        return p
    radio.key, radio.rigctl = key, rigctl


def test_t1_rig_key_up_that_holds_stops(trig, tmp_path):
    radio, run = trig
    radio.exit_unkeys = False
    _t1_leak(radio)
    code, out = run("T1", "--paths", "cat,link,rig", "--tx", "--count", "2")
    assert code == 2 and "rig T 1 keyed with TX lock on (probe: " in out, out
    assert radio.keyups == 1 and not radio.tx and radio.keyed_ms <= 500      # unkeyed by the try, not by the timer
    assert _t1_reads(tmp_path) == [("0x0B d0 1", "0", "no error from Hamlib")]


def test_t1_rig_key_up_of_100_ms_stops(trig, tmp_path):
    radio, run = trig                       # over before the try's own read: the watch's key-up count finds it
    _t1_leak(radio, pulse=0.1)
    code, out = run("T1", "--paths", "cat,link,rig", "--tx", "--count", "2")
    assert code == 2 and "rig T 1 keyed with TX lock on (probe: " in out and "key-ups +1" in out, out
    assert radio.keyups == 1 and not radio.tx and radio.keyed_ms == 100
    assert _t1_reads(tmp_path) == [("0x0B d0 0", "1", "no error from Hamlib")]


def test_t1_rig_error_that_is_no_refusal_stops(trig):
    radio, run = trig                       # the try may not have reached the radio: no proof that the lock held
    radio.settings[169][0] = 1
    real = radio.rigctl

    def rigctl(argv, **kw):
        if argv[7:9] == ["T", "1"]:
            return subprocess.CompletedProcess(argv, 0, "", "set_ptt: error = Communication timed out")
        return real(argv, **kw)
    radio.rigctl = rigctl
    code, out = run("T1", "--paths", "cat,link,rig", "--tx", "--count", "1")
    assert code not in (0, None) and "timed out" in out and radio.keyups == 0, out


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


def test_the_long_timers_are_read_as_the_radio_reads_them():
    """tx-timer-long: every stored value against the firmware's own list of words (settings.c o_tot)."""
    import re
    src = open(os.path.join(os.path.dirname(U.__file__), "../../firmware/settings/settings.c"), encoding="utf-8").read()
    words = re.findall(r'"([^"]*)"', re.search(r"o_tot\[\] ST_BANK2 = \{(.*?)\};", src, re.S).group(1))[:-1]
    assert len(words) == 26
    for v, w in enumerate(words, 40):
        n, unit = (w.split() + [""])[:2]
        assert U.tot_seconds(v) == (0 if w == "off" else int(n) * (60 if unit == "min" else 1)), (v, w)
    assert U.tot_seconds(39) == U.tot_seconds(66) == U.tot_seconds("62 (no value)") == 0
    assert U.tot_seen(40) == 40 and U.tot_seen(60) == 60 and U.tot_seen(61) == "61 (off or out)"
    assert U.tot_seen(64) == "64 (300 s, over 60)" and U.tot_wait(64) == 300.0 and U.tot_wait(61) == 61.0


@pytest.mark.parametrize("code", [61, 62, 65])
def test_a_keyed_row_wants_a_timer_of_60_s_at_most(trig, code):
    radio, run = trig
    radio.settings[437] = [code, 40, 65]
    rc, out = run("T2", "--paths", "cat", "--tx", "--count", "1", "--tot", "600")
    assert rc == 3 and radio.keyups == 0, out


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


# --- own-tx-fix: what row X and T1-T3 lacked before the coordinator may key alone
def test_x_sym_finds_the_lto_name_and_never_picks():
    syms = {"meters.lto_priv.0": [(0x24025724, 168)], "meters.c.a46d094f": [(0x280be0, 4)], "ts": [(0x24000000, 8)],
            "swr_last.lto_priv.0": [(0x24000714, 4)], "swr_last.lto_priv.1": [(0x24000814, 4)],
            "same": [(0x24000100, 4)], "same.lto_priv.3": [(0x24000100, 4)], "two": [(1, 4), (2, 4)]}
    assert U.x_sym(syms, "meters") == 0x24025724 and U.x_sym(syms, "ts") == 0x24000000
    assert U.x_sym(syms, "same") == 0x24000100 and U.x_sym(syms, "none") is None
    for name in ("swr_last", "two"):
        with pytest.raises(U.Refused, match="never a pick"):
            U.x_sym(syms, name)


def _fake_gdb(monkeypatch, tmp_path, syms):
    sys.path.insert(0, os.path.join(U.TOOLS, "swd"))
    import txrows
    monkeypatch.setattr(txrows, "gdb_exe", lambda: "gdb")
    monkeypatch.setattr(U, "nm_sized", lambda e: syms)
    lines = []
    for i, (k, e) in enumerate(U.X_FIELDS.items()):
        at = 0x10 if isinstance(e, tuple) else 0x24001000 + 4 * i
        lines += [f"@@{i}", f"$1 = 0x{at:x}", "$2 = 4"]
    runs = []

    def run(argv, **kw):
        runs.append(argv)
        return subprocess.CompletedProcess(argv, 0, "\n".join(lines) + "\n", "")
    monkeypatch.setattr(U.subprocess, "run", run)
    elf = tmp_path / "fw.elf"
    elf.write_bytes(b"elf")
    return str(elf), runs


def test_x_resolve_with_renamed_statics(monkeypatch, tmp_path):
    names = {e[0] for e in U.X_FIELDS.values() if isinstance(e, tuple)}
    syms = {f"{n}.lto_priv.{i}": [(0x24002000 + 0x100 * i, 64)] for i, n in enumerate(sorted(names))}
    elf, runs = _fake_gdb(monkeypatch, tmp_path, syms)
    (tmp_path / ("owntx-%s.json" % U.hashlib.sha256(b"elf").hexdigest()[:16])).write_text(
        '{"fields": {"txrx": [1, 1]}, "plans": {}}')          # an older runner's cache: not the fields asked for
    fields, _, fm_hi = U.x_resolve(elf, str(tmp_path))
    assert fm_hi is None
    i = sorted(names).index("meters")
    assert fields["pa"] == (0x24002010 + 0x100 * i, 4) and all(fields.values()) and len(runs) == 1
    assert U.x_resolve(elf, str(tmp_path))[0] == fields and len(runs) == 1            # its own cache is taken
    syms["meters.lto_priv.9"] = [(0x24009000, 64)]
    with pytest.raises(U.Refused, match="never a pick"):
        U.x_resolve(elf, str(tmp_path / "keys") if (tmp_path / "keys").mkdir() is None else "")


def _in_gap(radio, act):
    """act(radio) once, in the first wait after a key-up: a hand on the radio between two of the row's key-ups."""
    real = radio.clock.sleep

    def sleep(sec):
        if radio.keyups and not radio.tx and act:
            radio.clock.sleep = real
            act(radio)
        real(sec)
    radio.clock.sleep = sleep


@pytest.mark.parametrize("what", ["keyups", "keys", "detents", "knob", "ptt"])
def test_x_touched_between_two_keyups_stops(xrig, what, capsys):
    radio, run = xrig

    def hand(r):
        if what == "keyups":
            r.keyups += 1
        else:
            r.touch[what] += 1
    _in_gap(radio, hand)
    code, out = run("--max-step", "2")
    assert code == 2 and "the radio was touched" in out, out
    assert len(radio.key_at) == 1 and not radio.tx


@pytest.mark.parametrize("what", ["keys", "detents", "knob"])
def test_x_touched_while_keyed_stops(xrig, what):
    radio, run = xrig
    radio.events.append((1.5, lambda r: r.touch.__setitem__(what, r.touch[what] + 1)))
    code, out = run()
    assert code == 2 and U.TOUCH[what] in out and not radio.tx, out


def test_x_untouched_two_steps_pass_and_unseen_counts_are_named(xrig):
    radio, run = xrig
    code, out = run("--max-step", "2")
    assert code == 0 and "can't be seen" not in out, out
    del radio.touch["detents"]
    radio.key = lambda src, real=type(radio).key: real(radio, src)
    code, out = run("--max-step", "2")
    assert code == 0 and "can't be seen by: knob detents" in out, out


@pytest.mark.parametrize("row,argv", [("T1", ["--count", "2"]), ("T2", ["--paths", "rig", "--count", "2"])])
def test_t_rows_touched_between_keyups_stop(trig, row, argv):
    radio, run = trig
    radio.settings[169][0] = int(row == "T1")
    real, n = radio.clock.sleep, []

    def sleep(sec):
        if sec > 5:
            n.append(1)
            if len(n) == 2:
                radio.touch["keys"] += 1
        real(sec)
    radio.clock.sleep = sleep
    code, out = run(row, "--tx", *argv)
    assert code == 2 and "key events 7 -> 8" in out and not radio.tx, out


def test_x_says_swr_not_measured_and_goes_no_higher(xrig, tmp_path):
    radio, run = xrig
    radio.fwd = 0.02
    code, out = run("--max-step", "3")
    assert code == 3 and radio.keyups == 1 and "step 2 needs an SWR reading at step 1" in out, out
    assert out.count("step 1: SWR not measured (forward power too low)") == 1 and "on 1 of 1" in out
    rows = x_keyups(tmp_path)
    assert rows[0]["swr"] == "not measured" and rows[1]["stop"].startswith("refused") and len(rows) == 2


def test_x_blind_band_refused_the_next_band_still_runs(xrig):
    radio, run = xrig
    radio.fwd = 0.02
    code, out = run("--max-step", "2", "--bands", "40m,20m=14250000", "--swr-blind-ok", "20m")
    assert code == 3 and radio.keyups == 3 and "40m step 2 needs" in out and "20m step 2 needs" not in out, out


def test_x_blind_ok_names_the_band(xrig):
    radio, run = xrig
    radio.fwd = 0.02
    code, out = run("--max-step", "2", "--swr-blind-ok", "40m")
    assert code == 0 and radio.keyups == 2 and "on 2 of 2" in out, out
    code, out = run("--max-step", "2", "--swr-blind-ok", "80m")
    assert code == 3 and radio.keyups == 2 and "not in --bands" in out, out


@pytest.mark.parametrize("mw,scale,flags,want", [(80, 100, 0, False), (81, 100, 0, True), (400, 500, 0, False),
                                                 (4000, 500, 0, True), (4000, 100, 8, False), (4000, 0, 0, False)])
def test_swr_read_is_the_firmware_floor(mw, scale, flags, want):
    txl = [0] * 15
    txl[4], txl[10], txl[11] = mw, scale << 16 | 100, flags
    assert U.swr_read(txl, False) is want
    assert U.swr_read(None, False) is False


@pytest.mark.parametrize("mw,scale,hz,want", [(80, 500, 7100000, False), (81, 500, 7100000, True), (81, 500, 145000000, False),
                                              (4000, 0, 7100000, False), (81, 50, 29999999, True), (79, 50, 7100000, False),
                                              (81, 500, 50200000, True), (81, 500, 99999999, True), (81, 500, 100000000, False)])
def test_swr_read_on_a_curve_image_leaves_the_scale_out_at_hf(mw, scale, hz, want):
    txl = [0] * 15                           # review-364-2: such an image doesn't scale its record's watts
    txl[2], txl[4], txl[10] = hz, mw, scale << 16 | 100
    assert U.swr_read(txl, True) is want


def test_power_over_on_a_curve_image_leaves_the_scale_out(krig):
    radio, run = krig                        # 0.29 W in the record at step 1 is too much; scale 500 made it 0.06 W
    txl = [0] * 15
    txl[2], txl[4], txl[7], txl[10] = 7100000, 290, 1, 500 << 16 | 100
    v = {"txl": txl, "txrx": 0}
    assert U.power_over(7100000, 1, v, True, False) is None
    assert "the record's peak forward 0.29 W" in U.power_over(7100000, 1, v, True, True)
    txl[2] = 50200000                        # 6 m keeps the curve (review-364-3, low 8): 0.06 W before, so it passed
    assert "the record's peak forward 0.29 W" in U.power_over(50200000, 1, v, True, True)
    txl[2], txl[10] = 0, 100 << 16 | 100     # at 100 both ways agree
    assert U.power_over(7100000, 1, v, True, False) == U.power_over(7100000, 1, v, True, True)


@pytest.mark.parametrize("curve,code_want", [(True, 2), (False, 0)])
def test_the_row_uses_the_images_curve(krig, monkeypatch, curve, code_want):
    radio, run = krig
    radio.curve, radio.scale = curve, 500
    real = XWatch.next

    def nxt(self, timeout):
        t, v = real(self, timeout)
        if radio.keyups and not radio.tx:
            v["txl"][4] = 290
        return t, v
    monkeypatch.setattr(XWatch, "next", nxt)
    code, out = run("X", *X1)
    assert code == code_want and ("after the key-up: more power than step 1 asks" in out) is curve and not radio.tx, out


@pytest.mark.parametrize("a,want", [(0.002, True), (0.0, False), (float("nan"), None), (float("inf"), None)])
def test_meter_curve_reads_the_live_curve_once(monkeypatch, a, want):
    p, asked = object.__new__(U.Probe), []
    p.elf, p._curve = "x.elf", None
    words = [U.struct.unpack("<I", U.struct.pack("<f", x))[0] for x in (100.0, a, 1.0)]
    p._words = lambda sym, off, n, timeout=120: asked.append((sym, off, n)) or words
    monkeypatch.setattr(U, "nm_sized", lambda e: {U.CURVE_SYM: [(0x24000500, 12)]})
    if want is None:
        with pytest.raises(U.Stop, match="gave no number"):
            p.meter_curve()
        return
    assert p.meter_curve() is want and p.meter_curve() is want and asked == [(U.CURVE_SYM, 0, 3)]


def test_meter_curve_not_in_the_image_or_no_symbols(monkeypatch):
    p = object.__new__(U.Probe)
    p.elf, p._curve = "x.elf", None
    p._words = lambda *a, **k: pytest.fail("read")
    monkeypatch.setattr(U, "nm_sized", lambda e: {"ts": [(0x24000100, 4)]})
    assert p.meter_curve() is False          # from before the curve: scaled, as before
    p._curve = None
    monkeypatch.setattr(U, "nm_sized", lambda e: {})
    with pytest.raises(U.Stop, match="no symbols"):
        p.meter_curve()


@pytest.mark.parametrize("row", ["X", "K1", "T1", "T2", "T3"])
def test_other_image_or_rigctl_refused_before_anything_is_set(krig, row, monkeypatch):
    radio, run = krig
    radio.settings[169][0] = int(row == "T1")
    argv = ["--paths", "rig"] if row == "T2" else []
    radio.other_image = "the radio's image is not the ELF's: 0x1 at 0x08020000, the ELF 0x2"
    code, out = run(row, *argv)
    assert code == 3 and "image is not the ELF's" in out, out
    radio.other_image = None

    def no():
        raise U.Refused("the rigctl in PATH is /usr/bin/rigctl, not the patched one")
    monkeypatch.setattr(U, "rigctl_check", no)
    code, out = run(row, *argv)
    assert code == 3 and "not the patched" in out, out
    assert radio.keyups == 0 and not radio.rig_cmds and not any(k == "cat" and m in (0x28, 0x09) for k, m, _ in radio.sent)


def _image_probe(tmp_path, reply):
    import types
    segs = [(0x08020000, bytes(range(256)) * 40), (0x08030000, b"\x55" * 130)]

    class SwdRefused(Exception):
        pass
    p = U.Probe.__new__(U.Probe)
    p.elf, p.swd = "fw.elf", types.SimpleNamespace(elf_image=lambda e: (0x08020000, b"", segs), OPENOCD_CFG=["-f", "x"],
                                                   Refused=SwdRefused)
    mem = {a + i: x for a, b in segs for i, x in enumerate(b)}
    p.run_dir = str(tmp_path)

    def run(argv, **kw):
        cmds = [argv[i + 1] for i, x in enumerate(argv) if x == "-c"]
        assert cmds[0] == "init" and cmds[-1] == "shutdown"
        files = []
        for c in cmds[1:-1]:
            m = U.re.fullmatch(r"dump_image \{([^{}]+)\} 0x(080[0-9a-f]{5}) 0x([0-9a-f]+)", c)
            assert m and os.path.isabs(m.group(1)), c
            files.append(m.group(1))
            with open(m.group(1), "wb") as f:
                f.write(bytes(mem[int(m.group(2), 16) + i] for i in range(int(m.group(3), 16))))
        return reply(argv, files, mem)
    p.run = run
    return p, segs, mem


def test_image_differs_compares_every_byte(tmp_path):
    done = subprocess.CompletedProcess

    def cut(argv, files, mem):
        os.truncate(files[-1], 129)
        return done(argv, 0, "", "")

    def gone(argv, files, mem):
        os.remove(files[0])
        return done(argv, 0, "", "")

    def late(*a):
        raise subprocess.TimeoutExpired("openocd", 60)
    p, segs, mem = _image_probe(tmp_path, lambda a, f, m: done(a, 0, "", ""))
    assert p.image_differs() is None and p.image_bytes == 10240 + 130 == sum(len(b) for _, b in segs)
    for at in (*range(0x08020000, 0x08022800, 97), 0x08030000, 0x08030081):     # a change of one byte anywhere
        mem[at] ^= 1
        why = p.image_differs()
        assert "image is not the ELF's" in why and f"0x{at:08x}" in why and not p.image_bytes, why
        mem[at] ^= 1
    for reply, text in ((cut, "read 10369 of 10370 bytes"), (gone, "read 130 of 10370 bytes"), (late, "failed"),
                        (lambda a, f, m: done(a, 1, "", ""), "openocd exit 1")):
        p, _, _ = _image_probe(tmp_path, reply)
        assert text in p.image_differs()
    p.swd.elf_image = lambda e: (0, b"", [])
    assert "loads nothing" in p.image_differs()
    assert not list(tmp_path.iterdir())                # nothing of the image is left in the run folder


def test_rigctl_check_by_path_version_and_driver(monkeypatch, tmp_path):
    good, other = tmp_path / "good", tmp_path / "other"
    line = " 40001  GUOHETEC               PMR-171                 %s      Stable      RIG_MODEL_PMR171"
    texts = {"ver": f"rigctl Hamlib 5.0.0~git 2026-12-21T20:55:57Z SHA={U.RIGCTL_SHA} 64-bit", "drv": U.RIGCTL_DRIVER}

    def script(d):
        d.mkdir(exist_ok=True)
        f = d / "rigctl"
        f.write_text('#!/bin/sh\nif [ "$1" = -l ]; then echo "%s"; else echo "%s"; fi\n' % (line % texts["drv"], texts["ver"]))
        f.chmod(0o755)
    monkeypatch.setattr(U, "RIGCTL_DIR", str(good))
    monkeypatch.setenv("PATH", f"{good}:/usr/bin:/bin")
    script(good), script(other)
    exe, text = RIGCTL_CHECK()
    assert exe == str(good / "rigctl") and U.RIGCTL_SHA in text and U.RIGCTL_DRIVER in text
    for k, v in (("ver", "rigctl Hamlib 4.7.2 2026-06-21T13:07:37Z SHA=40f63488f 64-bit"),
                 ("ver", texts["ver"].replace(U.RIGCTL_SHA, "0123456789")), ("drv", "20250611.0")):
        was, texts[k] = texts[k], v
        script(good)
        with pytest.raises(U.Refused):
            RIGCTL_CHECK()
        texts[k] = was
    script(good)
    monkeypatch.setenv("PATH", f"{other}:{good}:/usr/bin:/bin")
    with pytest.raises(U.Refused, match="not the patched"):
        RIGCTL_CHECK()


def _unkey_rig(radio, act):
    real = radio.rigctl

    def rigctl(argv, **kw):
        if argv[7:] == ["T", "0"] and radio.tx:
            return act(argv, real, kw)
        return real(argv, **kw)
    radio.rigctl = rigctl


def test_rigctl_slow_to_exit_after_its_unkey_passes(xrig):
    import time
    radio, run = xrig
    seen = []

    def act(argv, real, kw):
        out = real(argv, **kw)               # TX off, then rigctl takes its time to close and exit
        seen.append(kw["timeout"])
        time.sleep(0.4)
        return out
    _unkey_rig(radio, act)
    code, out = run()
    assert code == 0 and seen == [U.X_RIG_KEY_S], out


def test_rigctl_hung_with_tx_on_is_unkeyed_within_the_probes_second(xrig, monkeypatch):
    import threading
    radio, run = xrig
    free, at = threading.Event(), []
    _unkey_rig(radio, lambda argv, real, kw: (at.append(radio.clock()), free.wait(20),
                                              subprocess.CompletedProcess(argv, -9, "", ""))[2])
    kill = U.Rig.kill
    monkeypatch.setattr(U.Rig, "kill", lambda self: (at.append("killed"), free.set(), kill(self)))
    real_all = U.unkey_all
    monkeypatch.setattr(U, "unkey_all", lambda ctx, **k: (at.append(radio.clock()), real_all(ctx, **k))[1])
    code, out = run()
    assert code == 2 and "not seen by the probe within 1 s" in out and not radio.tx, out
    assert at[1] == "killed" and at[2] - at[0] <= U.X_UNKEY_S + U.WATCH_GAP_S


def test_x_and_t2_hold_one_rigctl_through_the_key_up(xrig, trig):
    for (radio, run), argv in ((xrig, ()), (trig, ("T2", "--paths", "rig", "--tx", "--count", "1"))):
        radio.settings[169][0], real, seen = 0, radio.rigctl, []

        def rigctl(a, real=real, seen=seen, **kw):
            seen.append((a[7:], bool(kw.get("held"))))
            return real(a, **kw)
        radio.rigctl = rigctl
        code, out = run(*argv)
        assert code == 0 and radio.keyups == 1 and radio.keyed_ms >= 2500, out
        assert (["T", "1"], True) in seen and (["T", "0"], True) in seen, seen
        assert (["T", "1"], False) not in seen and all(h for a, h in seen if a == ["t"]), seen


def test_t3_rig_keeps_the_one_shot_its_exit_ends_the_key_up(trig):
    radio, run = trig
    radio.settings[169][0] = 0
    code, out = run("T3", "--paths", "cat,link,rig", "--tx", "--case", "rig", "--hold", "3")
    assert radio.keyups == 1 and not radio.tx and radio.keyed_ms <= 200 and "NOT by itself" not in out, out


@pytest.mark.parametrize("counted", [True, False])
def test_a_key_up_over_before_a_pass_is_not_called_refused(xrig, counted):
    radio, run = xrig
    real = radio.rigctl

    def rigctl(argv, **kw):
        if not counted and argv[7:] == ["T", "1"]:
            return subprocess.CompletedProcess(argv, 0, "", "")          # refused: no key-up at all
        p = real(argv, **kw)
        radio.unkey("dtr")                   # keyed, and over before the watch's next pass
        return p
    radio.rigctl = rigctl
    code, out = run()
    assert code == 2 and not radio.tx and radio.keyups == int(counted), out
    assert ("keyed and ended before the probe saw it" in out) == counted and ("(refused?)" in out) != counted, out


HELD_RIGCTL = """#!{py} -I
import sys, time
mode, log = {mode!r}, open({log!r}, "a")
print("args", *sys.argv[1:], file=log, flush=True)
sys.stdout.write("\\nRig command: ")
sys.stdout.flush()
for line in sys.stdin:
    line = line.rstrip("\\n")
    print(line, file=log, flush=True)
    if line == mode:
        time.sleep(30)
    if line == "q":
        break
    said = {{"t": "PTT: 1\\n", "f": "Frequency: 7165000\\n", "l SWR": "Level Value: 1.25\\n",
            "T 1": "set_ptt: error = Command rejected by the rig\\n" if mode == "refuse" else ""}}.get(line, "")
    sys.stdout.write(line + "\\n" + said + "\\nRig command: ")
    sys.stdout.flush()
print("exit", file=log, flush=True)
"""


@pytest.fixture
def held_rig(tmp_path, monkeypatch):
    """A Rig on a pty whose rigctl is a stand-in process that takes its commands on stdin, as Hamlib's does."""
    import pty
    m, s = pty.openpty()
    log, exe = tmp_path / "log", tmp_path / "rigctl"

    def make(mode=""):
        exe.write_text(HELD_RIGCTL.format(py=sys.executable, mode=mode, log=str(log)))
        exe.chmod(0o755)
        monkeypatch.setenv("OPENPMR_TEST_RIGCTL", str(exe))
        return U.Rig(os.ttyname(s), tx=True), lambda: log.read_text().split("\n")[:-1]
    yield make
    os.close(m), os.close(s)


def test_held_rigctl_is_one_process_from_key_to_unkey(held_rig):
    rig, log = held_rig()
    rig.hold("T", 1, timeout=5)
    p = rig.held.p
    assert rig("t", timeout=5) == ["1"] and rig("f", "l", "SWR", timeout=5) == ["7165000", "1.25"] and p.poll() is None
    rig.let_go(timeout=5)
    assert rig.held is None and p.returncode == 0
    said = log()
    assert said[0].startswith("args -m 40001 -r /dev/pts/") and said[0].endswith("-s 115200")
    assert said[1:] == ["\\set_cache 0", "T 1", "t", "f", "l SWR", "T 0", "q", "exit"]
    with pytest.raises(U.LinkLost):
        rig.let_go(timeout=1)                # nothing held any more


@pytest.mark.parametrize("mode", ["T 1", "T 0", "q", "refuse"])
def test_held_rigctl_that_does_not_answer_is_killed_in_time(held_rig, mode):
    import time
    rig, log = held_rig(mode)
    if mode in ("T 0", "q"):
        rig.hold("T", 1, timeout=5)
    p, t0 = rig.held and rig.held.p, time.monotonic()
    with pytest.raises(U.LinkLost, match="rejected" if mode == "refuse" else r"took over (1\.00|0\.\d\d) s"):
        rig.let_go(timeout=1) if p else rig.hold("T", 1, timeout=1)
    assert time.monotonic() - t0 < 3 and rig.held is None and (p is None or p.returncode is not None)
    assert "exit" not in log()


def test_held_rig_guard_and_kill(held_rig):
    rig, log = held_rig()
    rig.tx = False
    with pytest.raises(U.Refused):
        rig.hold("T", 1, timeout=5)
    assert rig.held is None
    rig.tx = True
    rig.hold("T", 1, timeout=5)
    p = rig.held.p
    rig.kill()                               # a stop: the port is free before the unkey on every path
    assert rig.held is None and p.returncode == -9


def test_unkey_command_failed_after_tx_read_off_stops(xrig, monkeypatch):
    import threading
    radio, run = xrig
    seen, off, real_next = threading.Event(), [], XWatch.next

    def nxt(self, timeout):
        t, v = real_next(self, timeout)
        if radio.keyups and not radio.tx:
            off.append(t)
            if len(off) > 1:                 # the probe has read TX off: the unkey loop is over
                seen.set()
        return t, v

    def act(argv, real, kw):
        real(argv, **kw)
        assert seen.wait(10)
        return subprocess.CompletedProcess(argv, 1, "", "error")
    monkeypatch.setattr(XWatch, "next", nxt)
    _unkey_rig(radio, act)
    code, out = run()
    assert code == 2 and "the probe read TX off, but the unkey command failed" in out and not radio.tx, out


def test_dry_turns_tx_off_for_every_guard(xrig, monkeypatch):
    radio, run = xrig
    monkeypatch.setitem(U.ROWS, "X", lambda ctx: ctx.rig("T", 1))        # a row that forgot it is dry
    code, out = run("--dry")
    assert code == 3 and radio.keyups == 0 and not radio.key_at, out


@pytest.mark.parametrize("case", ["fails", "late"])
def test_unkey_command_failed_or_late_stops(xrig, case):
    radio, run = xrig

    def act(argv, real, kw):
        if case == "fails":
            real(argv, **kw)                 # TX off, and rigctl says it failed
            return subprocess.CompletedProcess(argv, 1, "", "error")
        t0, watch = radio.clock(), XWatch.next

        def off_late(self, timeout):         # TX off 1.05 s after the unkey was sent: late is not confirmed
            if radio.clock() - t0 > 1.0:
                XWatch.next = watch
                radio.unkey("rig")
            return watch(self, timeout)
        XWatch.next = off_late
        return subprocess.CompletedProcess(argv, 0, "", "")
    _unkey_rig(radio, act)
    code, out = run()
    assert code == 2 and not radio.tx, out
    assert ("the unkey command failed" if case == "fails" else "within 1 s") in out or "rigctl exit 1" in out


def test_rig_kill_ends_a_running_call():
    import threading
    import time
    rig, got = U.Rig("fake"), []
    kw = dict(stdin=subprocess.DEVNULL, stdout=subprocess.PIPE, stderr=subprocess.PIPE, text=True)
    th = threading.Thread(target=lambda: got.append(rig.run(["sleep", "20"], timeout=30, **kw)))
    t0 = time.monotonic()
    th.start()
    while rig.p is None and time.monotonic() - t0 < 10:
        time.sleep(0.01)
    rig.kill()
    th.join(10)
    assert got and got[0].returncode == -9 and time.monotonic() - t0 < 15 and rig.p is None
    assert rig.run(["echo", "hi"], timeout=10, **kw).stdout == "hi\n"
    with pytest.raises(subprocess.TimeoutExpired):
        rig.run(["sleep", "20"], timeout=0.2, **kw)


def test_steps_cat_cannot_set_are_skipped_never_a_neighbour(xrig, tmp_path):
    assert [n for n in range(1, 31) if not U.cat_sets(0, n)] == [4, 9, 14, 19, 24, 26, 27, 28, 29, 30]
    radio, run = xrig
    code, out = run("--max-step", "5")
    assert code == 0 and radio.keyups == 4 and "steps 4 skipped" in out, out
    rows = x_keyups(tmp_path)
    assert [r["step"] for r in rows] == ["1", "2", "3", "4", "5"] and rows[3]["keyed_ms"] == ""
    assert rows[3]["stop"] == "skipped: CAT 0x28 can't set step 4 in power range 0"
    sent = [U.cat_power_step(0, p[0]) for k, m, p in radio.sent if k == "cat" and m == 0x28]
    assert sent == [1, 2, 3, 5]


def test_a_test_run_never_writes_the_live_records(xrig, monkeypatch, tmp_path):
    radio, run = xrig
    monkeypatch.setattr(U, "LIVE_KEY_DIR", U.KEY_DIR)          # as if nothing had moved KEY_DIR away
    code, out = run()
    assert code == 3 and "a test run never writes" in out and radio.keyups == 0, out
    assert not os.path.exists(os.path.join(U.KEY_DIR, U.KEY_RECORD))
    with pytest.raises(U.Refused):
        U.r7_write({})
    monkeypatch.delenv("PYTEST_CURRENT_TEST")                  # outside pytest a faked clock or port is enough
    code, out = run()
    assert code == 3 and "a test run never writes" in out and radio.keyups == 0, out
    U.live_only(os.path.join(U.KEY_DIR, U.KEY_RECORD))         # a real run writes it


DRY = [("X", ["--max-step", "5"], 4), ("T1", ["--count", "3"], 5), ("T2", ["--paths", "link", "--count", "2"], 2),
       ("T2", ["--paths", "cat", "--count", "2"], 2), ("T2", ["--paths", "rig", "--count", "2"], 2), ("T3", [], 1)]


@pytest.mark.parametrize("tx", [False, True])
@pytest.mark.parametrize("row,argv,n", DRY)
def test_dry_prints_each_keyup_and_keys_nothing(krig, row, argv, n, tx):
    radio, run = krig
    radio.settings[169][0] = int(row == "T1")
    radio.key = lambda src: pytest.fail(f"a dry run keyed by {src}")
    code, out = run(row, "--dry", *argv, tx=tx)
    assert code == 0 and "dry pass" in out, out
    assert sum(ln.startswith("DRY") and ("would key" in ln or "would try" in ln) for ln in out.splitlines()) == n, out
    assert not any(c == "T" and a[i + 1] != "0" for a in radio.rig_cmds for i, c in enumerate(a))
    assert not any(k == "cat" and (m == 0 or m == 7 and p[:1] != b"\x01" or m == 0x21) for k, m, p in radio.sent)
    assert not any(k == "link" and m == T.PTT and p != b"\x00" for k, m, p in radio.sent)
    assert not os.path.exists(os.path.join(U.KEY_DIR, U.KEY_RECORD))
    if "rig" in argv or row in ("X", "T1", "T3"):
        assert out.count("rigctl T 0 took") == 1, out


@pytest.mark.parametrize("row", U.DRY_ROWS)
@pytest.mark.parametrize("fault", ["pa", "mv", "image", "timer", "region"])
def test_dry_finds_what_would_refuse_the_real_run(krig, row, fault):
    radio, run = krig
    radio.settings[169][0] = int(row == "T1")
    argv = ["--paths", "rig"] if row == "T2" else []
    if fault == "timer":                     # X sets the timer, so its SWR trip is off here; TX lock on is only named
        if row == "X":
            radio.settings[426][0] = 0
        else:
            radio.settings[437][0] = 0
    elif fault == "region":
        radio.settings[433][0] = 0
    elif fault == "image":
        radio.other_image = "the radio's image is not the ELF's"
    else:
        setattr(radio, fault, {"pa": 50, "mv": 11400}[fault])
    code, out = run(row, "--dry", *argv, tx=False)
    assert code == 3 and "refused" in out and radio.keyups == 0, out


def test_dry_only_for_its_rows_and_never_beside_a_keyed_run(krig, capsys):
    import fcntl
    radio, run = krig
    code, _ = run("K1", "--dry")
    assert code == 3 and "--dry is for" in capsys.readouterr().out
    os.makedirs(U.KEY_DIR, exist_ok=True)
    fd = os.open(os.path.join(U.KEY_DIR, U.KEY_LOCK), os.O_RDWR | os.O_CREAT)
    try:
        fcntl.flock(fd, fcntl.LOCK_EX | fcntl.LOCK_NB)
        code, out = run("X", "--dry", tx=False)
        assert code == 3 and "another keyed run" in out, out
    finally:
        os.close(fd)


# --- low-step-tools: no test tool keys at more power than it asked for ---

def floor_radio(radio, low=0, floor=14):
    """An image with tuner-floor's Low power row: STATE and the drive raise a kept step under the floor."""
    radio.settings[U.LOW_POWER] = [low, 0, 1]
    base = radio.state

    def state():
        p = bytearray(base())
        if not radio.settings[U.LOW_POWER][0] and p[14]:
            p[14] = max(p[14], floor)
        return bytes(p)
    radio.state = state
    return radio


def low_sets(radio):
    return [struct.unpack_from("<i", p, 2)[0] for k, m, p in radio.sent
            if k != "cat" and m == T.SET_VALUE and struct.unpack_from("<H", p)[0] == U.ITEM + U.LOW_POWER]


def low_file():
    return os.path.join(U.KEY_DIR, U.LOW_RECORD)


X1 = ("--bands", "40m=7165000", "--max-step", "1")
LOW_ROWS = [("X", X1), ("T1", ("--paths", "cat")), ("T2", ("--paths", "cat")), ("R4", ())]


@pytest.mark.parametrize("row,argv", LOW_ROWS)
def test_low_power_on_for_the_row_and_put_back(krig, row, argv):
    radio, run = krig
    floor_radio(radio)
    if row == "T1":
        radio.settings[169][0] = 1
    code, out = run(row, *argv, tx=row[0] in "XT")
    assert low_sets(radio) == [1, 0] and radio.settings[U.LOW_POWER][0] == 0, out
    assert "tuner's lowest" not in out and "step in use" not in out and "LOW POWER" not in out, out
    assert not os.path.exists(low_file())


def test_low_power_on_for_rfpower_and_the_kept_step_back(rig):
    radio, run = rig
    floor_radio(radio)
    radio.nr, radio.step = True, 7
    code, out = run("R10")
    assert code == 0 and low_sets(radio) == [1, 0] and radio.step == 7, out      # the kept step, not the raised one


def test_low_power_already_on_is_left_on(krig):
    radio, run = krig
    floor_radio(radio, low=1)
    code, out = run("X", *X1)
    assert code == 0 and low_sets(radio) == [] and radio.settings[U.LOW_POWER][0] == 1, out


def test_image_without_the_row_goes_on(krig):
    radio, run = krig
    code, out = run("X", *X1)
    assert code == 0 and radio.keyups == 1 and low_sets(radio) == [], out


def test_low_power_refused_keys_nothing(krig):
    radio, run = krig
    floor_radio(radio)
    radio.refuse = set(radio.refuse) | {(U.LOW_POWER, 1)}
    code, out = run("X", *X1)
    assert code != 0 and radio.keyups == 0, out


def test_low_power_that_does_not_take_keys_nothing(krig):
    radio, run = krig
    floor_radio(radio)
    radio.settings[U.LOW_POWER] = [0, 0, 0]              # clamped back to off
    code, out = run("X", *X1)
    assert code == 3 and radio.keyups == 0 and "Low power read back 0/0" in out, out


def test_low_power_put_back_after_a_stop(krig):
    radio, run = krig
    floor_radio(radio)
    radio.events.append((1.0, lambda r: setattr(r, "mv", 11000)))
    code, out = run("X", *X1)
    assert code == 2 and "supply" in out and low_sets(radio) == [1, 0] and not os.path.exists(low_file()), out


def test_low_power_never_put_back_while_tx_may_be_on(krig, monkeypatch):
    radio, run = krig
    floor_radio(radio)
    radio.events.append((1.0, lambda r: setattr(r, "mv", 11000)))
    monkeypatch.setattr(U, "unkey_all", lambda ctx, close=None: False)       # no path unkeys it
    monkeypatch.setattr(U, "tx_reads", lambda ctx: (1, 1))
    code, out = run("X", *X1)
    assert code == 2 and low_sets(radio) == [1] and "LOW POWER IS STILL ON" in out and "TX does not read off" in out, out
    assert json.load(open(low_file()))["was"] == 0


def test_radio_lost_is_said_at_the_end_and_the_next_start_puts_it_back(krig, monkeypatch, capsys):
    radio, run = krig
    floor_radio(radio)
    real = U.Link.setting

    def lost(self, store, value=None):
        if (store, value) == (U.LOW_POWER, 0):
            raise U.rx.LinkLost("gone")
        return real(self, store, value)
    monkeypatch.setattr(U.Link, "setting", lost)
    code, out = run("X", *X1)
    assert code == 1 and "LOW POWER IS STILL ON, it was off" in out and os.path.exists(low_file()), out
    monkeypatch.setattr(U.Link, "setting", real)
    capsys.readouterr()
    run("R1", tx=False)
    assert "left LOW POWER ON" in capsys.readouterr().err and radio.settings[U.LOW_POWER][0] == 1
    code, out = run("R4", tx=False)                      # the radio reads on: the file's value is the old one
    assert "left LOW POWER ON" in capsys.readouterr().err and radio.settings[U.LOW_POWER][0] == 0
    assert not os.path.exists(low_file())


@pytest.mark.parametrize("state_step", [14, 2, 0])
@pytest.mark.parametrize("row,argv", LOW_ROWS[:3])
def test_step_in_use_above_the_step_or_not_read_refuses(krig, row, argv, state_step, monkeypatch):
    radio, run = krig
    if row == "T1":
        radio.settings[169][0] = 1
    real, n = U.x_tx_path, []

    def late(ctx, hz, step):                             # raised only after every set-up read passed
        base = radio.state
        n.append(step)

        def state():
            p = bytearray(base())
            p[14] = state_step
            return bytes(p)
        radio.state = state
        return real(ctx, hz, step)
    monkeypatch.setattr(U, "x_tx_path", late)
    code, out = run(row, *argv)
    assert n == [1] and code == 3 and radio.keyups == 0 and "step in use no higher than asked" in out, out


@pytest.mark.parametrize("field,val,text", [("watts", 200, "power set in watts"), ("low", 0, "Low power row")])
@pytest.mark.parametrize("keyed", [False, True])
def test_watts_or_the_floor_seen_by_the_probe(krig, field, val, text, keyed):
    radio, run = krig
    good = {"watts": 0, "low": 1}
    radio.touch.update(good if keyed else {**good, field: val})
    if keyed:
        radio.events.append((0.5, lambda r: r.touch.update({field: val})))
    code, out = run("X", *X1)
    assert (code, radio.keyups) == ((2, 1) if keyed else (3, 0)) and text in out and not radio.tx, out


@pytest.mark.parametrize("fwd,step_at_peak", [(0.29, 0), (3.0, 0), (float("nan"), 0), (0.05, 14)])
def test_too_much_power_while_keyed_ends_it_at_once(krig, monkeypatch, fwd, step_at_peak):
    radio, run = krig
    real, seen = XWatch.next, []

    def nxt(self, timeout):
        t, v = real(self, timeout)
        if radio.tx:
            seen.append(t)
            v["fwd"] = fwd
            v["txl"][4], v["txl"][7] = 0 if fwd != fwd else int(fwd * 1000), step_at_peak
        return t, v
    monkeypatch.setattr(XWatch, "next", nxt)
    code, out = run("X", *X1)
    want = "drives at step 14, not 1" if step_at_peak else "more power than step 1 asks"
    assert code == 2 and want in out and not radio.tx and len(seen) == 1, out


def test_curve_watts_over_the_step_stop_with_the_record_in_bounds(krig, monkeypatch):
    radio, run = krig
    real = XWatch.next

    def nxt(self, timeout):
        t, v = real(self, timeout)
        v["fwd"] = 2.7 if radio.tx else 0.0              # the counts curve at the tuner's lowest step
        return t, v
    monkeypatch.setattr(XWatch, "next", nxt)
    code, out = run("X", *X1)
    assert code == 2 and "forward now 2.70 W" in out and not radio.tx, out


def test_too_much_power_seen_only_in_the_last_pass_stops(krig, monkeypatch):
    radio, run = krig
    real = XWatch.next

    def nxt(self, timeout):
        t, v = real(self, timeout)
        if radio.keyups and not radio.tx:
            v["txl"][4] = 290                            # the peak in the record as the radio unkeyed
        return t, v
    monkeypatch.setattr(XWatch, "next", nxt)
    code, out = run("X", *X1)
    assert code == 2 and "after the key-up: more power than step 1 asks" in out and not radio.tx, out


def test_step_limits():
    L = U.step_limit()
    rows = [ln.split("|")[1:-1] for ln in open(os.path.join(os.path.dirname(U.TOOLS), "docs", "reports",
                                                            "power-steps-16dec.md")) if re.match(r"\| \d", ln)]
    assert len(rows) == 25
    for r in rows:                                       # the report's own figures, cell by cell
        for name, cell in zip(L.OWNER_W, r[1:]):
            m = re.match(r"\s*(?:([\d.]+)(?:→([\d.]+))?|–) \((?:([\d.]+)|–)\)", cell)
            own, raw = m.group(2) or m.group(1), m.group(3)
            n = int(r[0]) - 1
            got = L.OWNER_W[name][n], L.RAW_W[name][n]
            falls = m.group(2) is not None               # a reading that fell in the key-up: either figure
            assert got[1] == (None if raw is None else float(raw)), (name, n + 1)
            assert got[0] == (None if own is None else float(own)) or falls and got[0] == float(m.group(1)), (name, n + 1)
    floors = {"160 m": (1.9e6, 8), "80 m": (3.6e6, 9), "40 m": (7.165e6, 14), "20 m": (14.2e6, 14), "17 m": (18.1e6, 13)}
    for name, (hz, fl) in floors.items():
        raw, own = L.RAW_W[name][fl - 1], L.OWNER_W[name][fl - 1]
        assert L.over(hz, 1, raw * 1000, 100) and L.over(hz, 1, raw * 2500, 250) and L.over(hz, 1, None, 0, own / 1.4)
        for step in range(1, 26):                        # its own reading is never over
            r, o = L._at(L.RAW_W[name], step), L._at(L.OWNER_W[name], step)
            assert L.over(hz, step, r * 1000, 100, o) is None
    assert L.over(28.4e6, 1, 0, 100, 21.0) and L.over(146e6, 1, 0, 100, 1.5) and L.over(7.1e6, 30, 1300, 100, 23) is None
    for bad in (0, 31):
        with pytest.raises(ValueError):
            L.limits(7.1e6, bad)


# --- fix-367: review-367's findings ---

def _pass(radio, act):
    """act(radio, v) on every pass the probe reads, after it is read; the undo is the monkeypatch's."""
    base = XWatch.next

    def nxt(self, timeout):
        t, v = base(self, timeout)
        act(self.r, v)
        return t, v
    return nxt


def _bump(radio, what):
    if what == "step":
        radio.step = 9
    elif what == "dial":
        radio.fa += 10
    else:
        radio.touch[what] += 1


@pytest.mark.parametrize("when", ["dropping", "off"])
@pytest.mark.parametrize("what", ["keys", "detents", "knob", "ptt", "step", "dial"])
def test_x_touched_as_tx_drops_stops(xrig, what, when):
    """M1: a hand on the radio at the unkey itself, or in the half second watched after it."""
    radio, run = xrig
    if when == "dropping":
        real, hit = radio.unkey, []

        def unkey(src, reason=0):
            if radio.tx and not hit:
                hit.append(1)
                _bump(radio, what)
            return real(src, reason)
        radio.unkey = unkey
    else:
        real, hit = radio.tick, []

        def tick():
            if radio.keyups and not radio.tx and not hit and radio.clock() - radio.trip_at > 0.25:
                hit.append(1)
                _bump(radio, what)
            real()
        radio.tick = tick
    code, out = run("--max-step", "2")
    assert hit and code == 2 and len(radio.key_at) == 1 and not radio.tx, out
    assert "touched as TX dropped" in out or what in ("step", "dial"), out


def test_x_mic_pressed_while_keyed_stops(xrig):
    """M1: a press while keyed adds one to the PTT count and no key-up."""
    radio, run = xrig
    radio.events.append((1.5, lambda r: r.touch.__setitem__("ptt", r.touch["ptt"] + 1)))
    code, out = run()
    assert code == 2 and "PTT or key presses 3 -> 5" in out and not radio.tx and radio.keyed_ms < 1900, out


@pytest.mark.parametrize("row,argv,ok", [("T2", ["--paths", "link"], True), ("T2", ["--paths", "cat"], False),
                                         ("T2", ["--paths", "rig"], False), ("T3", ["--case", "cat"], False),
                                         ("T3", ["--case", "rig"], False), ("T3", ["--case", "close"], True)])
def test_t_rows_press_count_only_where_it_is_fixed(krig, row, argv, ok):
    """The link's keep-alive presses again every 250 ms; the other paths press once."""
    radio, run = krig
    radio.exit_unkeys = False                # T3 rig: still keyed at 0.4 s, as with a port that keeps DTR
    radio.events.append((0.4, lambda r: r.touch.__setitem__("ptt", r.touch["ptt"] + 1)))
    code, out = run(row, *argv, "--count", "1")
    assert ("PTT or key presses" not in out) == ok and (code == 2) == (not ok), out


@pytest.mark.parametrize("at", ["keyed", "late", "nan"])
def test_x_swr_that_is_no_number_stops(xrig, monkeypatch, at):
    """M2: the radio counts such a reading as over; it isn't "too low to measure"."""
    radio, run = xrig

    def act(r, v):
        if at == "nan" and r.tx:
            v["swr"] = float("nan")
        elif at == "keyed" and r.keyups or at == "late" and r.keyups and not r.tx:
            v["txl"][11] |= U.TXL_SWR_BAD
    monkeypatch.setattr(XWatch, "next", _pass(radio, act))
    code, out = run()
    assert code == 2 and "no number" in out and "too low" not in out and not radio.tx, out
    assert at == "late" or radio.keyed_ms < 500


def _deaf(radio, monkeypatch, back=False):
    """From the first unkey on: USB gone, the probe's reads failing, every unkey lost. back: the reset brings them back."""
    base_read, base_reset, sent = FakeProbe.read, FakeProbe.reset, []
    radio.deaf = False

    def read(self, name, timeout=None):
        if radio.deaf:
            raise U.Stop("probe read failed")
        return base_read(self, name, timeout)

    def reset(self):
        sent.append(radio.clock())
        base_reset(self)
        radio.deaf = not back
        if not back:
            radio.down_until = radio.clock() + 1e9
    monkeypatch.setattr(FakeProbe, "read", read)
    monkeypatch.setattr(FakeProbe, "reset", reset)

    def go(r):
        r.stuck, r.deaf, r.down_until, r.bad_read = {"rig", "cat", "link", "lapse"}, True, r.clock() + 1e9, True
    radio.events.append((1.0, go))
    return sent


@pytest.mark.parametrize("back", [True, False])
def test_reset_when_nothing_can_be_read(xrig, monkeypatch, back):
    """M3: the reset is sent with both reads lost, after the unkey on every path, once."""
    radio, run = xrig
    sent = _deaf(radio, monkeypatch, back)
    code, out = run("--reset")
    assert len(sent) == 1 and code == 2 and not radio.tx, out
    assert ["T", "0"] in radio.rig_cmds
    assert sent[0] - radio.since < 15, sent
    assert ("CHECK THE RADIO NOW" in out) == (not back), out


def test_no_blind_reset_without_reset(xrig, monkeypatch):
    radio, run = xrig
    sent = _deaf(radio, monkeypatch)
    code, out = run()
    assert code == 2 and not sent and "CHECK THE RADIO NOW" in out, out


@pytest.mark.parametrize("probe,cat,resets", [(0, None, 0), (None, 0, 0), (1, None, 1), (None, 1, 1), (None, None, 1),
                                              (1, 0, 1)])
def test_reset_never_where_a_read_says_off(monkeypatch, probe, cat, resets):
    import types
    n, order = [], []
    ctx = types.SimpleNamespace(a=types.SimpleNamespace(reset=True), blind_reset=False, log=None,
                                probe=types.SimpleNamespace(reset=lambda: n.append(len(order))))
    monkeypatch.setattr(U, "unkey_paths", lambda c: order.append("unkey"))
    monkeypatch.setattr(U, "gap_mark", lambda *a: None)
    monkeypatch.setattr(U, "quiet_rec", lambda *a: None)
    monkeypatch.setattr(U, "wait_back", lambda *a: None)
    monkeypatch.setattr(U, "tx_reads", lambda c: (probe, cat))
    assert not U._unkey_all(ctx, None)
    assert len(n) == resets and all(x >= 1 for x in n)
    assert not U._unkey_all(ctx, None)
    assert len(n) == (1 if (probe, cat) == (None, None) else 2 * resets)       # blind: once a run


@pytest.mark.parametrize("edge,ok", [(None, False), (28000000, False), (29700000, False), (30000000, True)])
@pytest.mark.parametrize("row,argv", [("X", ("--bands", "10m=28500000")), ("X", ("--bands", "10m=29695000")),
                                      ("T2", ("--paths", "cat", "--count", "1", "--hz", "28500000")),
                                      ("X", ("--bands", "10m=28500000", "--dry"))])
def test_10m_fm_needs_an_image_whose_step_acts_there(krig, row, argv, edge, ok):
    """M4."""
    radio, run = krig
    radio.fm_hi = edge
    code, out = run(row, *argv)
    if ok and "29695000" not in argv[1]:               # 5 kHz deviation fits 28.5; 29.695 is on the margin, allowed
        assert code == 0, out
    if not ok:
        assert code == 3 and "ignores the power step in FM on 10 m" in out and not radio.keyups, out
        assert radio.fa == 7074000 and radio.ma == 1 and 40 not in timer_sets(radio)[:-1], out


def test_10m_fm_refused_at_the_key_up_too(krig, monkeypatch):
    """x_tx_path reads the frequency and mode the radio would key: a dial moved to 10 m after the set-up."""
    radio, run = krig
    real = U.x_set

    def late(ctx, hz, *a, **k):
        real(ctx, hz, *a, **k)
        radio.fa = 28500000
    monkeypatch.setattr(U, "x_set", late)
    code, out = run("X")
    assert code == 3 and "ignores the power step" in out and not radio.keyups, out


def test_cw_on_10m_goes_on(krig):
    radio, run = krig
    code, out = run("K4", "--bands", "10m=28050000")
    assert code == 0 and radio.keyups == 1, out


def test_x_resolve_reads_the_fm_edge(monkeypatch, tmp_path):
    """gdb's own lines for the model row (an ELF of #318's branch wasn't built here: the value line is a made one)."""
    names = {e[0] for e in U.X_FIELDS.values() if isinstance(e, tuple)}
    elf, runs = _fake_gdb(monkeypatch, tmp_path, {n: [(0x24002000, 64)] for n in names})
    fake = U.subprocess.run
    for i, (lines, want) in enumerate(((("$1 = 6", "$2 = 30000000"), 30000000), (("$1 = 6", "There is no member named fm_hi_hz."), None),
                                       (("$1 = 7", "$2 = 30000000"), None), (("No symbol table is loaded.",), None))):
        monkeypatch.setattr(U.subprocess, "run", lambda argv, _l=lines, **kw: subprocess.CompletedProcess(
            argv, 0, fake(argv, **kw).stdout + "@@p0\n" + "\n".join(_l) + "\n@@p1\n", ""))
        d = tmp_path / str(i)
        d.mkdir()
        assert U.x_resolve(elf, str(d))[2] == want
        n = len(runs)
        assert U.x_resolve(elf, str(d))[2] == want and len(runs) == n          # from its cache


FOUND = (14250000, 0, 17, 60)


def _found(radio):
    radio.fa, radio.ma, radio.step, radio.settings[437][0] = FOUND
    return radio


def _as_found(radio):
    return (radio.fa, radio.ma, radio.step, radio.settings[437][0])


@pytest.mark.parametrize("row,argv,lock", [("X", (), 0), ("X", ("--dry",), 0), ("T1", ("--paths", "cat", "--count", "1"), 1),
                                           ("T2", ("--paths", "cat", "--count", "1"), 0), ("T3", ("--case", "cat"), 0),
                                           ("K1", (), 0), ("K2", (), 0), ("K3", (), 0), ("K4", (), 0)])
def test_settings_back_as_found_after_a_pass(krig, row, argv, lock):
    """M5, and the TX lock untouched."""
    radio, run = krig
    _found(radio).settings[169][0] = lock
    code, out = run(row, *argv, *(("--tot", "60") if row[0] == "T" else ()))    # a T row takes the timer it finds
    assert code == 0, out
    assert _as_found(radio) == FOUND and radio.settings[169][0] == lock, out
    assert "put back as found: 14250000 Hz" in out and "NOT AS FOUND" not in out
    assert not os.path.exists(os.path.join(U.KEY_DIR, U.FOUND_RECORD))


@pytest.mark.parametrize("end", ["trip", "touch", "no match", "refused", "signal", "bug"])
def test_settings_back_as_found_after_every_other_ending(krig, monkeypatch, end):
    radio, run = krig
    _found(radio)
    want = 0 if end == "no match" else 2
    if end == "trip":
        radio.events.append((1.5, lambda r: r.unkey("swr", reason=1)))
    elif end == "touch":
        radio.events.append((1.5, lambda r: _bump(r, "keys")))
    elif end == "no match":
        radio.swr_trips, want = 3, 1
    elif end == "refused":
        radio.settings[426][0], want = 0, 3
    elif end == "signal":
        radio.events.append((1.5, _interrupt))
    else:
        monkeypatch.setattr(U, "touch_start", lambda ctx: 1 / 0)
        want = 1
    code, out = run("X")
    assert code == want and not radio.tx, out
    assert _as_found(radio) == FOUND, out


def test_settings_back_with_the_floor(krig):
    """On an image with the Low power row the kept step comes back, not the raised one, and Low power last."""
    radio, run = krig
    floor_radio(_found(radio))
    radio.step = 3
    code, out = run("X")
    assert code == 0 and radio.step == 3 and radio.fa == 14250000 and low_sets(radio) == [1, 0], out


def test_settings_not_put_back_are_said_now_and_next_time(krig, monkeypatch, capsys):
    radio, run = krig
    _found(radio)
    real = U.Link.state_set
    monkeypatch.setattr(U.Link, "state_set", lambda self, **k: (_ for _ in ()).throw(U.LinkLost("gone")))
    code, out = run("X")
    assert code == 1 and "NOT AS FOUND" in out and "14250000 Hz" in out and "step 17" in out, out
    monkeypatch.setattr(U.Link, "state_set", real)
    capsys.readouterr()
    code, out = run("X")
    said = out + "".join(capsys.readouterr())
    assert code == 0 and "an earlier run did not put the radio's settings back; before it: 14250000 Hz" in said, said
    code, out = run("X")
    assert code == 0 and "earlier run" not in out + "".join(capsys.readouterr()), out


def test_settings_never_put_back_while_tx_may_be_on(krig):
    radio, run = krig
    _found(radio)
    radio.stuck = {"rig", "cat", "link", "lapse", "timer", "cw"}         # every path the unkey tries
    code, out = run("X")
    assert code == 2 and radio.tx and radio.fa == 7165000 and "NOT AS FOUND (TX does not read off)" in out, out


def test_tx_lock_changed_by_a_person_is_said_and_left(krig, monkeypatch):
    radio, run = krig
    real = U.x_set
    monkeypatch.setattr(U, "x_set", lambda *a, **k: (real(*a, **k), radio.settings[169].__setitem__(0, 1)))
    code, out = run("X")
    assert radio.settings[169][0] == 1 and not radio.keyups and "TX lock 1" in out and "NOT AS FOUND" in out, out


@pytest.mark.parametrize("row,argv", [("X", ()), ("X", ("--dry",)), ("T2", ("--paths", "cat")), ("K1", ())])
@pytest.mark.parametrize("fault", ["tx", "watts"])
def test_nothing_set_with_tx_on_or_power_in_watts(krig, monkeypatch, row, argv, fault):
    """L5: refused before the frequency, mode, step, timer or Low power is set."""
    radio, run = krig
    floor_radio(_found(radio))
    if fault == "tx":
        radio.key("mic")
    else:
        monkeypatch.setattr(KWatch, "next", _pass_k(lambda r, v: v.__setitem__("watts", 55)))
    code, out = run(row, *argv)
    assert code == 3 and "nothing set" in out and not radio.key_at[1:], out
    assert _as_found(radio) == FOUND and not low_sets(radio) and not timer_sets(radio), out


def _pass_k(act):
    base = KWatch.next

    def nxt(self, timeout):
        t, v = base(self, timeout)
        act(self.r, v)
        return t, v
    return nxt


def test_missing_power_fields_are_named(krig, monkeypatch):
    """L4."""
    radio, run = krig
    _, out = run("X")
    assert "not in this ELF, so not checked while keyed: Low power row, power set in watts" in out, out
    monkeypatch.setattr(KWatch, "next", _pass_k(lambda r, v: v.update(low=1, watts=0)))
    code, out = run("X")
    assert code == 0 and "not checked while keyed" not in out, out


def test_a_band_named_twice_is_refused(xrig):
    """L1."""
    radio, run = xrig
    code, out = run("--bands", "40m,40M=7100000")
    assert code == 3 and "names 40m twice" in out and not radio.keyups, out


@pytest.mark.parametrize("row,argv", [("X", ()), ("T2", ("--paths", "cat", "--count", "1"))])
def test_first_key_up_waits_out_the_gap_from_the_first_look(krig, tmp_path, row, argv):
    """L2: a key-up by hand just before the row is in no record of ours."""
    radio, run = krig
    os.makedirs(U.KEY_DIR, exist_ok=True)
    for f in (os.path.join(U.KEY_DIR, U.KEY_RECORD), str(tmp_path / "gap")):
        with open(f, "w") as o:
            o.write(f"{radio.clock() - 500:.3f} {radio.clock() - 500:.3f} off\n")
    t0 = radio.clock()
    code, out = run(row, *argv)
    assert code == 0 and radio.key_at[0] - t0 >= 30, out


def test_dry_run_stopped_by_a_signal_puts_all_back(krig, monkeypatch):
    """L3: a real SIGTERM in a dry run."""
    import signal
    radio, run = krig
    floor_radio(_found(radio))
    old = signal.getsignal(signal.SIGTERM)
    monkeypatch.setattr(U, "x_dry", lambda *a: os.kill(os.getpid(), signal.SIGTERM))
    signal.signal(signal.SIGTERM, lambda *a: None)     # were it not caught, this would swallow it
    try:
        code, out = run("X", "--dry", tx=False)
    finally:
        signal.signal(signal.SIGTERM, old)
    assert code == 1 and "SIGTERM" in out, out
    assert _as_found(radio) == FOUND and low_sets(radio) == [1, 0] and not radio.keyups, out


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


# --- review-375: the port and the radio's lock, the headers, Power in watts, the TX path right before the key-up
def test_each_header_is_read_once(monkeypatch):
    seen, real = [], open

    def counted(f, *a, **kw):
        seen.append(str(f))
        return real(f, *a, **kw)
    monkeypatch.setattr(U, "open", counted, raising=False)
    monkeypatch.setattr(U, "_prot_defaults", None)
    assert None not in U.prot_defaults().values()
    heads = [f for f in seen if f.endswith(".h") and not f.endswith("ui_configuration.h")]
    assert len(heads) > 100 and len(heads) == len(set(heads))


def test_a_busy_radio_lock_refuses_the_run(xrig, tmp_path, monkeypatch):
    radio, run = xrig
    monkeypatch.setenv("OPENPMR_RADIO_LOCK_WAIT", "0")
    lock = os.path.join(REPO, "tools", "radiolock.py")
    p = subprocess.Popen([sys.executable, "-I", lock, "run", "--", "sh", "-c", "echo held; read x"], stdin=subprocess.PIPE,
                         stdout=subprocess.PIPE, text=True)
    try:
        assert p.stdout.readline() == "held\n"
        code, out = run()
        assert code == 3 and "the radio is busy" in out and not radio.sent and not radio.rig_cmds, out
    finally:
        p.communicate("x\n", timeout=20)
    seen, real = [], U.run_row
    monkeypatch.setattr(U, "run_row", lambda a, i: (seen.append(U.rx.RL.holder_line()), real(a, i))[1])
    assert run()[0] == 0 and "usbctl.py X" in seen[0] and U.rx.RL.holder_line() == ""


def test_the_port_is_closed_to_others_until_shared_or_closed():
    import pty
    m, s = pty.openpty()
    name = os.ttyname(s)
    os.close(s)
    try:
        for let_go in ("share", "close"):
            p = U.RadioPort(name)
            p.excl()
            with pytest.raises(OSError) as e:
                os.open(name, os.O_RDWR | os.O_NOCTTY)
            assert e.value.errno == errno.EBUSY
            getattr(p, let_go)()
            os.close(os.open(name, os.O_RDWR | os.O_NOCTTY))
            if let_go == "share":
                p.close()
        p.share()                                # after its close: another file's number by now, never touched
    finally:
        os.close(m)


def test_every_session_holds_the_port_until_an_unkey_on_every_path(xrig, monkeypatch):
    radio, run = xrig
    held, write = [], FakePort.write
    monkeypatch.setattr(FakePort, "write", lambda self, d: (held.append((radio.excl is self, radio.tx)), write(self, d))[1])
    assert run()[0] == 0 and held and all(x for x, _ in held) and not radio.rig_shut
    del held[:]
    radio.clock.now += 60
    radio.events.append((1.0, lambda r: setattr(r, "pa", 60)))
    code, out = run()
    assert code == 2 and not radio.tx and [x for x, tx in held if tx] and not any(x for x, tx in held if tx), out


@pytest.mark.parametrize("val,novalue", [(50, False), (0, True)])
def test_power_in_watts_refuses_with_no_symbol_for_it(xrig, val, novalue):
    radio, run = xrig                            # XWatch has no "watts" field: an ELF without the symbol
    radio.settings[U.POWER_WATTS] = [val, 0, 500]
    if novalue:
        radio.noval.add(U.POWER_WATTS)
    code, out = run()
    assert code == 3 and "Power in watts" in out and "nothing set" in out and radio.keyups == 0 and radio.step == 1, out


def test_power_in_watts_at_zero_keys(xrig):
    radio, run = xrig
    radio.settings[U.POWER_WATTS] = [0, 0, 500]
    assert run()[0] == 0 and radio.keyups == 1


LATE = {"split": lambda r: vars(r).update(split=1, fb=r.fa), "split elsewhere": lambda r: setattr(r, "split", 1),
        "xit": lambda r: setattr(r, "xit", 500),
        "lock": lambda r: r.settings[169].__setitem__(0, 1), "timer": lambda r: r.settings[437].__setitem__(0, 61),
        "watts": lambda r: r.settings.__setitem__(U.POWER_WATTS, [50, 0, 500])}


def late(monkeypatch, radio, what):
    """The setting changed after every check of x_tx_path, before the key-up."""
    real = U.x_tx_path
    monkeypatch.setattr(U, "x_tx_path", lambda *a: (real(*a), LATE[what](radio))[0])


@pytest.mark.parametrize("what", LATE)
def test_a_tx_path_changed_late_never_keys(xrig, monkeypatch, what):
    radio, run = xrig
    late(monkeypatch, radio, what)
    code, out = run()
    assert code == 3 and radio.keyups == 0 and "read-back before the key-up: now:" in out, out


def test_a_lost_source_is_not_tx_on(xrig, monkeypatch):
    radio, run = xrig
    radio.events.append((1.0, lambda r: setattr(r, "bad_read", True)))
    real = XProbe.read
    monkeypatch.setattr(XProbe, "read", lambda self, *a, **k: real(self, *a, **k) if not radio.keyups else 1 // 0)
    code, out = run()
    assert code == 2 and "the probe was lost, TX is off by CAT" in out and "TX ON" not in out, out
    assert "put back as found" in out and radio.fa == 7074000 and radio.ma == 1


def test_tx_says():
    import types
    for src, says in (([("probe", 0), ("CAT", 0)], "probe reads TX OFF"), ([("probe", 1), ("CAT", None)], "probe reads TX ON"),
                      ([("probe", None), ("USB", 0), ("CAT", 0)], "the probe was lost, TX is off by USB and CAT"),
                      ([("probe", 0), ("USB", None), ("CAT", None)], "USB and CAT were lost, TX is off by probe"),
                      ([("link", None), ("CAT", None)], "nothing read whether TX is off: CHECK THE RADIO NOW")):
        assert says in U.tx_says(types.SimpleNamespace(tx_src=src))


@pytest.mark.parametrize("row", ["X", "T2", "T3"])
def test_a_dry_run_names_tx_lock_and_a_key_up_refuses_on_it(krig, row):
    radio, run = krig
    radio.settings[169][0] = 1
    args = {"X": [], "T2": ["--paths", "link", "--count", "1"], "T3": ["--case", "repeats"]}[row]
    code, out = run(row, *args, "--dry")
    assert code == 0 and "TX lock is on: a run with --tx refuses" in out and radio.keyups == 0, out
    code, out = run(row, *args)
    assert code == 3 and "TX lock" in out and radio.keyups == 0, out


def test_a_dry_run_measures_the_probe_for_10_s(xrig):
    radio, run = xrig
    code, out = run("--max-step", "2", "--dry", "--swr-blind-ok", "40m")
    lines = [x for x in out.splitlines() if x.startswith("DRY X: watch held 10.")]
    assert code == 0 and len(lines) == 1 and "10.0 a second, 100 ms apart (longest 100 ms)" in lines[0], out


def test_ptt_why_no_power():
    """The no-power trip's number, 77, comes with its words, as 76 does."""
    assert "check 77: no power measured" in U.ptt_why(bytes([0, 1, 77]))
    assert U.ptt_why(bytes([0, 1, 90])).endswith("check 90)")


def test_ptt_why_70cm():
    """70 cm but narrow FM from the microphone, 80 and 81, says which; 76 says 2 m has no setting."""
    assert "check 80: 70 cm sends the microphone's sound only" in U.ptt_why(bytes([0, 1, 80]))
    assert "check 81: 70 cm keys in narrow FM only" in U.ptt_why(bytes([0, 1, 81]))
    assert "check 85: the power meter's rest isn't read" in U.ptt_why(bytes([0, 1, 85]))
    assert "check 83: the Watt protection limit is under the least power" in U.ptt_why(bytes([0, 1, 83]))
    assert "2 m stays off for now)" in U.ptt_why(bytes([0, 1, 76]))


def test_ptt_why_vu_low():
    """V/UHF with no drive level that gives enough power, 79, says why."""
    assert "check 79: too little power on this frequency for a bad SWR to show)" in U.ptt_why(bytes([0, 1, 79]))


def test_ptt_why_image_cut():
    """An image whose end is missing, 78, says so and what to do."""
    assert "check 78: the firmware in the radio is not complete: write it again)" in U.ptt_why(bytes([0, 1, 78]))


class Canned:
    """A port that answers every request with the frames given: (item, flags, value)."""

    def __init__(self, *rows):
        self.rows, self.out = rows, b""

    def write(self, data):
        self.out += b"".join(U.frame(T.SETTING, 7, struct.pack("<HBiiiB", i, f, v, 0, 59, 0)) for i, f, v in self.rows)

    def read(self, timeout):
        out, self.out = self.out, b""
        return out


@pytest.mark.parametrize("rows, want", [
    ([(U.ITEM + 169, 1, 0)], 0),
    ([(0x101D, 3, 1), (U.ITEM + 169, 1, 0)], 0),              # the clock's second, pushed before the answer
    ([(U.ITEM + 169, 3, 1), (U.ITEM + 169, 1, 0)], 0),        # the row itself, pushed before the answer
    ([(U.ITEM + 506, 1, 1), (U.ITEM + 169, 1, 0)], None),     # a late answer to an earlier read
    ([(0x101D, 3, 1)], None),                                 # a push and no answer
])
def test_a_read_of_a_row_takes_that_rows_answer_only(rows, want):
    now = [0.0]

    def clock():
        now[0] += 0.05
        return now[0]
    k = U.Link(Canned(*rows), io.StringIO(), clock=clock)
    if want is None:
        with pytest.raises(U.LinkLost):
            k.setting(169)
    else:
        assert k.setting(169)[0] == want
