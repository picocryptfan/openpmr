"""mode_send.py against a radio made of Python: no port is opened, nothing is keyed. The call sign here is made up."""

import io
import json
import os
import signal
import struct
import sys

import pytest

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import mode_send as M  # noqa: E402

U, T = M.uc, M.T
CALL, GRID = "Q0TEST", "AA00"
HZ = {"packet": 29300000}


HELP_5 = b"Outside tuner: with Tuner off, a held TUNE sends about 5 W, 3 s at most, on 160, 40, 20 and 17 m."      # 8e7682f23
HELP_7 = b"Outside tuner: with Tuner off, a held TUNE sends about 7 W, 3 s at most, never over the power set."      # 75d157ec7


class Radio:
    """The radio's side of the link, on a clock the port's reads move. `at` holds (s after key-up, what happens)."""

    def __init__(self):
        self.t, self.items, self.mode_row = 1000.0, {}, 1
        for n, v in U.prot_want().items():
            self.items[U.ITEM + U.TX_ITEMS[n]] = v
        self.items |= {U.ITEM + U.TX_ITEMS["tx_timer"]: 50, U.ITEM + U.LOW_POWER: 0, U.ITEM + U.POWER_WATTS: 0,
                       U.ITEM + U.TX_ITEMS["tx_lock"]: 1, M.MODE_ITEM: 1}
        self.hz, self.step, self.flags, self.keyups = 7100000, 20, 0, 5
        self.on = self.plan = self.ptt_seen = None
        self.pa, self.mv, self.swr, self.fwd, self.trip = 300, 12500, 110, 10, 0
        self.at, self.out, self.dead, self.mute, self.stuck, self.no_end = [], b"", False, False, 0, False
        self.got, self.opens, self.lock_at_key, self.rows, self.last_push, self.said_s = [], 0, None, set(), 0.0, 0
        self.access, self.text_room, self.lose_lock = b"\x02\x00", 0, False
        self.dec, self.seq = M.rx.Decoder(), 0
        self.fd = None
        self.held, self.side_rule, self.scale = '', False, 0
        self.items[M.OLIVIA_ITEM] = 2
        self.caps2, self.raw, self.mode_now, self.off_ms, self.rec_swr = M.CAPS2["hell"], None, 1, 100, 0      # HELLO_ACK's second word, 0 from an older image; the record's watts x 1000; STATE's mode
        self.words, self.keep_watts, self.most_dw = HELP_5, False, 200      # the Hold TUNE row's help; a step that ends no watts; Watt protection
        self.floor, self.kept_low = 0, 1         # the tuner's floor, and whether a stored power is keyed as set (no row for it on batch-12c)

    def image(self, name):
        """The settings rows of test.15 (cefd99bb8), as made, or of batch-12c (d55f20938)."""
        if name == "batch-12c":
            del self.items[U.ITEM + U.LOW_POWER]
            self.items |= {M.POWER_BY: 0, U.ITEM + U.PCT_WATTS: 0}

    def step_use(self):
        """STATE's step, the floor in it (RadioManagement_PowerStepUse)."""
        return self.step if self.items.get(U.ITEM + U.LOW_POWER, self.kept_low) else max(self.step, self.floor)

    def set_step(self):
        """watts-power on: a step set last ends the watts and the floor kept from an older build (pwr_form)."""
        if M.POWER_BY in self.items:
            self.items[U.ITEM + U.POWER_WATTS], self.kept_low = self.items[U.ITEM + U.POWER_WATTS] * self.keep_watts, 1

    # the clock and the port
    def clock(self): return self.t
    def sleep(self, s): self.t += s
    def wall(self): return 1.8e9 + self.t
    def open(self, _path):
        self.opens += 1
        self.dead = self.dead and self.opens < 3
        if self.dead:
            raise OSError("gone")
        return self
    def close(self): pass

    def write(self, data):
        if self.dead:
            raise OSError("gone")
        for mtype, seq, p in self.dec.feed(data, int(self.t * 1000)):
            self.got.append((self.t, mtype, bytes(p)))
            self.handle(mtype, seq, bytes(p))

    def read(self, timeout):
        self.t += min(timeout, 0.02)
        if self.dead:
            raise OSError("gone")
        self.tick()
        out, self.out = self.out, b""
        return out

    def say(self, mtype, p, seq=None):
        if not self.mute:
            self.seq = (self.seq + 1) & 0xFF
            self.out += U.frame(mtype, self.seq if seq is None else seq, p)

    # what it does
    def key(self, kind, secs):
        self.plan = (kind, self.t + (secs[0] if isinstance(secs, tuple) else 0.05), secs[1] if isinstance(secs, tuple) else secs)

    def tick(self):
        if self.plan and self.on is None and self.t >= self.plan[1]:
            self.on, self.keyups = self.t, self.keyups + 1
            self.lock_at_key = self.items[U.ITEM + U.TX_ITEMS["tx_lock"]]
        if self.on is not None:
            for x in [x for x in self.at if self.t - self.on >= x[0]]:
                self.at.remove(x)
                x[1](self)
            if self.on is not None and not self.no_end and self.t - self.on >= self.plan[2]:
                self.finish()
        if self.t - self.last_push >= 0.1:
            self.last_push = self.t
            self.say(T.METERS, struct.pack("<hHHHh", -900, 0, 0, self.mv, self.pa))
            if int(self.t) != self.said_s:               # as Pmr171Menu_PushPoll: each row that changed since its last pass, the clock's too
                self.said_s = int(self.t)
                for i, v, top in ((0x101D, self.said_s % 60, 59), (0x101C, self.said_s // 60 % 60, 59), (0x101B, 12, 23)):
                    self.say(T.SETTING, struct.pack("<HBiii", i, 3, v, 0, top))
            if self.on is not None:
                self.say(U.TX_STATE, struct.pack("<BBHHHHHHhHIBB", 0, 0, 0, 0, 0, self.fwd, 0, self.swr, self.pa, self.mv, self.hz, 1, 0))
            if self.on is not None and self.plan[0] == "sstv":
                row = int((self.t - self.on) / 0.15)
                want = next((i for i in range(row, 240) if i not in self.rows), 240)
                self.say(M.SSTV_TX, struct.pack("<BBHHH", 2, 2, want, min(row, 240), 0))

    def finish(self):
        kind, self.on, self.plan = self.plan[0], None, None
        if kind == "text":
            self.say(U.TEXT_STATE, struct.pack("<BBHH", self.target, 0, 0, 20 if self.target == 1 else self.text_room))
        elif kind == "ft8":
            self.say(M.FT8_TX, struct.pack("<BBBBHH", 0, 7, 8, 0, 1500, 0))
        elif kind == "js8":
            self.say(M.JS8_TX, struct.pack("<BBBBBHH", 0, 1, 1, 8, 0, 1500, 0))
        elif kind == "sstv":
            self.on, self.plan = self.t, ("done", 0, 99)
            self.say(M.SSTV_TX, struct.pack("<BBHHH", 3, 2, 240, 240, 0))

    def unkey(self):
        if self.stuck > 0:
            self.stuck -= 1
        else:
            self.on = self.plan = None

    def handle(self, m, seq, p):
        if m == T.HELLO:
            self.say(T.HELLO_ACK, struct.pack("<BBHBBIB", 1, 6, 1024, 0, 2, 0xFFFFFFFF, 0) + (struct.pack("<BI", 0, self.caps2) if self.caps2 else b""), seq)
        elif m == T.CONTROL:
            self.say(T.ACCESS, self.access, seq)
        elif m == T.SUBSCRIBE:
            self.say(T.SUBSCRIBED, p, seq)
        elif m == T.STATE_GET or m == T.STATE_SET:
            if m == T.STATE_SET:
                assert p[0] in (0x20, 0x21, 0x10, 0x11)
                if p[0] & 1:
                    self.hz = struct.unpack_from("<I", p, 1)[0]
                    if self.side_rule:                   # a dial move picks the band's side
                        self.side_rule, self.items[M.MODE_ITEM] = False, 0
                if p[0] & 0x10:                          # watts alone: the step kept beside them is a lower one
                    dw = struct.unpack_from("<H", p, len(p) - 2)[0]
                    if dw > self.most_dw:
                        return self.say(T.ERROR, bytes([3, m, seq, 0]), seq)
                    self.items[U.ITEM + U.POWER_WATTS], self.step = dw, 13
                else:
                    self.step = p[-1]
                    self.set_step()
            self.say(T.STATE, struct.pack("<IIBBHHB", self.hz, self.hz, self.mode_now, self.flags | (self.on is not None) | 8 * bool(self.items.get(U.ITEM + 169)), 2700,
                                             self.items.get(U.ITEM + U.POWER_WATTS, 0), self.step_use()), seq)
        elif m == U.DIAG_GET:
            w = [0] * 22
            w[0], w[1], w[2], w[3] = U.TXL_MAGIC, self.keyups, self.hz, int((self.t - self.on) * 1000) if self.on else self.off_ms
            w[4], w[6], w[11] = self.fwd * 15 if self.raw is None else self.raw, self.rec_swr or self.swr, (self.on is not None) | self.trip << 8
            w[10] = self.scale << 16
            w[12], w[21] = (self.pa // 10 & 0xFFFF) << 16, self.mv // 10
            self.say(U.DIAG, struct.pack("<BB22I", 1, 0, *w), seq)
        elif m == U.SET_DESC:
            if struct.unpack_from("<H", p)[0] not in self.items:
                return self.say(T.ERROR, bytes([3, m, seq, 0]), seq)
            self.say(U.SET_DESC_R, p[:4] + struct.pack("<Hi", 2, 1) + b"\0" + bytes([len(self.words)]) + self.words + b"\x05Radio\x07Outside", seq)
        elif m in (T.SET_GET, T.SET_VALUE):
            i = struct.unpack_from("<H", p)[0]
            if i == M.STATION_ITEM:
                t = (self.held or "none").encode()
                return self.say(T.SETTING, struct.pack("<HBiiiB", i, 0, 0, 0, 0, len(t)) + t, seq)
            if i not in self.items:              # no such row: what batch-12c's first run got for "Low power"
                return self.say(T.ERROR, bytes([3, m, seq, 0]), seq)
            if m == T.SET_VALUE and not (self.lose_lock and i == U.ITEM + 169 and self.keyups > 5):
                self.items[i] = struct.unpack_from("<i", p, 2)[0]
            self.say(T.SETTING, struct.pack("<HBiii", i, 1, self.items[i], 0, 1000), seq)
        elif m == M.FT8_STATION:
            self.held = p.decode()
            self.say(m, p, seq)
        elif m == T.FT8_CLOCK:
            self.say(T.FT8_STATE, bytes(20), seq)
        elif m == U.TEXT_STATE_GET:
            self.say(U.TEXT_STATE, struct.pack("<BBHH", 1, 20, 0, 40), seq)
        elif m == U.TEXT_SEND and len(p) > 2:
            self.target = p[0]
            self.key("text", 8.0)
            self.say(U.TEXT_STATE, struct.pack("<BBHH", p[0], 20, len(p) - 2, 0), seq)
        elif m == M.FT8_SEND and p[0]:
            self.key("ft8", (2.5, 5.0 if self.items[M.MODE_ITEM] == 12 else 13.0))
            self.say(M.FT8_TX, struct.pack("<BBBBHH", 1, 1, 0, p[1], 1500, 300), seq)
        elif m == M.JS8_SEND and p[0]:
            self.key("js8", (2.5, 12.7))
            self.say(M.JS8_TX, struct.pack("<BBBBBHH", 1, 0, 1, 0, 0, 1500, 300), seq)
        elif m == M.PACKET:
            self.key("packet", 1.2)
            self.say(m, p, seq)
        elif m == M.SSTV_SEND and p[0]:
            self.say(M.SSTV_TX, struct.pack("<BBHHH", 1, 2, 0, 0, 0), seq)
        elif m == M.SSTV_PUT:
            self.rows.add(struct.unpack_from("<H", p, 2)[0])
        elif m == T.PTT and p == b"\x01":
            if self.plan is None:
                self.key("sstv", 37.0)
        elif (m, p) in M.STOPS:
            self.unkey()


class Watch:
    """The guard's place: which phases it was told, and whether the stop file was there when a send was armed."""
    all = []

    def __init__(self, port, stop, note, longest):
        self.phases, self.stop, self.longest, self.gone, self.armed = ["rest"], stop, longest, False, []
        Watch.all.append(self)

    def beat(self, phase=None):
        if phase == "send":
            self.armed.append(os.path.exists(self.stop))
        if phase:
            self.phases.append(phase)

    def lost(self): return self.gone


@pytest.fixture(params=["test.15", "batch-12c"])
def rig(request, monkeypatch, tmp_path):
    monkeypatch.setattr(U, "KEY_DIR", str(tmp_path / "keys"))
    monkeypatch.setattr(M, "POLL_S", M.POLL_S)           # tuner() sets its own
    monkeypatch.setenv("OPENPMR_RADIO_LOCK", str(tmp_path / "radio.lock"))
    Watch.all.clear()
    st = tmp_path / "station"
    st.write_text(f"# made up\nexport CALL='{CALL}'\nGRID={GRID}\n")
    r = Radio()
    r.image(request.param)
    r.dir, r.station = tmp_path / "run", str(st)

    def run(mode, *more, hz=None, step=15, station=True, key=("--key", "--bench")):
        out = io.StringIO()
        argv = [mode, "--hz", str(hz or HZ.get(mode, 14080000)), "--step", str(step), "--run", str(r.dir), *key, *more]
        code = M.main(argv + (["--station", r.station] if station else []), opener=r.open, clock=r.clock, sleep=r.sleep,
                      wall=r.wall, boot=r.clock, out=out, **{"guard": Watch, **r.kw})
        r.line = out.getvalue()
        figs = sorted(r.dir.glob("*.json")) if r.dir.exists() else []
        r.fig = json.loads(figs[-1].read_text()) if figs else {}
        return code
    r.kw, r.run = {}, run
    return r


def back(r):
    """Everything as it was found, TX lock on, receiving."""
    return (r.hz, r.step, r.items[M.MODE_ITEM], r.items[U.ITEM + 437], r.items.get(U.ITEM + U.LOW_POWER, 0), r.items[U.ITEM + 169], r.on) \
        == (7100000, 20, 1, 50, 0, 1, None)


def frames(r, mtype):
    return [p for _, m, p in r.got if m == mtype]


@pytest.mark.parametrize("mode", sorted(M.MODES))
def test_each_mode_sends_records_and_puts_back(rig, mode):
    assert rig.run(mode) == 0, rig.line
    assert back(rig) and rig.keyups == 6 and rig.lock_at_key == 0
    f = rig.fig
    assert f["watts"] == 1.0 and f["swr"] == 1.1 and f["pa_c"] == 30.0 and f["supply_v"] == 12.5 and f["keyups"] == 1
    assert f["keyed_s"] > 1 and f["ended"] and f["unkeyed"] and f["tx_lock_on"] and "utc" in f
    if mode == "sstv":
        assert rig.rows == set(range(240))


def test_the_record_and_the_output_never_hold_the_station(rig):
    for mode in M.MODES:
        assert rig.run(mode) == 0
        text = rig.line + "".join(p.read_text() for p in rig.dir.iterdir()) + "".join(p.name for p in rig.dir.iterdir())
        for secret in (CALL, GRID, CALL.encode().hex(), GRID.encode().hex(), bytes(ord(c) << 1 for c in CALL).hex()):
            assert secret not in text
    assert any(CALL.encode() in p for p in frames(rig, U.TEXT_SEND))      # it did go to the radio
    assert rig.held == ""                                              # and doesn't stay in its settings


def test_dry_run_opens_no_port(rig):
    for mode in M.MODES:
        assert rig.run(mode, key=()) == 0 and "DRY" in rig.line and CALL not in rig.line
    assert rig.opens == 0 and not rig.dir.exists()


REFUSALS = [
    ("ft8", {"hz": 14348000}, "each side"), ("ft8", {"hz": 7000000}, "each side"), ("cw", {"hz": 27000000}, "each side"),
    ("cw", {"hz": 5350000}, "each side"), ("ft8", {"hz": 50313000}, "each side"), ("packet", {"hz": 14080000}, "each side"),
    ("cw", {"step": 26}, "step"), ("cw", {"step": 0}, "step"), ("ft8", {"station": False}, "call sign"),
    ("js8", {"station": False}, "call sign"), ("packet", {"station": False}, "call sign"),
    ("cw", {"station": False, "key": ("--key", "--air")}, "call sign"), ("sstv", {"key": ("--key", "--air")}, "bench"),
    ("cw", {"hz": 28100000, "key": ("--key", "--air")}, "bench"), ("cw", {"key": ("--key",)}, "--bench or --air"),
]


@pytest.mark.parametrize("mode,kw,why", REFUSALS)
def test_refused_before_the_port(rig, mode, kw, why):
    assert rig.run(mode, **kw) == 3 and why in rig.line and rig.opens == 0


def test_a_bad_station_file_is_refused_and_not_repeated(rig, tmp_path):
    (tmp_path / "station").write_text("CALL=SECRETWORDS1\nGRID=ZZ99\n")
    assert rig.run("ft8") == 3 and "SECRET" not in rig.line and "ZZ99" not in rig.line


@pytest.mark.parametrize("mode,text", [("cw", "0 " * 30), ("rtty", "TEST " * 13), ("psk31", "TEST " * 12), ("cw", "A;B")])
def test_a_text_too_long_or_odd_never_keys(rig, mode, text):
    assert rig.run(mode, "--text", text) == 3 and rig.keyups == 5


def setat(**kw):
    def go(r):
        for k, v in kw.items():
            setattr(r, k, v)
    return go


def die(r):
    r.dead, r.opens = True, 1


STOPS = [
    ("PA", setat(pa=500), False), ("supply", setat(mv=11400), False), ("SWR", setat(swr=310), False),
    ("tripped", setat(trip=1), False), ("missed read", setat(mute=True), True), ("rx_hz", setat(hz=14081000), True),
    ("power_step", setat(step=6), True), ("flags", setat(flags=2), True), ("USB link was lost", die, True),
    ("control was taken", lambda r: r.say(T.ACCESS, b"\x00\x06"), True), ("more power", setat(fwd=900), False),
    ("PTT", lambda r: r.say(T.PTT_STATE, b"\x00\x06\x00"), True), ("setting", lambda r: r.say(T.SETTING, struct.pack("<HBiii", 0x41E8, 1, 9, 0, 99)), True),
    ("restarted", setat(keyups=0), True), ("key-ups", lambda r: setattr(r, "keyups", 40), True),
    ("not known", setat(pa=-32768), False),
]


@pytest.mark.parametrize("why,what,touched", STOPS, ids=[s[0] for s in STOPS])
@pytest.mark.parametrize("mode", ["cw", "ft8", "sstv"])
def test_each_limit_unkeys_at_once_and_stops_for_good(rig, mode, why, what, touched):
    rig.no_end, when = True, []

    def go(r):
        what(r)
        when.append(r.t)
        if r.mute:
            r.at.append((0, lambda r: None))
    rig.at = [(1.0, go)]
    real = rig.unkey

    def unkey():
        when.append(rig.t)
        rig.mute = False
        real()
    rig.unkey = unkey
    assert rig.run(mode) == 2 and why in rig.line, rig.line
    assert when[1] - when[0] < 0.8 + (0.5 if why == "USB link was lost" else 0)
    assert rig.on is None and rig.fig["unkeyed"] and rig.items[U.ITEM + 169] == 1 and rig.fig["tx_lock_on"]
    assert (rig.items[M.MODE_ITEM] == 1) is not touched            # put back only when nobody was at the radio
    keyed = rig.keyups
    rig.t += 100
    assert rig.run(mode) == 3 and "delete" in rig.line and rig.keyups == keyed


def test_longer_than_the_longest_send_is_stopped(rig):
    for mode, m in M.MODES.items():
        assert m.max_s < M.TIMER_S
    rig.no_end = True
    assert rig.run("ft8") == 2 and "longest" in rig.line and rig.on is None
    assert 14.0 < rig.fig["keyed_s"] < 14.5


def test_the_unkey_is_tried_until_the_radio_receives(rig):
    rig.at, rig.no_end, rig.stuck = [(1.0, setat(swr=400))], True, 60
    assert rig.run("cw") == 2 and rig.fig["unkeyed"] and rig.on is None


def test_an_unkey_never_confirmed_says_so(rig):
    rig.at, rig.no_end, rig.stuck = [(1.0, setat(swr=400))], True, 10 ** 9
    assert rig.run("cw") == 2 and "UNKEY NOT CONFIRMED" in rig.line and not rig.fig["unkeyed"]


def test_a_lock_that_does_not_go_on_is_said(rig):
    rig.lose_lock = True
    assert rig.run("cw") == 1 and "TX LOCK NOT CONFIRMED ON" in rig.line


def test_gap_and_lock_order(rig):
    assert rig.run("packet") == 0 and rig.run("packet") == 0
    sent = [t for t, m, _ in rig.got if m == M.PACKET]
    assert sent[1] - sent[0] >= 30
    lock = [(t, struct.unpack_from("<i", p, 2)[0]) for t, m, p in rig.got if m == T.SET_VALUE and p[:2] == struct.pack("<H", U.ITEM + 169)]
    off, on = next(t for t, v in lock if not v), next(t for t, v in lock if v and t > sent[0])
    assert 0 <= sent[0] - off < 0.2 and on - sent[0] < 3


@pytest.mark.parametrize("item,value,why", [(U.ITEM + 426, 0, "SWR trip"), (U.ITEM + U.POWER_WATTS, 50, "Power in watts"), (M.MODE_ITEM, 20, "mode")])
def test_set_up_refusals(rig, item, value, why):
    rig.items[item] = value
    assert rig.run("cw") == 3 and why in rig.line and rig.keyups == 5


def test_hot_pa_or_low_supply_before_the_send(rig):
    rig.pa = 510
    assert rig.run("cw") == 2 and rig.keyups == 5 and rig.items[M.MODE_ITEM] == 1


def test_dropped_text_and_no_key_up(rig):
    rig.text_room = 20
    assert rig.run("rtty") == 2 and "dropped" in rig.line


def test_a_signal_unkeys(rig):
    def sig(_r):
        raise KeyboardInterrupt
    rig.at = [(1.0, sig)]
    assert rig.run("ft8") == 2 and rig.on is None and back(rig)


KEYING = [(U.TEXT_SEND, b"\x01\x03TEST"), (U.TEXT_SEND, b"\x04\x03TEST"), (M.FT8_SEND, b"\x03\x00\xdc\x05CQ"), (M.JS8_SEND, b"\x03\xdc\x05"),
          (M.PACKET, b"\x00\x01" + bytes(20)), (M.SSTV_SEND, b"\x01\x02"), (T.PTT, b"\x01")]


@pytest.mark.parametrize("mtype,p", KEYING)
def test_keying_frames_only_as_granted_and_never_by_usbctl(mtype, p):
    f = U.frame(mtype, 1, p)
    for no in (set(), {(mtype, p + b"x")}):
        with pytest.raises(U.Refused):
            M.send_guard(f, no)
    with pytest.raises(U.Refused):
        U.link_guard(f, tx=False)
    if mtype != T.PTT:
        with pytest.raises(U.Refused):
            U.link_guard(f, tx=True)                       # usbctl refuses these with --tx too
    ok = {(mtype, p)}
    assert M.send_guard(f, ok) == mtype
    if mtype != T.PTT:
        with pytest.raises(U.Refused):
            M.send_guard(f, ok)                            # once each


def left(r): return (r.dir.parent / "keys" / M.STOP_FILE).exists()


def test_the_stop_file_is_there_before_the_key_up_and_goes_at_a_clean_end(rig):
    for mode in M.MODES:
        assert rig.run(mode) == 0 and not left(rig)
        assert Watch.all[-1].armed == [True] and Watch.all[-1].phases == ["rest", "send", "out", "rest", "done"]
    rig.lose_lock, rig.keyups = True, 5
    assert rig.run("cw") == 1 and left(rig) and Watch.all[-1].phases[-1] == "over"


def test_signals_together_cannot_cut_the_unkey(rig):
    some = {signal.SIGTERM, signal.SIGHUP}    # more at once overflow the small signal stack of pytest's faulthandler: test_mode_guard.py sends seven

    def hit(_r=None):
        signal.pthread_sigmask(signal.SIG_BLOCK, some)
        for s in some:
            os.kill(os.getpid(), s)
        signal.pthread_sigmask(signal.SIG_UNBLOCK, some)
    rig.at, rig.no_end = [(1.0, hit)], True
    real = rig.unkey
    rig.unkey = lambda: (hit(), real())                  # and again in the middle of the unkey
    assert rig.run("olivia") == 2 and back(rig) and left(rig) and rig.fig["unkeyed"] and rig.fig["tx_lock_on"]
    assert rig.fig["exit"] == 2 and M.CATCH and some <= set(M.CATCH)


def test_a_signal_while_a_stop_is_handled(rig, monkeypatch):
    """It comes after the first except was entered: the outer one takes it, and the first reason stays."""
    real = M.hold_signals
    n = []

    def hold():
        if not n:
            n.append(1)
            os.kill(os.getpid(), signal.SIGTERM)
        real()
    monkeypatch.setattr(M, "hold_signals", hold)
    rig.at, rig.no_end = [(1.0, setat(swr=400))], True
    assert rig.run("olivia") == 2 and "SWR 4" in rig.line and back(rig) and n


class BadLog:
    def __init__(self, r, f): self.r, self.f = r, f
    def write(self, s):
        if self.r.keyups > 5:
            raise OSError(28, "full")
        return self.f.write(s)
    def close(self):
        self.f.close()
        raise OSError(28, "full")


@pytest.mark.parametrize("record_too", [False, True])
def test_a_full_disk_never_blocks_the_unkey(rig, monkeypatch, record_too):
    real, whole = open, M.write_whole
    monkeypatch.setattr(M, "open", lambda n, *a, **k: BadLog(rig, real(n, *a, **k)) if str(n).endswith("jsonl") else real(n, *a, **k), raising=False)

    def write(path, text):
        if record_too and rig.keyups > 5:
            raise OSError(28, "full")
        whole(path, text)
    monkeypatch.setattr(M, "write_whole", write)
    rig.at, rig.no_end = [(1.0, setat(swr=400))], True
    assert rig.run("cw") == 2 and "SWR 4" in rig.line and back(rig) and left(rig) and any(p for p in rig.got if (p[1], p[2]) in M.STOPS)
    assert ("NOT WRITTEN" in rig.line) is record_too


def test_no_stop_file_no_key_up(rig, monkeypatch):
    real = M.write_whole

    def none(path, text):                                # the found file has a test of its own
        if path.endswith(M.STOP_FILE):
            raise OSError(28, "full")
        real(path, text)
    monkeypatch.setattr(M, "write_whole", none)
    assert rig.run("cw") == 3 and rig.keyups == 5 and "stop file" in rig.line and back(rig)


def test_the_stop_file_is_looked_for_again_under_the_lock(rig, monkeypatch):
    real = M.rx.RL.hold

    def hold(what):
        os.makedirs(U.KEY_DIR, exist_ok=True)
        open(os.path.join(U.KEY_DIR, M.STOP_FILE), "w").close()          # the run it waited for stopped
        return real(what)
    monkeypatch.setattr(M.rx.RL, "hold", hold)
    assert rig.run("cw") == 3 and rig.opens == 0 and "delete" in rig.line


def test_usbctls_record_and_a_git_folder_refuse(rig, tmp_path):
    os.makedirs(U.KEY_DIR)
    f = tmp_path / "keys" / U.FOUND_RECORD
    f.write_text("{}")
    assert rig.run("cw") == 3 and "not put back" in rig.line and rig.opens == 0
    f.unlink()
    (tmp_path / ".git").mkdir()
    assert rig.run("cw") == 3 and "git" in rig.line and rig.opens == 0


def test_no_watchdog_no_send(rig):
    rig.kw = {"guard": None}
    assert rig.run("cw") == 3 and rig.keyups == 5
    rig.kw = {}
    rig.at, rig.no_end = [(1.0, lambda _r: setattr(Watch.all[-1], "gone", True))], True
    assert rig.run("cw") == 2 and "watchdog is gone" in rig.line and back(rig)


AIR = ("--key", "--air")


@pytest.mark.parametrize("hz,low,top", [(3580000, 8, 9), (7040000, 13, 14), (14080000, 13, 13), (18100000, 12, 12), (10140000, None, 9), (21080000, None, 9)])
def test_air_steps(rig, hz, low, top):
    """In FM, as the table was read; a mode that sends more has its own (below)."""
    assert M.air_steps(M.band_of(hz)) == (low, top)
    low, top = M.air_steps(M.band_of(hz), M.MODES["ft8"].level)
    assert rig.run("ft8", hz=hz, step=top + 1, key=AIR) == 3 and "highest step" in rig.line and rig.opens == 0
    assert rig.run("ft8", hz=hz, step=(low or top + 1) - 1, key=AIR) == 3 and ("reads no true SWR" if low else "no step on") in rig.line and rig.opens == 0


def test_air_sends_low_first_then_the_step_asked_for(rig):
    steps, real, rig.fwd = [], rig.key, 10
    rig.key = lambda *a: (steps.append((rig.t, rig.step)), real(*a))
    assert rig.run("rtty", step=10, key=AIR) == 0, rig.line
    assert [s for _, s in steps] == [10, 10] and steps[1][0] - steps[0][0] >= 30 and rig.keyups == 7 and back(rig)
    assert rig.fig["first"]["step"] == 10 and rig.fig["first"]["swr"] == 1.1 and rig.fig["step"] == 10
    locks = [struct.unpack_from("<i", p, 2)[0] for _, m, p in rig.got if m == T.SET_VALUE and p[:2] == struct.pack("<H", U.ITEM + 169)]
    assert locks == [1, 0, 1, 0, 1]
    rig.t += 100
    assert rig.run("rtty", step=10, key=AIR) == 0 and rig.keyups == 9                  # the same step, short and then whole


def test_air_with_no_swr_read_or_a_high_one_ends_at_the_first_step(rig, tmp_path):
    """No reading is a stop for good; a high one, with no carrier for the tuner in the image, is NO SEND."""
    for kw, why, code in ((dict(fwd=0), "no SWR was read", 2), (dict(fwd=10, swr=300), "SWR 3.00", 1), (dict(fwd=10, swr=0), "no SWR was read", 2)):
        setat(**kw)(rig)
        keyed = rig.keyups
        assert rig.run("rtty", step=10, key=AIR) == code and why in rig.line and rig.keyups == keyed + 1 and back(rig), rig.line
        assert rig.step == 20
        assert left(rig) == (code == 2)
        (tmp_path / "keys" / M.STOP_FILE).unlink(missing_ok=True)
        rig.t += 100


def test_a_bench_send_with_no_swr_is_not_a_clean_sent(rig):
    rig.swr = 0
    assert rig.run("cw") == 1 and "no SWR was read" in rig.line and not left(rig)


def test_the_mode_is_read_again_after_the_dial(rig):
    rig.side_rule = True
    assert rig.run("ft8") == 0, rig.line
    sent = next(i for i, (_, m, _) in enumerate(rig.got) if m == M.FT8_SEND)
    assert (T.SET_VALUE, struct.pack("<Hi", M.MODE_ITEM, 7)) in [(m, p) for _, m, p in rig.got[:sent]] and back(rig)


@pytest.mark.parametrize("pair,code", [(2, 0), (0, 0), (15, 0), (16, 3), (99, 3)])
def test_olivia_time_is_worked_out(rig, pair, code):
    rig.items[M.OLIVIA_ITEM] = pair
    assert rig.run("olivia") == code, rig.line
    assert round(M.olivia_secs(2, "x" * 24), 1) == 20.5 and round(M.olivia_secs(6, "x" * 24), 1) == 14.4
    rig.items[M.OLIVIA_ITEM] = 0
    rig.t += 100
    assert rig.run("olivia", "--text", "TEST " * 8) == 3 and "over 45 s" in rig.line


def test_the_station_found_goes_back(rig):
    for found in ("Q1OLD BB11", ""):
        rig.held = found
        assert rig.run("js8") == 0 and rig.held == found and "Q1OLD" not in rig.line + "".join(p.read_text() for p in rig.dir.iterdir())
    rig.at = [(1.0, setat(step=6))]
    assert rig.run("ft8") == 2 and "still holds the call sign" in rig.line and CALL not in rig.line


def test_text_with_the_call_sign_is_refused(rig):
    for t in ("CQ DE " + CALL, "cq q0 test", GRID):
        assert rig.run("cw", "--text", t) == 3 and "call sign" in rig.line and CALL not in rig.line and rig.opens == 0


def test_the_older_tools_logs_hide_the_call_sign():
    from types import SimpleNamespace as N
    for link in (lambda f: U.Link(None, f), lambda f: M.rx.Link(None, f)):
        f = io.StringIO()
        k = link(N(write=f.write))
        for t in (0x51, 0x95, 0x96, 0x97, 0x98, 0x9E, 0x9F):
            k._note("in", t, 1, b"\x01" + CALL.encode())
        k._note("in", T.SETTING, 1, struct.pack("<HBiiiB", M.STATION_ITEM, 0, 0, 0, 0, 6) + CALL.encode())
        assert CALL.encode().hex() not in f.getvalue() and f.getvalue().count("\n") == 8
        k._note("in", T.STATE, 1, b"\x07\x08")
        assert '"hex": "0708"' in f.getvalue()


@pytest.mark.parametrize("mode", ["ft8", "js8", "cw"])
def test_the_gap_counts_from_the_last_key_up_that_could_be(rig, monkeypatch, mode):
    """One mark, before the key-up, as none is written while keyed (N1): a run cut off there leaves 30 s from the end of
    its longest send and the TX timer after it."""
    seen, real = [], U.gap_mark

    def mark(ctx, on):
        real(ctx, on)
        if on:
            t, rig.t = rig.t, rig.t + M.longest_s(M.MODES[mode]) + M.TIMER_S
            seen.append((t, rig.keyups, U.gap_left(ctx, M.GAP_S)[0]))
            rig.t = t
    monkeypatch.setattr(U, "gap_mark", mark)
    assert rig.run(mode) == 0 and len(seen) == 1 and seen[0][1] == 5 and seen[0][2] == pytest.approx(M.GAP_S)


def test_stops_need_no_grant():
    for mtype, p in M.STOPS:
        assert M.send_guard(U.frame(mtype, 1, p), set()) == mtype


def test_record_starts_and_ends_the_recorder(rig):
    ran = []

    class P:
        def __init__(self, argv, **_kw): ran.append(argv)
        def terminate(self): ran.append("end")
        def wait(self, _s): pass
    rig.kw = {"popen": P}
    assert rig.run("ft8", "--record", "plughw:9") == 0
    assert ran[0][:4] == ["arecord", "-q", "-D", "plughw:9"] and ran[-1] == "end"
    assert set(M.READERS) == set(M.MODES)

    def none(*_a, **_k):
        raise FileNotFoundError
    rig.kw = {"popen": none}
    assert rig.run("ft8", "--record", "plughw:9") == 0 and "did not start" in rig.fig["sound"]


# --- the second TX review (25 Dec 2026) -----------------------------------------------------------------------
@pytest.mark.parametrize("mode,why", [("rtty", ""), ("js8", ""), ("cw", "SWR 4")])
def test_nothing_is_written_to_the_disk_while_keyed(rig, monkeypatch, mode, why):
    """N1: a program waiting for a stalled disk can't be killed, nor its port closed."""
    bad, real, whole, mark = [], open, M.write_whole, U.gap_mark

    def keyed(what):
        if rig.on is not None or rig.plan is not None:
            bad.append(what)

    class F:
        def __init__(self, f): self.f = f
        def write(self, s):
            keyed("the log")
            return self.f.write(s)
        def flush(self): self.f.flush()
        def close(self): self.f.close()
    monkeypatch.setattr(M, "open", lambda n, *a, **k: F(real(n, *a, **k)) if str(n).endswith("jsonl") else real(n, *a, **k), raising=False)
    monkeypatch.setattr(M, "write_whole", lambda *a: (keyed("a file"), whole(*a)))
    monkeypatch.setattr(U, "gap_mark", lambda *a: (keyed("the gap"), mark(*a)))
    if why:
        rig.at, rig.no_end = [(1.0, setat(swr=400))], True
    assert rig.run(mode) == (2 if why else 0) and why in rig.line, rig.line
    assert not bad
    with real(next(rig.dir.glob("*.jsonl"))) as f:
        types = [json.loads(x)["type"] for x in f]
    assert U.TX_STATE in types and types.count(T.BYE) == 1          # the send's own frames are in it, and what came after


HANDS = [("swr_trip", U.ITEM + 426, 0), ("tx_timer", U.ITEM + 437, 0), ("low_power", U.ITEM + U.LOW_POWER, 0), ("watt_prot", U.ITEM + 673, 0),
         ("pa_limit", U.ITEM + 878, 0), ("tx_range", U.ITEM + 490, 9), ("watts", U.ITEM + U.POWER_WATTS, 50), ("tx_lock", U.ITEM + 169, 0), ("power_by", M.POWER_BY, 1),
         ("mode", M.MODE_ITEM, 3), ("step", None, 20)]


@pytest.mark.parametrize("nth", [1, 2])
@pytest.mark.parametrize("name,item,value", HANDS, ids=[h[0] for h in HANDS])
def test_a_setting_changed_before_a_key_up_stops_the_run(rig, monkeypatch, name, item, value, nth):
    """N2: with no word from the radio, as late as the last file before the key-up, for the first send and the second."""
    if item is not None and item not in rig.items:
        pytest.skip("this image has no such row")
    whole, n, rig.fwd = M.write_whole, [], 10

    def write(path, text):
        whole(path, text)
        if "on the air" in text:
            n.append(1)
            if len(n) == nth:
                if item is None:
                    rig.step = value
                else:
                    rig.items[item] = value
    monkeypatch.setattr(M, "write_whole", write)
    assert rig.run("rtty", step=10, key=AIR) == 2 and "changed at the radio" in rig.line, rig.line
    assert len(n) == nth and rig.keyups == 4 + nth and rig.on is None and rig.items[U.ITEM + 169] == 1 and left(rig)
    assert len([p for p in frames(rig, U.TEXT_SEND) if len(p) > 2]) == nth - 1          # not even asked for


@pytest.mark.parametrize("item", [U.ITEM + 426, U.ITEM + 437, U.ITEM + 88])
def test_a_setting_the_radio_reports_just_before_the_key_up_stops_it(rig, item):
    """N2: between the last look and the key-up, where the next request would drop the radio's word of it."""
    real = rig.handle

    def handle(m, seq, p):
        real(m, seq, p)
        if m == T.SET_VALUE and struct.unpack("<Hi", p) == (U.ITEM + 169, 0):
            rig.say(T.SETTING, struct.pack("<HBiii", item, 1, 7, 0, 1000))
    rig.handle = handle
    assert rig.run("rtty") == 2 and "a setting was changed" in rig.line and rig.keyups == 5 and rig.items[U.ITEM + 169] == 1, rig.line


@pytest.mark.parametrize("mode", ["cw", "rtty", "psk31", "olivia", "ft8", "ft4", "js8"])
def test_air_first_send_is_short_and_low(rig, mode):
    """N3: the mode's own tones, cut within 3 s; then the step asked for, whole."""
    ups, real, rig.fwd = [], rig.tick, 10

    def tick():
        was = rig.on
        real()
        if was is None and rig.on is not None:
            ups.append([rig.step, rig.t, None])
    stop = rig.unkey
    rig.unkey = lambda: (stop(), [u.__setitem__(2, rig.t) for u in ups if u[2] is None])
    rig.tick = tick
    low, top = M.air_steps("40m", M.MODES[mode].level)
    assert rig.run(mode, hz=7040000, step=top, key=AIR) == 0, rig.line
    assert [u[0] for u in ups] == [low, top] and 2.0 < ups[0][2] - ups[0][1] <= 3.0 and ups[1][1] - ups[0][2] >= 30
    assert rig.fig["first"]["swr"] == 1.1 and rig.fig["first"]["keyed_s"] <= 3.0 and rig.fig["keyed_s"] > 3.0


def test_air_first_send_over_its_time_stops_for_good(rig, monkeypatch):
    monkeypatch.setattr(M, "AIR_FIRST_S", 9.0)
    rig.fwd = 10
    assert rig.run("rtty", step=10, key=AIR) == 2 and "first send's 3.0 s" in rig.line and rig.keyups == 6 and left(rig)


def test_air_first_step_goes_by_the_readings_so_far(rig, tmp_path):
    f = tmp_path / "keys" / "rota" / "tx-results.tsv"
    f.parent.mkdir(parents=True)

    def table(*rows):
        f.write_text("time\tkhz\tstep\tms\twatts\n" + "".join("x\t" + "\t".join(map(str, r)) + "\n" for r in rows))
    table((7165, 13, 900, .15), (7165000, 13, 900, .12), (7165, 13, 900, .15), ("?", 12, 900, 0))
    assert M.air_steps("40m") == (12, 14) and M.air_steps("20m") == (13, 13)         # the least reading counts, in kHz or Hz
    table((7165, 10, 900, .05), (7165, 11, 900, .05), (7165, 12, 900, .05), (7165, 13, 900, .05))
    assert M.air_steps("40m") == (None, 14)                                          # 14 is 4.3 W
    assert rig.run("rtty", hz=7040000, step=11, key=AIR) == 3 and "no step on 40m" in rig.line and rig.opens == 0
    table((7165, 13, 0, 0))                                                          # one that never keyed
    assert M.air_steps("40m") == (13, 14)


def test_an_swr_read_with_too_little_power_does_not_count_at_any_meter_scale(rig):
    """N5: the radio's floor is on the uncorrected watts; the record's are scaled."""
    rig.fwd, rig.scale, rig.swr = 10, 1600, 100
    assert rig.run("rtty", step=10, key=AIR) == 2 and "no SWR was read" in rig.line and rig.keyups == 6


# --- a stop between the two sends, and at the end of a run ------------------------------------------------------
ENDS = [signal.SIGINT, signal.SIGTERM]
TXLOCK = U.ITEM + U.TX_ITEMS["tx_lock"]


def air(r, **kw):
    r.fwd = 10
    return r.run("rtty", step=10, key=AIR, **kw)


def kill(sig): return lambda: os.kill(os.getpid(), sig)


def in_unkey(r, what, keyups=6):
    """what() once, at the first stop frame after that key-up."""
    real, n = r.unkey, []

    def unkey():
        if r.keyups == keyups and not n:
            n.append(r.t)
            what()
        real()
    r.unkey = unkey
    return n


def in_lock(r, what, keyups=6):
    """what() once, as TX lock goes on after that key-up."""
    real, n = r.handle, []

    def handle(m, seq, p):
        if m == T.SET_VALUE and p == struct.pack("<Hi", TXLOCK, 1) and r.keyups == keyups and not n:
            n.append(1)
            what()
        real(m, seq, p)
    r.handle = handle
    return n


def stopped(r, code, keyups=6):
    return (code, r.keyups, r.on, r.items[TXLOCK], left(r)) == (2, keyups, None, 1, True) and "STOPPED" in r.line


@pytest.mark.parametrize("sig", ENDS)
@pytest.mark.parametrize("where", [in_unkey, in_lock])
def test_a_signal_between_the_sends_stops_the_run(rig, where, sig):
    n = where(rig, kill(sig))
    assert stopped(rig, air(rig)) and n and f"signal {int(sig)}" in rig.line, rig.line


def test_two_signals_between_the_sends_stop_the_run(rig):
    n, m = in_unkey(rig, kill(signal.SIGINT)), in_lock(rig, kill(signal.SIGINT))
    assert stopped(rig, air(rig)) and n and m, rig.line


@pytest.mark.parametrize("where", [in_unkey, in_lock])
def test_the_usb_lost_between_the_sends_stops_the_run(rig, where):
    def lost():
        raise OSError("gone")
    n = where(rig, lost)
    assert stopped(rig, air(rig)) and n and "did not go through at once: gone" in rig.line and "left as they are" in rig.line, rig.line


def test_control_refused_once_between_the_sends_stops_the_run(rig):
    real, n = rig.handle, []

    def handle(m, seq, p):
        if m == T.SET_VALUE and p == struct.pack("<Hi", TXLOCK, 1) and rig.keyups == 6 and not n:
            n.append(1)
            return rig.say(T.ERROR, bytes([4, m, seq, 0]), seq)
        real(m, seq, p)
    rig.handle = handle
    assert stopped(rig, air(rig)) and n, rig.line


@pytest.mark.parametrize("late", [False, True])
@pytest.mark.parametrize("field,value,why", [("trip", 5, "tripped, reason 5"), ("swr", 400, "SWR 4.00"), ("pa", 510, "PA 51"), ("mv", 11000, "supply 11")])
def test_a_trip_or_a_limit_after_the_last_look_stops_the_run(rig, field, value, why, late):
    """In the unkey's own reads, or only once TX lock is on."""
    n = (in_lock if late else in_unkey)(rig, lambda: setattr(rig, field, value))
    real = rig.key

    def key(*a):
        if rig.keyups >= 6:
            rig.trip, rig.swr, rig.pa, rig.mv = 0, 110, 300, 12500
        real(*a)
    rig.key = key
    code = air(rig)
    if field == "swr":                                   # the tuner's next try, or NO SEND in an image with no carrier for it
        assert (code, rig.keyups, rig.on, rig.items[TXLOCK], left(rig)) == (1, 6, None, 1, False) and n and "NO SEND" in rig.line and why in rig.line, rig.line
        return
    assert stopped(rig, code) and n and why in rig.line, rig.line


@pytest.mark.parametrize("where", [in_unkey, in_lock])
@pytest.mark.parametrize("what,why", [("signal", "signal 15"), ("usb", "gone"), ("trip", "tripped")])
def test_the_same_after_the_only_send_is_a_stop_and_leaves_the_stop_file(rig, where, what, why):
    def lost():
        raise OSError("gone")
    n = where(rig, {"signal": kill(signal.SIGTERM), "usb": lost, "trip": lambda: setattr(rig, "trip", 5)}[what])
    assert stopped(rig, rig.run("rtty")) and n and why in rig.line, rig.line


def test_a_signal_while_the_settings_go_back_is_a_stop(rig):
    real, n = rig.handle, []

    def handle(m, seq, p):
        if m == T.SET_VALUE and p == struct.pack("<Hi", M.MODE_ITEM, 1) and rig.keyups == 6 and not n:
            n.append(1)
            os.kill(os.getpid(), signal.SIGINT)
        real(m, seq, p)
    rig.handle = handle
    assert stopped(rig, rig.run("rtty")) and n and back(rig) and "signal 2" in rig.line, rig.line


@pytest.mark.parametrize("at", [(M.FT8_STATION, b""), (T.SET_VALUE, struct.pack("<Hi", M.MODE_ITEM, 1)),
                                (T.SET_VALUE, struct.pack("<Hi", U.ITEM + 437, 50)), (T.STATE_SET, None)], ids=["station", "mode", "timer", "step"])
def test_a_link_lost_while_the_settings_go_back_is_a_stop(rig, at):
    """review-mode-send-4, finding 3: the stop file stays, and nothing more is sent to put back."""
    real, n = rig.write, []

    def write(data):
        m, p = data[4], bytes(data[6:-2])
        if n:
            n.append(m)
            raise OSError("gone")
        if rig.keyups == 6 and m == at[0] and (at[1] is None or p == at[1]):
            n.append(m)
            raise OSError("gone")
        real(data)
    rig.write = write
    assert stopped(rig, rig.run("ft8")) and "lost while the settings went back" in rig.line and n[1:] in ([], [T.BYE]), (rig.line, n)
    assert set(rig.fig["not_put_back"]) >= {"hz", "step"}


@pytest.mark.parametrize("by", [0, 1])
def test_a_step_under_the_floor_is_the_step_keyed(rig, by):
    """test.15: by the Low power row. batch-12c: by the step sent, "Power set by" on Watts or on Steps; a stored floor ends with it."""
    new = M.POWER_BY in rig.items
    rig.floor, rig.kept_low, seen = 12, 0, []
    if new:
        rig.items[M.POWER_BY] = by
    real = rig.key

    def key(*a):
        seen.append((rig.step_use(), rig.items[U.ITEM + U.POWER_WATTS]))
        real(*a)
    rig.key = key
    rig.run("rtty", hz=7080000, step=1)
    assert rig.keyups == 6 and seen == [(1, 0)] and rig.items.get(M.POWER_BY, by) == by, rig.line


def test_a_step_still_held_at_the_floor_keys_nothing(rig):
    """Whatever the rows say: STATE's step is the step in use."""
    rig.floor, rig.set_step, rig.kept_low = 12, lambda: None, 0
    if M.POWER_BY not in rig.items:              # test.15: its row says on, and the floor holds all the same
        rig.step_use = lambda: max(rig.step, rig.floor)
    code = rig.run("rtty", hz=7080000, step=1)
    assert code == 3 and "does not read back" in rig.line and rig.keyups == 5 and rig.items[TXLOCK] == 1, rig.line


@pytest.mark.parametrize("lost,why", [((M.POWER_BY, U.ITEM + U.LOW_POWER), "no Low power row"), ((U.ITEM + U.POWER_WATTS, U.ITEM + U.LOW_POWER), "no Low power row")])
def test_rows_it_cannot_explain_key_nothing(rig, lost, why):
    for i in lost:
        rig.items.pop(i, None)
    assert rig.run("rtty") == 3 and why in rig.line and rig.keyups == 5 and not left(rig), rig.line
    assert not frames(rig, T.SET_VALUE) and not frames(rig, T.STATE_SET)


def test_a_power_by_row_out_of_its_range_keys_nothing(rig):
    rig.items.pop(U.ITEM + U.LOW_POWER, None)
    rig.items[M.POWER_BY] = 2
    assert rig.run("rtty") == 3 and "no Low power row" in rig.line and rig.keyups == 5, rig.line


def test_watts_in_use_key_nothing(rig):
    rig.items[U.ITEM + U.POWER_WATTS] = 50
    assert rig.run("rtty") == 3 and "Power in watts is on (5 W)" in rig.line and rig.keyups == 5 and not frames(rig, T.SET_VALUE), rig.line


def test_a_refusal_other_than_no_such_row_is_not_an_older_image(rig):
    real = rig.handle

    def handle(m, seq, p):
        if m == T.SET_GET and p == struct.pack("<H", U.ITEM + U.LOW_POWER):
            return rig.say(T.ERROR, bytes([9, m, seq, 0]), seq)
        real(m, seq, p)
    rig.handle = handle
    assert rig.run("rtty") == 3 and "code 9" in rig.line and rig.keyups == 5, rig.line


@pytest.mark.parametrize("sig", ENDS)
def test_a_signal_whose_exception_was_lost_still_ends_the_run(rig, sig):
    """Python drops what a __del__ raises: the next pass over the limits stops all the same, the second Ctrl-C or the first."""
    def drop(_r):
        for _ in range(2):
            try:
                os.kill(os.getpid(), sig)
            except KeyboardInterrupt:
                pass
    rig.at, rig.no_end = [(1.0, drop)], True
    assert stopped(rig, rig.run("rtty")) and rig.fig["keyed_s"] < 1.3, rig.line


@pytest.mark.parametrize("part", range(8))
def test_no_run_keys_again_after_a_signal_at_any_frame(rig, part):
    """One run for each frame from the first key-up to after the second, a signal at that frame; and a second signal 7 frames on."""
    import shutil
    skip = ("kw", "run", "dir", "station", "dec", "got")
    base = {k: dict(v) if isinstance(v, dict) else v for k, v in rig.__dict__.items() if k not in skip}

    def one(k):
        rig.__dict__.pop("write", None)
        rig.__dict__.update({a: dict(v) if isinstance(v, dict) else v for a, v in base.items()})
        rig.got, rig.dec, rig.rows, rig.at = [], M.rx.Decoder(), set(), []
        rig.t = 1000.0 + 4000 * (k or 0)
        for d in (rig.dir, rig.dir.parent / "keys"):
            shutil.rmtree(d, ignore_errors=True)
        n, hit, seen, real = [0], [], [], rig.write

        def write(data):
            n[0] += 1
            seen.append(rig.keyups)
            if k and n[0] in (k, k + 7):
                hit.append(rig.keyups + (rig.on is None and rig.plan is not None))     # a key-up the radio already has
                os.kill(os.getpid(), signal.SIGINT if n[0] == k else signal.SIGTERM)
            return real(data)
        rig.write = write
        return air(rig), hit, seen
    code, _, seen = one(None)
    assert code == 0 and rig.keyups == 7
    first, second = seen.index(6), seen.index(7)
    near = [*range(first - 12, first + 6), *range(first + 60, first + 260, 2), *range(second - 40, second + 10), *range(len(seen) - 40, len(seen) - 7)]
    ks = sorted({*near, *range(first, len(seen), 97)})
    bad = []
    for k in ks[part::8]:
        code, hit, _ = one(k)
        if not hit or rig.keyups > hit[0] or not stopped(rig, code, rig.keyups):
            bad.append((k - first, code, rig.keyups - 5, hit, rig.on, rig.items[TXLOCK], rig.line.strip()[:120]))
    assert not bad, (len(bad), len(ks[part::8]), bad[:6])


def test_no_file_is_opened_while_keyed(rig, monkeypatch):
    monkeypatch.delitem(sys.modules, "steplimit", raising=False)
    opened, live = [], [True]

    def hook(ev, args):
        if live[0] and ev == "open" and (rig.on is not None or rig.plan is not None):
            opened.append(str(args[0]))
    sys.addaudithook(hook)
    code = rig.run("rtty")
    live[0] = False
    assert code == 0 and not opened, opened


# --- on an antenna: each mode's own drive, the tuner's carrier, Hell ----------------------------------------------
O = M.O
LSB_HZ, HELL_DIAL = 7074000, 7084000


def dial(mode): return HELL_DIAL if mode == "hell" else LSB_HZ


WATTS = pytest.mark.parametrize("rig", ["batch-12c"], indirect=True)      # the image with the carrier: test.15 has none


@WATTS
@pytest.mark.parametrize("band,mode,low,top", [
    ("40m", "cw", 11, 12), ("20m", "cw", 11, 12), ("40m", "ft8", 11, 12), ("20m", "ft8", 11, 11), ("40m", "ft4", 11, 12), ("20m", "js8", 11, 11),
    ("40m", "hell", 11, 12), ("20m", "hell", 11, 11), ("40m", "rtty", 10, 11), ("20m", "rtty", 10, 10), ("40m", "psk31", 9, 10), ("20m", "psk31", 9, 10)])
def test_the_steps_go_by_the_modes_own_drive(rig, band, mode, low, top):
    """5 W on the owner's meter, for what this mode sends: CW at step 12 is 4.0 and 4.9 W, as firmware/tuner/tuner.c has it."""
    lv, row = M.MODES[mode].level, U.step_limit().OWNER_W[band.replace("m", " m")]
    assert M.air_steps(band, lv) == (low, top)
    assert M.own_w(row, M.fm_step(top, lv)) <= 5 < M.own_w(row, M.fm_step(top + 1, lv)) and M.own_w(row, M.fm_step(low, lv)) <= 4
    if mode == "cw":
        assert round(M.own_w(row, M.fm_step(12, lv)), 1) == {"40m": 4.0, "20m": 4.9}[band]
    hz = {"40m": LSB_HZ, "20m": 14080000}[band]
    assert rig.run(mode, hz=hz, step=top + 1, key=AIR) == 3 and "highest step" in rig.line and rig.opens == 0


@WATTS
@pytest.mark.parametrize("fwd,code,why", [(42, 0, "SENT"), (81, 2, "8.10 W shown, over 8 W on an antenna")])
def test_the_power_limit_is_for_the_modes_own_drive(rig, fwd, code, why):
    """RTTY at step 11 on 40 m is 4.2 W; FM's limit there is 3.4 W."""
    tuner(rig, [])
    rig.at_key = {7: lambda: (setattr(rig, "fwd", fwd), setattr(rig, "raw", 300))}
    assert rig.run("rtty", hz=LSB_HZ, step=11, key=AIR) == code and why in rig.line, rig.line


@WATTS
def test_cw_at_its_highest_step_is_not_over_its_limit(rig):
    tuner(rig, [])
    rig.at_key = {7: lambda: (setattr(rig, "fwd", 52), setattr(rig, "raw", 300))}        # FM's limit at step 12 on 20 m is 5.0 W
    assert rig.run("cw", step=12, key=AIR) == 0, rig.line


def tuner(r, after, first=1.1, hold=0, own=1, trips=(), end=None, raw=330, seven=False):
    """The image with the carrier (8e7682f23), and an outside tuner: `after` holds the SWR x 100 each carrier leaves. trips: which carriers the
    radio's trip ends after 1.2 s, as on 20 m on 25 Dec: the record's reason, PTT_STATE 0, 1, 33 and TUNER_STATE 7. end: an end of its own.
    seven: the image after it (75d157ec7), whose carrier is 7 W and leaves STATE's power as set."""
    r.words = HELP_7 if seven else HELP_5
    r.power = []
    r.items |= {O.ROWS["hold_tune"]: hold, O.ROWS["own_tuner"]: own}
    r.caps2, r.fwd, r.swr = O.CAP2_TUNE | M.CAPS2["hell"], 10, int(round(first * 100))
    M.POLL_S = 0.15                                      # the made-up radio's time, not the real one's
    r.ups, r.at_key, r.carriers, r.t_state, r.no_tune = [], {}, 0, (0, 0), None
    after, handle, tick, unkey, key, finish = list(after), r.handle, r.tick, r.unkey, r.key, r.finish
    kept = []

    def said(seq=None): r.say(O.TUNER_STATE, struct.pack("<BBHHB", r.t_state[0], 3, r.swr, 4, r.t_state[1]), seq)

    def over(e, trip=0):
        if r.plan and r.plan[0] == "tune":
            r.off_ms = int((r.t - r.on) * 1000) if r.on else 0
            r.on = r.plan = None
            r.step, r.fwd, r.raw, r.mode_now = kept.pop(), 10, None, 1
            r.swr = after.pop(0) if after else r.swr
            r.trip, r.t_state = trip, (0, e)
            said()

    def new_handle(m, seq, p):
        if m == O.TUNER_CTL and p == b"\1":
            if r.no_tune or r.items[TXLOCK]:
                return r.say(T.ERROR, bytes([9, m, seq, r.no_tune or 2]), seq)
            assert (r.items[O.ROWS["hold_tune"]], r.items[O.ROWS["own_tuner"]], r.items[M.MODE_ITEM]) == (1, 0, 4) and r.plan is None
            r.carriers += 1
            kept.append(r.step)
            assert r.items[M.WATTS] == (100 if seven else 0)
            r.trip, r.step, r.fwd, r.raw, r.mode_now, r.t_state = 0, r.step if seven else min(r.step, 12), 66 if seven else 46, raw, 2, (2, 0)
            r.swr = 1026
            real_key("tune", (0.4, 3.0))
            if r.carriers in trips:
                r.at.append((1.2, lambda _r: (over(7, trip=1), r.say(T.PTT_STATE, b"\0\1\x21"))))
            elif end:
                r.at.append((1.2, lambda _r: over(end[0], trip=end[1])))
            return said(seq)
        if m == O.TUNER_CTL:
            over(8)
            return said(seq)
        return handle(m, seq, p)
    real_key = key

    def new_key(*a):
        r.trip = 0
        real_key(*a)

    def new_tick():
        was = r.on
        tick()
        if was is None and r.on is not None:
            kind = r.plan[0]
            r.ups.append((kind, r.step, r.t, r.items[M.MODE_ITEM]))
            r.power.append((kind, r.items[M.WATTS]))
            r.at_key.pop(r.keyups, lambda: None)()

    def new_unkey():
        over(8)
        unkey()

    def new_finish():
        over(0) if r.plan[0] == "tune" else finish()
    r.handle, r.tick, r.unkey, r.key, r.finish = new_handle, new_tick, new_unkey, new_key, new_finish


def rows(r): return r.items[O.ROWS["hold_tune"]], r.items[O.ROWS["own_tuner"]]


def kinds(r): return [(k, s) for k, s, _, _ in r.ups]


@WATTS
def test_no_carrier_where_the_first_test_send_is_under_2(rig):
    tuner(rig, [], first=1.99)
    assert rig.run("ft8", hz=LSB_HZ, step=12, key=AIR) == 0, rig.line
    assert kinds(rig) == [("ft8", 11), ("ft8", 12)] and rows(rig) == (0, 1) and back(rig)
    sets = [struct.unpack_from("<H", p)[0] for _, m, p in rig.got if m == T.SET_VALUE]
    assert not set(sets) & set(O.ROWS.values()) and not (rig.dir.parent / "keys" / M.TRIES_FILE).exists()


@WATTS
@pytest.mark.parametrize("mode,hz,step", [*((m, dial(m), 11) for m in ("ft8", "ft4", "js8", "hell", "cw", "rtty")), ("ft8", 14080000, 11), ("rtty", 14080000, 10)])
def test_a_carrier_then_the_test_then_the_send(rig, mode, hz, step):
    tuner(rig, [120], first=2.0)
    assert rig.run(mode, hz=hz, step=step, key=AIR) == 0, rig.line
    kind = mode if mode in ("ft8", "js8") else "ft8" if mode == "ft4" else "text"
    low = M.air_steps(M.band_of(hz), M.MODES[mode].level)[0]
    assert kinds(rig) == [(kind, low), ("tune", 12), (kind, low), (kind, step)]
    assert [row for _, _, _, row in rig.ups] == [M.MODES[mode].row, 4, M.MODES[mode].row, M.MODES[mode].row]
    assert all(b[2] - a[2] >= 30 for a, b in zip(rig.ups, rig.ups[1:])) and rows(rig) == (0, 1) and back(rig) and not left(rig)
    assert len(rig.fig["tune"]) == 1 and rig.fig["tune"][0]["ended"] == "its 3 s" and rig.fig["first"]["swr"] == 1.2
    if M.MODES[mode].slot:                               # item 6: the made-up radio keys 2.5 s after the message, as the slot begins
        for k, _, t, _ in rig.ups:
            off = (1.8e9 + t) % M.MODES[mode].slot
            assert k == "tune" or min(off, M.MODES[mode].slot - off) < 0.8, (k, off)
        assert abs(rig.fig["slot_s"]) < 0.8


@WATTS
@pytest.mark.parametrize("own,hold", [(1, 0), (0, 1), (0, 0), (1, 1)])
def test_three_carriers_at_most_then_no_send_and_all_back(rig, own, hold):
    tuner(rig, [900, 500, 200, 110], first=9, own=own, hold=hold)
    assert rig.run("ft8", hz=LSB_HZ, step=12, key=AIR) == 1 and rig.line.splitlines()[-1].startswith("NO SEND ft8"), rig.line
    assert kinds(rig) == [("ft8", 11)] + [("tune", 12), ("ft8", 11)] * 3 and "3 carriers" in rig.line and "SWR 2.00" in rig.line
    assert rows(rig) == (hold, own) and back(rig) and not left(rig) and rig.fig["not_put_back"] == []
    rig.t += 600
    rig.ups.clear()
    assert rig.run("ft8", hz=LSB_HZ, step=12, key=AIR) == 1 and "in the last hour" in rig.line and kinds(rig) == [("ft8", 11)]     # the band's hour
    rig.ups.clear()
    assert rig.run("ft8", step=11, key=AIR) == 0 and [k for k, _ in kinds(rig)] == ["ft8", "tune", "ft8", "ft8"], rig.line          # another band's own
    rig.t += 3600
    rig.ups.clear()
    rig.swr = 900
    assert rig.run("ft8", hz=LSB_HZ, step=12, key=AIR) == 1 and [k for k, _ in kinds(rig)].count("tune") == 3


@WATTS
def test_the_hours_count_spans_runs_and_a_file_it_cant_read_has_none_left(rig):
    f = rig.dir.parent / "keys" / M.TRIES_FILE
    f.parent.mkdir(exist_ok=True)
    now = rig.wall()
    f.write_text(f"40m\t{now - 3000:.0f}\n40m\t{now + 9000:.0f}\town-tx\n20m\t{now:.0f}\tbeacon\n40m\t{now - 4000:.0f}\tmode_send\n")
    assert O.tries(f, "40m", now) == [now - 3000, now + 9000] and O.tries(f, "20m", now) == [now] and O.tries(str(f) + "x", "40m", now) == []
    tuner(rig, [900, 900, 900], first=9)
    assert rig.run("ft8", hz=LSB_HZ, step=12, key=AIR) == 1 and [k for k, _ in kinds(rig)].count("tune") == 1, rig.line
    for bad in ("40m", "40m\tx\n", "40m\t1\t2\n", "40m\t1\ta\tb\n", "\n"):
        f.write_text(bad)
        rig.t += 100
        rig.ups.clear()
        assert rig.run("ft8", hz=LSB_HZ, step=12, key=AIR) == 1 and "can't be read" in rig.line and kinds(rig) == [("ft8", 11)], rig.line


@WATTS
def test_the_carrier_is_counted_before_it_is_keyed(rig):
    tuner(rig, [110], first=9)
    f, seen = rig.dir.parent / "keys" / M.TRIES_FILE, []
    rig.at_key[7] = lambda: seen.append((rig.ups[-1][0], f.read_text()))
    assert rig.run("ft8", hz=LSB_HZ, step=12, key=AIR) == 0 and seen[0][0] == "tune" and seen[0][1] == f"40m\t{float(seen[0][1].split()[1]):.0f}\tmode_send\n", rig.line


@WATTS
def test_the_radios_trip_in_the_carrier_is_a_try_that_failed(rig):
    """20 m on 25 Dec: SWR 12.4, the carrier ended after 1.2 s with PTT_STATE 0, 1, 33."""
    tuner(rig, [800, 110], first=9, trips=(1,))
    assert rig.run("ft8", step=11, key=AIR) == 0, rig.line
    assert [k for k, _ in kinds(rig)] == ["ft8", "tune", "ft8", "tune", "ft8", "ft8"] and back(rig) and rows(rig) == (0, 1)
    a, b = rig.fig["tune"]
    assert a["ended"] == "the SWR trip, over 10" and a["seconds"] < 1.5 and b["ended"] == "its 3 s"


@WATTS
def test_three_trips_in_three_carriers_is_no_send(rig):
    tuner(rig, [900, 900, 900], first=9, trips=(1, 2, 3))
    assert rig.run("ft8", step=11, key=AIR) == 1 and [k for k, _ in kinds(rig)].count("tune") == 3 and not left(rig), rig.line


@WATTS
@pytest.mark.parametrize("end,why", [((7, 3), "reason 3"), ((7, 0), "ended the carrier: a protection"), ((9, 0), "a PTT or a key"), ((8, 0), "a stop, a dial move")])
def test_any_other_end_of_the_carrier_is_a_stop_for_good(rig, end, why):
    tuner(rig, [110], first=9, end=end)
    assert rig.run("ft8", hz=LSB_HZ, step=12, key=AIR) == 2 and why in rig.line and left(rig) and rig.items[TXLOCK] == 1, rig.line
    assert [k for k, _ in kinds(rig)] == ["ft8", "tune"]
    if end[0] in (8, 9):
        assert "Hold TUNE, the radio's own tuner" in rig.line and rows(rig) == (1, 0)      # a hand: nothing more is sent
    else:
        assert back(rig) and rows(rig) == (0, 1)


@WATTS
@pytest.mark.parametrize("mode", ["ft8", "rtty", "js8"])
def test_the_radios_trip_in_the_test_send_is_a_try_too(rig, mode):
    tuner(rig, [110], first=1.5)

    def trip(_r):
        rig.on = rig.plan = None
        rig.trip = 1
        rig.say(T.PTT_STATE, b"\0\1\x21")
        if mode != "rtty":
            rig.say(*((M.FT8_TX, struct.pack("<BBBBHH", 0, 9, 3, 0, 1500, 0)) if mode == "ft8" else (M.JS8_TX, struct.pack("<BBBBBHH", 0, 1, 1, 3, 0, 1500, 0))))
    rig.at.append((0.8, trip))
    assert rig.run(mode, hz=LSB_HZ, step=11, key=AIR) == 0, rig.line
    assert [k for k, _ in kinds(rig)][1] == "tune" and len(rig.ups) == 4


@WATTS
def test_a_send_ended_by_the_radio_with_no_trip_stops_for_good(rig):
    tuner(rig, [110], first=1.5)
    rig.at.append((1.2, lambda _r: (rig.finish(), rig.say(M.FT8_TX, struct.pack("<BBBBHH", 0, 9, 3, 0, 1500, 0)))))
    assert rig.run("ft8", hz=LSB_HZ, step=12, key=AIR) == 2 and "reason 3" in rig.line and left(rig) and len(rig.ups) == 1, rig.line


@WATTS
def test_a_high_swr_in_the_whole_send_still_stops_for_good(rig):
    tuner(rig, [110], first=1.1)
    rig.at_key[7] = lambda: setattr(rig, "swr", 310)
    assert rig.run("ft8", hz=LSB_HZ, step=12, key=AIR) == 2 and "SWR 3.10" in rig.line and left(rig) and len(rig.ups) == 2


@WATTS
@pytest.mark.parametrize("what", ["caps", "rows", "band", "refused"])
def test_no_carrier_where_the_image_the_band_or_the_radio_has_none(rig, what):
    tuner(rig, [110], first=9)
    if what == "caps":
        rig.caps2 = 0
    elif what == "rows":
        del rig.items[O.ROWS["hold_tune"]]
    elif what == "refused":
        rig.no_tune = 133
    if what == "band":                                   # the owner's yes is for 40 and 20 m
        for mode, step in (("cw", 10), ("ft8", 10), ("rtty", 9)):
            assert rig.run(mode, hz=18100000, step=step, key=AIR) == 3 and "only on 40m and 20m" in rig.line and rig.opens == 0, rig.line
        return
    assert rig.run("ft8", hz=LSB_HZ, step=12, key=AIR) == 1 and "NO SEND" in rig.line and not left(rig) and back(rig) and len(rig.ups) == 1, rig.line
    assert ("Watt protection" if what == "refused" else "no carrier") in rig.line and rig.items[O.ROWS["own_tuner"]] == 1


@WATTS
def test_a_bench_send_never_has_a_carrier(rig):
    tuner(rig, [110], first=9)
    assert rig.run("ft8", hz=LSB_HZ, step=12) == 2 and "SWR 9.00" in rig.line and len(rig.ups) == 1


@WATTS
@pytest.mark.parametrize("raw,why", [(330, None), (560, "more power than 8 W")])
def test_the_carrier_has_a_limit_of_its_own(rig, raw, why):
    """8 W: 0.50 uncorrected on 40 m."""
    tuner(rig, [110], first=9, raw=raw)
    code = rig.run("ft8", hz=LSB_HZ, step=12, key=AIR)
    assert (code == 0) if why is None else (code == 2 and why in rig.line and len(rig.ups) == 2), rig.line


@WATTS
def test_a_carrier_that_runs_on_is_stopped(rig):
    tuner(rig, [110], first=9)
    rig.at_key[7] = lambda: setattr(rig, "no_end", True)
    assert rig.run("ft8", hz=LSB_HZ, step=12, key=AIR) == 2 and "keyed longer" in rig.line and left(rig), rig.line
    assert [p for _, m, p in rig.got if m == O.TUNER_CTL and p == b"\1"] == [b"\1"] and rig.on is None


@WATTS
def test_a_hand_in_the_carrier_stops_the_run(rig):
    tuner(rig, [110], first=9)
    rig.at_key[7] = lambda: rig.at.append((1.0, lambda _r: setattr(rig, "hz", 7075000)))
    assert rig.run("ft8", hz=LSB_HZ, step=12, key=AIR) == 2 and "changed at the radio" in rig.line and "Hold TUNE" in rig.line and rig.on is None


@WATTS
def test_a_signal_in_the_carrier_stops_the_run(rig):
    tuner(rig, [110], first=9)
    rig.at_key[7] = lambda: rig.at.append((1.0, lambda _r: os.kill(os.getpid(), signal.SIGTERM)))
    assert rig.run("ft8", hz=LSB_HZ, step=12, key=AIR) == 2 and "the run was ended" in rig.line and rig.on is None and left(rig) and rows(rig) == (0, 1), rig.line


@WATTS
def test_a_step_over_the_one_set_in_the_carrier_is_a_hand(rig):
    tuner(rig, [110], first=9)
    rig.at_key[7] = lambda: setattr(rig, "step", 13)
    assert rig.run("ft8", hz=LSB_HZ, step=12, key=AIR) == 2 and "changed at the radio: power_step" in rig.line, rig.line


def test_the_gate_lets_a_carrier_out_once_and_only_when_granted():
    start, stop = U.frame(*[O.TUNER_CTL, 1, b"\1"]), U.frame(*[O.TUNER_CTL, 1, b"\0"])
    assert M.send_guard(stop, set()) == O.TUNER_CTL and O.STOP in M.STOPS and (U.TEXT_SEND, bytes([5, U.TS_CLEAR])) in M.STOPS
    with pytest.raises(Exception):
        M.send_guard(start, set())
    granted = {O.START}
    assert M.send_guard(start, granted) == O.TUNER_CTL and not granted
    for v, ok in ((0, True), (1, True), (2, False)):
        f = U.frame(T.SET_VALUE, 1, struct.pack("<Hi", O.ROWS["hold_tune"], v))
        if ok:
            assert M.send_guard(f, set()) == T.SET_VALUE
        else:
            with pytest.raises(Exception):
                M.send_guard(f, set())


@WATTS
def test_a_row_that_follows_the_mode_seconds_later_is_not_a_hand(rig):
    """The radio pushes a changed row up to 2.5 s late: the TX audio source follows the mode (beacon.py's runs on 25 Dec)."""
    tuner(rig, [110], first=9)
    handle, due = rig.handle, []

    def follows(m, seq, p):
        if m == T.SET_VALUE and struct.unpack_from("<H", p)[0] == M.MODE_ITEM:
            due.append(rig.t + 2.5)
        handle(m, seq, p)
    tick = rig.tick

    def late():
        tick()
        while due and rig.t >= due[0]:
            due.pop(0)
            rig.say(T.SETTING, struct.pack("<HBiii", U.ITEM + 700, 3, 1, 0, 9))
    rig.handle, rig.tick = follows, late
    assert rig.run("ft8", hz=LSB_HZ, step=12, key=AIR) == 0 and len(rig.ups) == 4, rig.line


@WATTS
def test_hell_goes_out_as_text_target_5_and_says_where_its_tone_is(rig):
    tuner(rig, [], first=1.2)
    assert rig.run("hell", hz=HELL_DIAL, step=12, key=AIR) == 0, rig.line
    sent = [p for _, m, p in rig.got if m == U.TEXT_SEND and len(p) > 2]
    assert len(sent) == 2 and all(p[0] == 5 and p[2:].decode() == f"TEST TEST DE {CALL} {CALL}" for p in sent) and rig.ups[0][3] == 16
    assert rig.fig["signal_hz"] == HELL_DIAL + 1000 and f"{HELL_DIAL + 1000} Hz" in rig.line
    rig.t += 100
    rig.mode_now = 0                                     # LSB
    assert rig.run("hell", hz=HELL_DIAL, step=12, key=AIR) == 0 and rig.fig["signal_hz"] == HELL_DIAL - 2000, rig.line
    rig.t += 100
    rig.mode_now, n = 4, rig.keyups
    assert rig.run("hell", hz=HELL_DIAL, step=12, key=AIR) == 3 and "not on USB or LSB" in rig.line and rig.keyups == n


@WATTS
def test_hell_is_never_sent_where_the_image_cant(rig):
    tuner(rig, [])
    for caps2 in (0, O.CAP2_TUNE):
        rig.caps2 = caps2
        assert rig.run("hell", hz=HELL_DIAL, step=12, key=AIR) == 3 and "can't send hell" in rig.line and rig.keyups == 5
        assert not [1 for _, m, _ in rig.got if m in (T.SET_VALUE, T.STATE_SET, U.TEXT_SEND)]


@WATTS
def test_hells_text_is_140_characters_with_the_call_sign(rig):
    tail = len(f" DE {CALL} {CALL}")
    tuner(rig, [])
    assert rig.run("hell", "--text", "A" * (140 - tail), hz=LSB_HZ, step=12, key=()) == 0 and "at most 59.8 s" in rig.line, rig.line
    assert rig.run("hell", "--text", "A" * (141 - tail), hz=LSB_HZ, step=12, key=()) == 3 and "140 characters" in rig.line
    assert rig.run("hell", "--text", "A" * 141, hz=LSB_HZ, step=12, key=(), station=False) == 3 and "up to 140" in rig.line
    assert rig.run("rtty", "--text", "A" * 61, hz=LSB_HZ, step=11, key=()) == 3 and "up to 60" in rig.line
    assert round(M.text_secs("hell", "A" * 140), 1) == 58.8 and M.MODES["hell"].max_s < M.TIMER_S


@WATTS
@pytest.mark.parametrize("key,step", [(("--key", "--bench"), 15), (AIR, 12)])
def test_a_hell_send_with_no_power_read_stops(rig, key, step):
    """The radio's own no-power trip doesn't watch Hell."""
    tuner(rig, [])
    rig.at_key[7 if key == AIR else 6] = lambda: rig.at.append((1.5, lambda _r: setattr(rig, "fwd", 0)))
    assert rig.run("hell", hz=HELL_DIAL, step=step, key=key) == 2 and "no forward power was read for 5 s" in rig.line and left(rig), rig.line
    assert 6.0 < rig.fig["keyed_s"] < 7.5


@WATTS
def test_the_pa_is_read_through_a_long_send(rig):
    tuner(rig, [])
    key = rig.key
    rig.key = lambda kind, secs: key(kind, 55.0 if kind == "text" else secs)
    rig.at_key[7] = lambda: rig.at.append((50.0, lambda _r: setattr(rig, "pa", 500)))
    assert rig.run("hell", hz=HELL_DIAL, step=12, key=AIR) == 2 and "PA 50.0 C" in rig.line and 50 < rig.fig["keyed_s"] < 51, rig.line


def swr_from(r, *steps):
    """In the whole send: (s after its key-up, SWR x 100) one after the other."""
    r.at_key[7] = lambda: r.at.extend((s, lambda _r, v=v: setattr(r, "swr", v)) for s, v in steps)


@WATTS
@pytest.mark.parametrize("mode,step,watts,swrs,most", [
    ("ft8", 12, 45, [(1.5, 200)], None), ("ft8", 12, 45, [(1.5, 201)], 2.0), ("ft8", 12, 45, [(1.5, 290), (1.65, 110), (3.0, 290), (3.15, 110)], None),
    ("ft8", 12, 10, [(1.5, 230)], 2.0),                                  # its step is 4.6 W, whatever is shown
    ("cw", 11, 26, [(1.5, 200)], None), ("cw", 11, 26, [(1.5, 201)], 2.0), ("cw", 11, 31, [(1.5, 230)], 2.0)])     # its step is 2.7 W
def test_a_send_with_a_high_swr_ends_on_three_readings(rig, mode, step, watts, swrs, most):
    """No long key-up over SWR 2, at any power."""
    tuner(rig, [])
    swr_from(rig, *swrs)
    rig.at.append((0.0, lambda _r: None))
    first = rig.at_key[7]
    rig.at_key[7] = lambda: (first(), setattr(rig, "fwd", watts), setattr(rig, "raw", 300))
    code = rig.run(mode, hz=LSB_HZ, step=step, key=AIR)
    if most is None:
        assert code == 0, rig.line
    else:
        assert code == 2 and f"over {most} on 3 readings in a row" in rig.line and 1.6 < rig.fig["keyed_s"] < 2.6 and left(rig), rig.line


@WATTS
def test_an_swr_over_2_from_the_start_of_a_send_is_cut_within_3_s(rig):
    tuner(rig, [])
    swr_from(rig, (0.0, 240))
    assert rig.run("ft8", hz=LSB_HZ, step=12, key=AIR) == 2 and "in a row" in rig.line and rig.fig["keyed_s"] < 3, rig.line


@WATTS
def test_the_rise_and_the_records_highest_swr_do_not_count(rig):
    """docs/reports/reflected-offset.md: into a perfect match the record's highest is 1.7 to 2.5, from the rise."""
    tuner(rig, [])
    rig.rec_swr = 290
    rig.at_key[6] = lambda: (setattr(rig, "swr", 290), rig.at.append((0.35, lambda _r: setattr(rig, "swr", 130))))
    assert rig.run("ft8", hz=LSB_HZ, step=12, key=AIR) == 0 and len(rig.ups) == 2, rig.line
    assert rig.fig["first"]["swr"] == 1.3 and rig.fig["swr_record"] == 2.9


@WATTS
def test_no_swr_reading_that_counts_for_5_s_stops_a_send(rig):
    tuner(rig, [])
    rig.at_key[7] = lambda: rig.at.append((2.0, lambda _r: setattr(rig, "fwd", 6)))      # 0.6 W shown: the radio repeats its last SWR
    assert rig.run("ft8", hz=LSB_HZ, step=12, key=AIR) == 2 and "no SWR was read" in rig.line and 6.5 < rig.fig["keyed_s"] < 8, rig.line


@WATTS
@pytest.mark.parametrize("late", [False, True])
def test_an_swr_over_3_after_the_last_look_at_the_test_is_a_try(rig, late):
    tuner(rig, [110], first=1.5)
    n = (in_lock if late else in_unkey)(rig, lambda: setattr(rig, "swr", 400))
    assert rig.run("ft8", hz=LSB_HZ, step=12, key=AIR) == 0 and n and [k for k, _ in kinds(rig)] == ["ft8", "tune", "ft8", "ft8"], rig.line


# --- the review of 25 Dec, and the 7 W carrier -----------------------------------------------------------------
def record_only(r, **kw):
    """The radio's record alone, once a trip is in it, holds these."""
    real = r.handle

    def handle(m, seq, p):
        was = {k: getattr(r, k) for k in kw}
        if m == U.DIAG_GET and r.trip:
            setat(**kw)(r)
        real(m, seq, p)
        setat(**was)(r)
    r.handle = handle


@WATTS
@pytest.mark.parametrize("kw,why", [({"mv": 11000}, "supply 11"), ({"pa": 560}, "PA 56"), ({"raw": 900}, "more power"), ({}, "")], ids=["supply", "pa", "power", "plain"])
@pytest.mark.parametrize("where", ["carrier", "test"])
def test_a_trip_hides_no_other_limit_of_its_record(rig, kw, why, where):
    tuner(rig, [110], first=9 if where == "carrier" else 1.5, trips=(1,) if where == "carrier" else ())
    if where == "test":
        rig.at.append((0.8, lambda r: (setat(on=None, plan=None, trip=1)(r), r.say(T.PTT_STATE, b"\0\1\x21"))))
    if kw:
        record_only(rig, **kw)
    assert rig.run("ft8", hz=LSB_HZ, step=12, key=AIR) == (2 if kw else 0) and why in rig.line and left(rig) == bool(kw), rig.line


@WATTS
def test_on_an_antenna_no_message_asks_for_an_answer(rig):
    """FT8 and FT4: DE, the call sign and the grid; JS8: a heartbeat. At the bench a CQ, as before."""
    tuner(rig, [])
    for mode, mtype, air_p, bench_p in (("ft8", M.FT8_SEND, b"DE ", b"CQ "), ("ft4", M.FT8_SEND, b"DE ", b"CQ "), ("js8", M.JS8_SEND, b"\x02\xdc\x05", b"\x03\xdc\x05")):
        for key, want, n in ((AIR, air_p, 2), (("--key", "--bench"), bench_p, 1)):
            rig.got.clear()
            assert rig.run(mode, hz=LSB_HZ, step=11, key=key) == 0, rig.line
            sent = [p for p in frames(rig, mtype) if p[0]]
            assert len(sent) == n and all(p == want if mode == "js8" else p[4:] == want + f"{CALL} {GRID}".encode() for p in sent)
            rig.t += 100


@WATTS
@pytest.mark.parametrize("key", [AIR, ("--key", "--bench")])
def test_ft8_ft4_and_js8_never_go_out_on_lsb(rig, key):
    tuner(rig, [])
    rig.mode_now = 0
    for mode in ("ft8", "ft4", "js8"):
        assert rig.run(mode, hz=LSB_HZ, step=11, key=key) == 3 and "on LSB" in rig.line and rig.keyups == 5 and back(rig), rig.line
    assert rig.run("rtty", hz=LSB_HZ, step=11, key=key) == 0, rig.line


@WATTS
def test_a_side_changed_after_the_test_is_looked_at_again(rig):
    tuner(rig, [], first=1.2)
    handle = rig.handle

    def on_lsb(m, seq, p):
        if m == T.STATE_SET and len(rig.ups) == 1:
            rig.mode_now = 0
        handle(m, seq, p)
    rig.handle = on_lsb
    assert rig.run("ft8", hz=LSB_HZ, step=12, key=AIR) == 2 and "on LSB" in rig.line and len(rig.ups) == 1, rig.line


@WATTS
@pytest.mark.parametrize("hz,side,ok", [(7077000, 1, False), (7077000, 0, False), (7083250, 0, True), (7083249, 0, False), (7084000, 1, True), (7084000, 0, True),
                                        (7072750, 1, True), (7072751, 1, False), (7047000, 1, False), (14080000, 1, False), (14066000, 1, True)])
def test_hell_keeps_clear_of_ft8_ft4_and_js8(rig, hz, side, ok):
    tuner(rig, [])
    rig.mode_now = side
    assert rig.run("hell", hz=hz, step=11, key=AIR) == (0 if ok else 3) and (ok or "among FT8" in rig.line) and rig.keyups == (7 if ok else 5), rig.line
    if not ok:
        assert rig.run("hell", hz=hz, step=11) == 0, rig.line              # into a load anywhere


@WATTS
@pytest.mark.parametrize("raw,good", [(139, False), (140, True)])
@pytest.mark.parametrize("swr", [100, 250])
def test_a_test_whose_record_holds_too_little_power_says_nothing(rig, raw, good, swr):
    """0.09 W uncorrected: the radio repeats its last SWR or sends 1.0. A trip is a trip at any power (above)."""
    tuner(rig, [110], first=swr / 100)
    rig.raw = raw
    code = rig.run("ft8", hz=LSB_HZ, step=12, key=AIR)
    if good:
        assert code == 0 and [k for k, _ in kinds(rig)].count("tune") == (swr > 200), rig.line
    else:
        assert code == 2 and "no true SWR" in rig.line and "0.14 W" in rig.line and len(rig.ups) == 1 and left(rig), rig.line


@WATTS
def test_what_was_found_is_on_the_disk_before_anything_is_set(rig, monkeypatch):
    tuner(rig, [110], first=9)
    handle, seen = rig.handle, []

    def look(m, seq, p):
        if m in (T.SET_VALUE, T.STATE_SET, M.FT8_STATION) and not seen:
            seen.extend(json.loads(f.read_text()) for f in rig.dir.glob("*.found.json"))
            assert seen
        handle(m, seq, p)
    rig.handle = look
    assert rig.run("ft8", hz=LSB_HZ, step=12, key=AIR) == 0, rig.line
    assert seen[0]["settings"] == {"mode": 1, "tx_timer": 50, "tx_lock": 1, "hold_tune": 0, "own_tuner": 1, "hz": 7100000, "step": 20, "side": 1}
    text = "".join(f.read_text() for f in rig.dir.glob("*.found.json"))
    assert CALL not in text and GRID not in text and seen[0]["power rows"] == {f"0x{M.WATTS:04X}": 0, f"0x{M.POWER_BY:04X}": 0}
    real = M.write_whole

    def full(path, text):
        if path.endswith(".found.json"):
            raise OSError("full")
        real(path, text)
    monkeypatch.setattr(M, "write_whole", full)
    rig.t += 100
    n = len(rig.got)
    assert rig.run("ft8", hz=LSB_HZ, step=12, key=AIR) == 3 and "could not be written down" in rig.line
    assert not [1 for _, m, _ in rig.got[n:] if m in (T.SET_VALUE, T.STATE_SET, M.FT8_STATION)]


def sets(r): return [p for _, m, p in r.got if m == T.STATE_SET]


@WATTS
@pytest.mark.parametrize("hz,raw", [(LSB_HZ, 445), (14080000, 440)])
def test_the_7_w_carrier_has_10_w_set_and_nothing_else_has(rig, hz, raw):
    tuner(rig, [900, 110], first=9, raw=raw, seven=True)
    assert rig.run("ft8", hz=hz, step=11, key=AIR) == 0, rig.line
    assert rig.power == [("ft8", 0), ("tune", 100), ("ft8", 0), ("tune", 100), ("ft8", 0), ("ft8", 0)]
    assert [s for k, s in kinds(rig) if k == "ft8"] == [11] * 4 and rig.items[M.WATTS] == 0 and back(rig) and rows(rig) == (0, 1) and not left(rig)
    assert [t["set"] for t in rig.fig["tune"]] == ["10 W"] * 2 and rig.fig["tune"][0]["watts"] == 6.6 and "set at 10 W" in rig.line
    assert all(p[1:] == struct.pack("<IH", hz, 100) for p in sets(rig) if p[0] & 0x10)


@WATTS
@pytest.mark.parametrize("words", [HELP_5, HELP_7.replace(b", never over the power set", b""), HELP_7.replace(b"7 W", b"8 W"), b"", None])
def test_any_other_words_are_the_older_carrier(rig, words):
    """By what the radio says of its Hold TUNE row, never by a build's name: step 12 is safe with both."""
    tuner(rig, [110], first=9)
    rig.words = words
    if words is None:
        handle = rig.handle
        rig.handle = lambda m, seq, p: rig.say(T.ERROR, bytes([3, m, seq, 0]), seq) if m == U.SET_DESC else handle(m, seq, p)
    assert rig.run("ft8", hz=LSB_HZ, step=12, key=AIR) == 0 and kinds(rig)[1] == ("tune", 12), rig.line
    assert not [p for p in sets(rig) if p[0] & 0x10] and rig.fig["tune"][0]["set"] == "step 12"


@WATTS
def test_the_words_not_read_key_nothing(rig):
    tuner(rig, [110], first=9)
    handle = rig.handle
    rig.handle = lambda m, seq, p: rig.say(T.ERROR, bytes([7, m, seq, 0]), seq) if m == U.SET_DESC else handle(m, seq, p)
    assert rig.run("ft8", hz=LSB_HZ, step=12, key=AIR) == 3 and rig.keyups == 5, rig.line


@WATTS
def test_no_test_send_while_the_carriers_power_is_still_set(rig):
    """The radio keeps the 10 W past the step sent."""
    tuner(rig, [110], first=9, seven=True, raw=440)
    rig.keep_watts = True
    assert rig.run("ft8", hz=LSB_HZ, step=12, key=AIR) == 2 and "does not read back" in rig.line and [k for k, _ in kinds(rig)] == ["ft8", "tune"], rig.line
    assert "THE POWER, still 10 W" in rig.line and left(rig) and rig.items[TXLOCK] == 1


@WATTS
def test_the_usb_lost_as_the_test_send_gets_its_power_back_says_what_it_is(rig):
    tuner(rig, [110], first=9, seven=True, raw=440)
    handle = rig.handle

    def lose(m, seq, p):
        if m == T.STATE_SET and rig.keyups == 7 and p[0] & 0x20:
            return die(rig)
        handle(m, seq, p)
    rig.handle = lose
    assert rig.run("ft8", hz=LSB_HZ, step=12, key=AIR) == 2 and "THE POWER, still 10 W" in rig.line and rig.items[M.WATTS] == 100, rig.line
    assert rig.keyups == 7 and left(rig) and rig.items[TXLOCK] == 1


@WATTS
@pytest.mark.parametrize("n", [6, 7])
def test_watts_the_settings_row_alone_shows_key_nothing(rig, n):
    """STATE says a step, the row says watts: the row is read last, before TX lock goes off."""
    tuner(rig, [110], first=9, seven=True, raw=440)
    handle = rig.handle

    def odd(m, seq, p):
        if m == T.SET_GET and struct.unpack_from("<H", p)[0] == M.WATTS and rig.keyups == n and rig.own_hold():
            return rig.say(T.SETTING, struct.pack("<HBiii", M.WATTS, 1, 90, 0, 1000), seq)
        handle(m, seq, p)
    rig.own_hold = lambda: rig.items[O.ROWS["hold_tune"]] == 1
    rig.handle = odd
    assert rig.run("ft8", hz=LSB_HZ, step=12, key=AIR) == 2 and "a setting was changed" in rig.line and rig.keyups == n, rig.line


@WATTS
@pytest.mark.parametrize("n,seven,watts,why", [(3, True, 100, "still the carrier's"), (2, False, 100, "may not go out"), (2, True, 0, "may not go out")])
def test_a_fault_here_that_swaps_the_powers_keys_nothing(rig, monkeypatch, n, seven, watts, why):
    """The second ready() is the carrier's, the third the test's."""
    tuner(rig, [110], first=9, seven=seven, raw=440)
    real, calls = M.Sender.ready, []

    def ready(self, m, step, **kw):
        calls.append(m)
        real(self, m, step, **kw | ({"watts": watts} if len(calls) == n - 1 else {}))
    monkeypatch.setattr(M.Sender, "ready", ready)
    assert rig.run("ft8", hz=LSB_HZ, step=12, key=AIR) == 2 and why in rig.line and len(rig.ups) == n - 1, rig.line
    assert back(rig) and rig.items[M.WATTS] == 0


@WATTS
def test_a_radio_that_wont_take_10_w_is_no_send(rig):
    tuner(rig, [110], first=9, seven=True)
    rig.most_dw = 60
    assert rig.run("ft8", hz=LSB_HZ, step=12, key=AIR) == 1 and "NO SEND" in rig.line and "doesn't take 10 W" in rig.line, rig.line
    assert len(rig.ups) == 1 and back(rig) and not left(rig) and rows(rig) == (0, 1) and rig.fig["not_put_back"] == []


@WATTS
@pytest.mark.parametrize("hz,raw,seven,why", [
    (LSB_HZ, 524, True, None), (LSB_HZ, 526, True, "8.5 W"), (LSB_HZ, 551, True, "8.5 W"), (LSB_HZ, 501, False, "8 W"),
    (14080000, 507, True, None), (14080000, 509, True, "8.5 W"), (14080000, 534, True, "8.5 W"), (14080000, 481, False, "8 W")])
def test_the_records_limit_is_8_and_a_half_watts_for_the_7_w_carrier_alone(rig, hz, raw, seven, why):
    """On the owner's scale. 9 W is 0.55 uncorrected on 40 m and 0.53 on 20 m, by steplimit.py's two tables."""
    tuner(rig, [110], first=9, raw=raw, seven=seven)
    code = rig.run("ft8", hz=hz, step=11, key=AIR)
    assert (code == 0) if why is None else (code == 2 and f"more power than {why}: the record" in rig.line and len(rig.ups) == 2 and left(rig)), rig.line


@WATTS
def test_the_meters_limit_stays_8_w_for_the_7_w_carrier(rig):
    tuner(rig, [110], first=9, raw=440, seven=True)
    rig.at_key[7] = lambda: setattr(rig, "fwd", 81)
    assert rig.run("ft8", hz=LSB_HZ, step=12, key=AIR) == 2 and "more power than 8 W: the meter" in rig.line, rig.line


@WATTS
@pytest.mark.parametrize("how", ["hand", "signal", "usb"])
def test_a_stop_in_the_7_w_carrier_says_what_the_power_is(rig, how):
    """A hand or a USB loss: nothing more is set, so the 10 W stays, with TX lock on, and the last line says so. A signal: all goes back."""
    tuner(rig, [110], first=9, raw=440, seven=True)
    rig.at_key[7] = lambda: rig.at.append((1.0, {"hand": lambda r: setattr(r, "hz", 7075000), "signal": lambda _r: os.kill(os.getpid(), signal.SIGTERM), "usb": die}[how]))
    assert rig.run("ft8", hz=LSB_HZ, step=12, key=AIR) == 2 and left(rig) and rig.items[TXLOCK] == 1 and rig.on is None, rig.line
    assert (rig.items[M.WATTS] == 0 and "THE POWER" not in rig.line and back(rig)) if how == "signal" else (rig.items[M.WATTS] == 100 and "THE POWER, still 10 W" in rig.line), rig.line


@WATTS
def test_watts_set_by_a_hand_between_the_key_ups_stop_the_run(rig):
    tuner(rig, [110], first=9, raw=440, seven=True)
    rig.at_key[8] = lambda: rig.at.append((2.0, lambda r: r.items.__setitem__(M.WATTS, 50)))
    assert rig.run("ft8", hz=LSB_HZ, step=12, key=AIR) == 2 and "power_dw" in rig.line and len(rig.ups) == 3 and "THE POWER" not in rig.line, rig.line
