"""Host tests for usbctl's --watch usb and both: a stand-in radio that answers DIAG, STATE and the TX_STATE and METERS
pushes, each stop rule by each source, the link dying in each state, frozen values, the image and protected sectors'
hashes, the comparison and the file --usb-alone needs."""
import glob
import hashlib
import io
import json
import os
import re
import struct
import subprocess
import sys
import types

import pytest

import test_usbctl as B
from test_usbctl import U, T, _key_dir  # noqa: F401  (_key_dir: its records in the test's own folder)

S = U.SECTOR
CODE = bytes(range(256)) * 600                      # more than one sector: the ELF's two segments below


class URadio(B.XRadio):
    """XRadio with the link's insides. usb and prb: what one source alone sees, by name, in place of the radio's own."""

    def __init__(self, clock):
        super().__init__(clock)
        self.usb, self.prb, self.dead, self.mute, self.frozen, self.keyed_at = {}, {}, False, False, None, None
        self.flash = {n: bytes([n]) * S for n in range(16)}
        d = bytearray(b"\xff" * (2 * S))
        d[:len(CODE)], d[len(CODE):len(CODE) + 16], d[len(CODE) + 16:len(CODE) + 20] = CODE, bytes(16), b"tail"
        self.flash[1], self.flash[2] = bytes(d[:S]), bytes(d[S:])
        self.busy_hash, self.on_hash, self.ptt_log, self.off_log, self.last_words = 0, None, [], [], None

    def get(self, name):
        return self.usb.get(name, getattr(self, name))

    def words(self, src="usb"):
        g = self.get if src == "usb" else lambda n: self.prb.get(n, getattr(self, n))
        ms = int((self.clock() - self.since) * 1000) if self.tx else self.keyed_ms
        w = [U.TXL_MAGIC, self.keyups, self.txl_hz, ms, int(g("fwd") * 1000), 0, int(g("swr") * 100)] + [0] * 15
        w[10] = 100 << 16 | 100
        w[11] = int(self.tx) | g("reason") << 8 | g("flags_x")
        w[12] = (g("pa") & 0xFFFF) << 16 | (g("pa") & 0xFFFF)
        w[18] = (ms // 50 & 0xFFFF) << 16
        return w

    def tick(self):
        now = self.clock()
        if self.tx:
            for ev in list(self.events):
                if now - self.since >= ev[0]:
                    self.events.remove(ev)
                    ev[1](self)
        super().tick()
        if self.link_mode and self.subs.get(U.Stream.METERS) and now >= self.next_push.get("m", 0):
            self.next_push["m"] = now + 0.1
            self.push(T.METERS, struct.pack("<hHHHh", -900, 0, 0, self.get("mv"), int(self.get("pa") * 10)))

    def push(self, mtype, p, seq=0):
        if mtype == U.TX_STATE:
            if self.usb.get("no_tstate"):
                return
            swr = self.get("swr")
            p = struct.pack("<BBHHHHHHhHIBB", 0, 3, 0, 0, 0, int(self.get("fwd") * 10), 0, int(swr * 100),
                            int(self.get("pa") * 10), self.get("mv"), self.fa, 5, 0)
        if not (self.dead or self.mute):
            super().push(mtype, p, seq)

    def write(self, data):
        if self.dead:
            self.clock.now += 0.002
            return
        super().write(data)

    def state(self):
        s = bytearray(super().state())
        s[0:4] = struct.pack("<I", self.usb.get("fa", self.fa))
        s[4:8] = struct.pack("<I", self.usb.get("tx_hz", self.fb if self.split else self.fa))
        s[9] = self.usb.get("state_tx", int(self.tx)) | self.split << 1
        s[14] = self.usb.get("step", self.step)
        return bytes(s)

    def on_link(self, m, seq, p):
        self.link_rx = self.clock()
        if m == T.PTT:
            (self.ptt_log if p[0] else self.off_log).append(self.clock())
        if m != U.DIAG_GET:
            return super().on_link(m, seq, p)
        if p[0] == 1:
            w = self.words()
            if self.frozen == "all" and self.last_words and self.tx:
                w = self.last_words
            if self.frozen == "results" and self.last_words and self.tx:
                w[18] = self.last_words[18]
            if self.frozen == "ms" and self.last_words and self.tx:
                w[3] = self.last_words[3]
            self.last_words = w
            return self.push(U.DIAG, b"\x01\x00" + struct.pack("<22I", *w), seq)
        if self.tx or self.busy_hash:
            self.busy_hash = max(0, self.busy_hash - 1)
            return self.push(T.ERROR, bytes([7, m, seq, 0 if self.tx else 1]), seq)
        if self.on_hash:
            self.on_hash(self, p[1])
        self.push(U.DIAG, p[:2] + hashlib.sha256(self.flash[p[1]]).digest(), seq)


class TWatch(B.XWatch):
    def next(self, timeout):
        t, v = super().next(timeout)
        r = self.r
        v["txl"] = r.words("prb")[:15]
        v.update({k: x for k, x in (("swr", r.prb.get("swr", r.swr)), ("pa", r.prb.get("pa", r.pa)),
                                    ("volts", r.prb.get("mv", r.mv) // 10), ("dial", r.prb.get("fa", r.fa)),
                                    ("step", 25 - r.prb.get("step", r.step)))})
        return t, v


class TProbe(B.XProbe):
    def watch(self, cap_s, clock=None):
        return TWatch(self.r)

    def txlast(self):
        return self.r.words("prb")[:15]

    def meter_curve(self):
        return self.r.prb.get("curve", False)


class TUsb(U.UsbProbe):
    def __init__(self, radio, elf):
        self.steps, self.elf, self.swd = radio.top, elf, types.SimpleNamespace(Refused=U.Refused)
        self._x = ({}, B.XProbe(radio).plans(), None)

    def segments(self):
        return [(U.FLASH0 + S, CODE), (U.FLASH0 + S + len(CODE) + 16, b"tail")]


@pytest.fixture
def go(tmp_path):
    radio = URadio(B.Clock())
    elf = tmp_path / "fw.elf"
    elf.write_bytes(b"the elf")

    def run(watch="usb", *argv, row="X", proof=True, alone=True, tx=True, **says):
        if proof and watch == "usb":
            sha = hashlib.sha256(elf.read_bytes()).hexdigest()
            os.makedirs(U.KEY_DIR, exist_ok=True)
            with open(os.path.join(U.KEY_DIR, U.PROOF % sha[:16]), "w") as f:
                got = {"passed": True, "curve": False, "elf_sha256": sha, "at": "then", "row": "X", "t": radio.clock(),
                       "runner_sha256": U.SELF_SHA, "bands": {U.ham_band(7165000): 1}, "prot": U.prot_defaults(),
                       "radio": U.radio_id({n: hashlib.sha256(radio.flash[n]).hexdigest() for n in U.PROTECTED}), **says}
                json.dump({k: v for k, v in got.items() if v is not None}, f)
        usb = TUsb(radio, str(elf))
        out = io.StringIO()
        args = [row, "--run", str(tmp_path / "run"), "--port", "fake", "--gap-file", str(tmp_path / "gap"), "--elf",
                str(elf), "--watch", watch, *(["--usb-alone"] if watch == "usb" and alone else []),
                *(["--tx"] if tx else []), *argv]
        c = radio.clock
        code = U.main(args, opener=lambda path: B.FakePort(radio), clock=c, sleep=c.sleep, out=out, wall=c, boot=c,
                      probe=usb if watch == "usb" else U.BothProbe(TProbe(radio), usb), rig_run=radio.rigctl)
        radio.said = out.getvalue()
        return code, radio.said
    run.radio, run.elf = radio, elf
    return run


def proofs():
    return [f for f in (os.listdir(U.KEY_DIR) if os.path.isdir(U.KEY_DIR) else []) if f.startswith("usbctl-watch-both-")]


@pytest.mark.parametrize("watch", ["usb", "both"])
def test_x_keys_by_the_watch_s_own_session(go, watch):
    code, out = go(watch)
    r = go.radio
    assert code == 0, out
    assert r.keyups == 1 and not r.tx and not any(c[:2] == ["T", "1"] for c in r.rig_cmds) and not r.rig_shut
    assert 2900 <= r.keyed_ms <= 3600 and "USB watch while keyed" in out
    assert max(b - a for a, b in zip(r.ptt_log, r.ptt_log[1:])) < 0.5
    assert all(p[0] != 0xD2 for p in r.sent) and bool(proofs())
    if watch == "both":
        assert "BOTH record  agree" in out and "BOTH pa      agree" in out and "DIFFER" not in out


@pytest.mark.parametrize("watch", ["usb", "both"])
@pytest.mark.parametrize("row,args", [("T2", ["--paths", "link", "--count", "1"]), ("T3", ["--case", "repeats"])])
def test_t2_and_t3_on_the_watch_s_session(go, watch, row, args):
    code, out = go(watch, *args, row=row)
    assert code == 0, out
    assert go.radio.keyups == 1 and not go.radio.tx
    if row == "T3":                                 # the repeats stopped: the radio's own 1 s keep-alive ended it
        assert go.radio.reason == 0 and 2200 <= go.radio.keyed_ms <= 3000


def ev(at, **kw):
    """An event at `at` s keyed: usb_ and prb_ names change that source alone, the rest the radio."""
    def act(r):
        for k, x in kw.items():
            if k[:4] in ("usb_", "prb_"):
                getattr(r, k[:3])[k[4:]] = x
            else:
                setattr(r, k, x)
    return at, act


STOPS = {"trip": ({"reason": 2}, "reason 2"), "limit": ({"flags_x": 2}, "a trip or limit"), "swr": ({"swr": 3.5}, "SWR 3.50"),
         "bad swr": ({"flags_x": 8}, "no number"), "pa": ({"pa": 50}, "PA 50"), "supply": ({"mv": 11400}, "supply 11400"),
         "dial": ({"fa": 7100000}, "front-panel change"), "step": ({"step": 3}, "front-panel change")}


@pytest.mark.parametrize("what", STOPS)
@pytest.mark.parametrize("watch,src", [("usb", "usb_"), ("both", "usb_"), ("both", "prb_")])
def test_each_stop_rule_by_each_source(go, watch, src, what):
    vals, says = STOPS[what]
    r = go.radio
    r.events.append(ev(1.5, **{src + k: x for k, x in vals.items()}))
    code, out = go(watch)
    assert code == 2 and says in out, out
    assert r.keyups == 1 and not r.tx and r.keyed_ms <= 1500 + 350, r.keyed_ms
    assert r.off_log and not (proofs() if watch == "both" else [])


def test_the_radio_unkeying_by_itself_stops(go):
    go.radio.events.append((1.5, lambda r: r.unkey("lapse")))
    code, out = go()
    assert code == 2 and "unkeyed by itself" in out


def test_a_failed_unkey_tries_every_path_and_stops(go):
    r = go.radio
    r.stuck = {"link", "cat", "rig", "lapse"}
    code, out = go()
    assert code == 2 and "CHECK THE RADIO NOW" in out and r.tx
    kinds = {(k, m) for k, m, p in r.sent if m in (0x07, T.PTT)}
    assert ("cat", 0x07) in kinds and ("link", T.PTT) in kinds and ["T", "0"] in r.rig_cmds


@pytest.mark.parametrize("watch", ["usb", "both"])
@pytest.mark.parametrize("how", ["dead", "mute"])
def test_the_link_dying_while_keyed(go, watch, how):
    """dead: nothing either way, so the radio's keep-alive must end it; mute: the radio hears, nothing comes back."""
    r = go.radio
    at = []
    r.events.append((1.5, lambda x: (setattr(x, how, True), at.append(x.clock()))))
    code, out = go(watch)
    assert code == 2 and "a failed USB read" in out, out
    says = {("usb", "dead"): "nothing read whether TX is off: CHECK THE RADIO NOW",      # it can't be read off
            ("usb", "mute"): "the link was lost, TX is off by CAT", ("both", "dead"): "USB and CAT were lost, TX is off by probe",
            ("both", "mute"): "USB was lost, TX is off by probe and CAT"}[watch, how]
    assert says in out and "TX ON" not in out, out                        # only a source that reads it on says ON
    assert "THE RADIO'S SETTINGS ARE NOT AS FOUND" in out                 # only the link can put them back
    r.clock.now += 1.1
    r.tick()
    assert not r.tx and r.keyed_ms <= 1500 + (1300 if how == "dead" else 700), r.keyed_ms
    assert not [t for t in r.ptt_log if t > at[0] + 0.05]                 # no keep-alive without a pass
    if how == "mute":
        assert r.off_log[0] - at[0] <= U.USB_SILENCE_S + 0.1


def test_the_link_dying_as_the_key_up_is_sent(go):
    r, key = go.radio, go.radio.key
    r.key = lambda src: (key(src), setattr(r, "dead", True))[0]
    code, out = go()
    assert code == 2 and r.keyups == 1
    r.clock.now += 1.1
    r.tick()
    assert not r.tx and r.keyed_ms <= 1100


def test_the_link_dying_at_the_unkey(go):
    r, unkey = go.radio, go.radio.unkey
    r.unkey = lambda src, reason=0: (setattr(r, "dead", True), False)[1] if src == "link" else unkey(src, reason)
    code, out = go()
    assert code == 2 and "a failed USB read" in out
    r.clock.now += 1.1
    r.tick()
    assert not r.tx and r.keyed_ms <= 4600


def test_the_link_dying_after_the_unkey(go):
    r, unkey = go.radio, go.radio.unkey
    r.unkey = lambda src, reason=0: (unkey(src, reason), src == "link" and r.keyups and setattr(r, "dead", True))[0]
    code, out = go()
    assert code == 2 and not r.tx, out


def test_the_link_dead_before_the_key_up(go):
    r = go.radio
    r.on_hash = lambda x, n: setattr(x, "dead", n == 15)
    code, out = go()
    assert code != 0 and r.keyups == 0 and not r.ptt_log


@pytest.mark.parametrize("watch", ["usb", "both"])
@pytest.mark.parametrize("frozen,says", [("all", "has not moved"), ("ms", "keyed time"), ("results", "meter results")])
def test_a_record_that_stands_still_stops(go, watch, frozen, says):
    r = go.radio
    r.events.append(ev(1.0, frozen=frozen))
    code, out = go(watch)
    assert code == 2 and "a frozen USB read" in out and says in out, out
    assert not r.tx and r.keyed_ms <= 1000 + 800


@pytest.mark.parametrize("kw,says", [({"usb_no_tstate": True}, "no TX_STATE"), ({"usb_state_tx": 0}, "the record reads TX 1")])
def test_a_quiet_or_odd_source_stops(go, kw, says):
    r = go.radio
    r.events.append(ev(1.0, **kw))
    code, out = go()
    assert code == 2 and says in out and not r.tx and r.keyed_ms <= 1000 + 900, out


def test_control_taken_back_stops(go):
    r = go.radio
    r.events.append((1.0, lambda x: x.push(T.ACCESS, b"\x00\x02")))
    code, out = go()
    assert code == 2 and "control taken back" in out and not r.tx and r.keyed_ms <= 1200


# --- the image and the protected sectors
def test_another_image_is_refused(go):
    r = go.radio
    r.flash[2] = r.flash[2][:-1] + b"\x00"
    code, out = go()
    assert code == 3 and "flash sectors 2 hash differently" in out and r.keyups == 0


def test_the_wanted_hashes():
    segs = [(U.FLASH0 + S, b"a" * 10), (U.FLASH0 + S + 20, b"b" * 4)]
    d = {f: hashlib.sha256((b"a" * 10 + f * 10 + b"b" * 4).ljust(S, b"\xff")).hexdigest() for f in (b"\x00", b"\xff")}
    assert U.sector_wants(segs) == {1: set(d.values())}
    for bad in ([], [(U.FLASH0, b"x")], [(U.FLASH0 + 9 * S, b"x" * (S + 1))]):
        with pytest.raises(U.Refused):
            U.sector_wants(bad)


def test_a_hash_is_asked_again_when_the_sector_was_written(go):
    go.radio.busy_hash = 2
    assert go()[0] == 0
    go.radio.busy_hash = 3
    code, out = go()
    assert code == 3 and "could not be read over USB" in out


def test_a_protected_sector_changed_in_the_run_fails_and_leaves_no_file(go):
    r = go.radio
    r.events.append((1.0, lambda x: x.flash.update({14: b"other" * 100})))
    code, out = go("both")
    assert code == 1 and "PROTECTED FLASH SECTORS [14] CHANGED" in out and not proofs()


# --- the comparison and the file
def test_usb_alone_is_refused_until_a_both_run_on_this_image_passed(go):
    r = go.radio
    assert "it needs --usb-alone" in go(alone=False, proof=False)[1]
    code, out = go(proof=False)
    assert code == 3 and "no passed --watch both run" in out and r.keyups == 0
    assert go("both", tx=False, *["--dry"])[0] == 0 and not proofs() and r.keyups == 0
    assert go("both")[0] == 0 and len(proofs()) == 1
    r.clock.now += 60
    code, out = go(proof=False)
    assert code == 0, out
    go.elf.write_bytes(b"another elf")
    assert go(proof=False)[0] == 3
    sha = hashlib.sha256(b"another elf").hexdigest()
    for text in ("{", "[]", '{"passed": true}'):
        with open(os.path.join(U.KEY_DIR, U.PROOF % sha[:16]), "w") as f:
            f.write(text)
        assert go(proof=False)[0] == 3
    for says in ({"passed": False}, {"curve": None}, {"elf_sha256": "0" * 64}, {"t": None}, {"bands": None}, {"radio": None}):
        code, out = go(**says)
        assert code == 3 and "no passed --watch both run" in out, out
    assert r.keyups == 2


@pytest.mark.parametrize("kw,field", [({"usb_mv": 12500}, "volts"), ({"usb_pa": 34}, "pa"), ({"usb_swr": 1.9}, "swr")])
def test_two_watches_apart_fail_the_run_and_leave_no_file(go, kw, field):
    go.radio.events.append(ev(1.0, **kw))
    code, out = go("both")
    assert code != 0 and not proofs()
    assert f"BOTH {field:7} DIFFER" in out or "disagree on record" in out, out


@pytest.mark.parametrize("pa,want", [(32, 0), (33, 1)])
def test_the_pa_may_be_2_c_apart(go, pa, want):
    go.radio.pa = 30
    go.radio.events.append(ev(1.0, usb_pa=pa))
    go.radio.events.append(ev(2.5, usb_pa=30))
    code, out = go("both")
    assert ("BOTH pa      agree" in out) == (want == 0) and "2.0 allowed" in out, out


def test_a_record_that_differs_after_the_key_up_stops(go):
    go.radio.usb["swr"] = 1.3                        # within the live value's tolerance: the record is held to be the same
    code, out = go("both")
    assert code == 2 and "disagree on record" in out and not proofs()


def test_a_dry_run_keys_nothing(go):
    for watch in ("usb", "both"):
        for row, args in (("X", []), ("T2", ["--paths", "link", "--count", "1"]), ("T3", ["--case", "repeats"])):
            code, out = go(watch, "--dry", *args, row=row, tx=False, proof=False)
            assert code == 0 and f"DRY {row}" in out and go.radio.keyups == 0 and not go.radio.ptt_log, out
            assert not go.radio.rig_shut and ["T", "0"] not in go.radio.rig_cmds    # the watch's session has the port
        csvs = glob.glob(os.path.join(str(go.elf.parent), "run", "X-*.csv"))
        assert any("not keyed, by the link" in open(f).read() for f in csvs)


@pytest.mark.parametrize("watch", ["usb", "both"])
@pytest.mark.parametrize("how", [lambda r: vars(r).update(keyups=1, txl_hz=7165000),
                                 lambda r: vars(r).update(usb={"flags_x": 1}, txl_hz=7165000)])
def test_a_dry_run_that_sees_a_key_up_is_refused(go, monkeypatch, watch, how):
    real = U.x_pre
    monkeypatch.setattr(U, "x_pre", lambda *a: (real(*a), how(go.radio))[0])
    code, out = go(watch, "--dry", tx=False, proof=False)
    assert code == 3 and ("dry: the radio keyed" in out or "dry: key-ups 0 -> 1" in out), out


def test_the_meter_curve_the_probe_read_goes_with_the_file(go):
    go.radio.prb["curve"] = True
    assert go("both")[0] == 0
    with open(os.path.join(U.KEY_DIR, proofs()[0])) as f:
        assert json.load(f)["curve"] is True
    p = TUsb(go.radio, str(go.elf))
    p.ctx = types.SimpleNamespace(a=types.SimpleNamespace(dry=False))
    with pytest.raises(U.Stop, match="only the probe reads it"):
        p.meter_curve()


# --- what is refused, and what goes out
@pytest.mark.parametrize("row,args,says", [
    ("K1", [], "is for X, T2, T3"), ("T1", [], "is for X, T2, T3"), ("T2", [], "--paths link alone"),
    ("T2", ["--paths", "cat"], "--paths link alone"), ("T3", ["--case", "cat"], "--case repeats alone"),
    ("X", ["--reset"], "needs the probe")])
def test_rows_the_watch_cannot_run(go, row, args, says):
    code, out = go("usb", *args, row=row)
    assert code == 3 and says in out and not go.radio.sent


def test_the_guard_passes_the_reads_alone():
    for p in (b"\x01\x00", *(bytes([3, n]) for n in range(16))):
        assert U.link_guard(U.frame(U.DIAG_GET, 1, p), False) == U.DIAG_GET
    for m, p in ((U.DIAG_GET, b"\x03\x10"), (U.DIAG_GET, b"\x01\x01"), (U.DIAG_GET, b"\x01"), (0xD2, b"\x00"), (0xD2, b"\x01")):
        with pytest.raises(U.Refused):
            U.link_guard(U.frame(m, 1, p), True)


def test_the_watch_session_keys_only_once_armed(go):
    ctx = types.SimpleNamespace(a=types.SimpleNamespace(tx=True, port="fake"), opener=lambda p: B.FakePort(go.radio),
                                usb_rate=[], usb_w=None, after_link=False, rec=lambda *a: None)
    ctx.new_link = lambda port: U.Link(port, io.StringIO(), True, go.radio.clock)
    w = U.UsbWatch(ctx, go.radio.clock)
    with pytest.raises(U.Refused):
        w.ptt(1)
    w.arm()
    w.ptt(1)
    assert go.radio.tx
    w.stop()
    assert not go.radio.tx and ctx.usb_w is None and not go.radio.link_mode


def test_a_port_that_takes_no_more_is_a_lost_link():
    a, b = os.pipe()
    os.set_blocking(b, False)
    try:
        with pytest.raises(BlockingIOError):
            while True:
                os.write(b, bytes(65536))
        t0 = U.time.monotonic()
        with pytest.raises(U.LinkLost, match="write stalled"):
            U.QuickPort(types.SimpleNamespace(fd=b)).write(b"x" * 5000)
        assert U.time.monotonic() - t0 < 1.0
    finally:
        os.close(a), os.close(b)


# --- review-375: the power row, the TX path, what the file allows, a source lost
@pytest.mark.parametrize("watch", ["usb", "both"])
def test_power_in_watts_refuses(go, watch):
    go.radio.settings[U.POWER_WATTS] = [200, 0, 500]
    code, out = go(watch)
    assert code == 3 and "Power in watts" in out and go.radio.keyups == 0, out


@pytest.mark.parametrize("watch", ["usb", "both"])
@pytest.mark.parametrize("what", B.LATE)
def test_a_tx_path_changed_late_never_keys(go, monkeypatch, watch, what):
    B.late(monkeypatch, go.radio, what)
    code, out = go(watch)
    assert code == 3 and go.radio.keyups == 0 and ("now: " in out or "the TX path is not the row's" in out), out


@pytest.mark.parametrize("watch", ["usb", "both"])
@pytest.mark.parametrize("kw,says", [({"split": 1}, "split or VFO B on"), ({"xit": 500}, "XIT 500"),
                                     ({"usb_tx_hz": 7170000}, "STATE's TX frequency 7170000"),
                                     ({"txl_hz": 7170000}, "the record's TX frequency 7170000")])
def test_the_tx_path_is_held_on_every_pass(go, watch, kw, says):
    r = go.radio
    r.events.append(ev(1.0, **kw))
    code, out = go(watch)
    assert code == 2 and "the TX path is not the row's 7165000 Hz" in out and says in out, out
    assert not r.tx and r.keyed_ms <= 1000 + 350


def test_the_record_of_the_finished_key_up_is_held_too(go):
    r, unkey = go.radio, go.radio.unkey
    r.unkey = lambda src, reason=0: (unkey(src, reason), r.keyups and setattr(r, "txl_hz", 7170000))[0]
    code, out = go()
    assert code == 2 and "the record's TX frequency 7170000" in out, out


@pytest.mark.parametrize("fwd", [0.01, 0.04, 0.08])
def test_a_both_run_that_never_measured_the_swr_writes_no_file(go, fwd):
    """Too little forward power: the firmware sends SWR 1.00, not none (meters.c), and both sources read it."""
    go.radio.swr, go.radio.fwd = 1.0, fwd
    code, out = go("both")
    assert code == 0 and go.radio.keyups == 1 and not proofs() and "BOTH swr     -: never compared" in out, out
    assert "no file for --usb-alone: SWR not measured (forward power too low) on 1 of 1 key-ups" in out, out


def test_a_peak_alone_is_no_comparison(go):
    """The record's peak is over the floor from a moment no pass of both saw: what they read live is the 1.00 of no power."""
    r, words = go.radio, go.radio.words
    r.swr, r.fwd = 1.0, 0.01
    r.words = lambda src="usb": [100 if i == 4 else x for i, x in enumerate(words(src))]
    code, out = go("both")
    assert r.keyups == 1 and not proofs() and "no file for --usb-alone: no pass compared" in out, out


def test_live_watts_with_no_peak_in_the_record_are_no_comparison(go):
    """The key-up's record says no SWR was worked out, whatever the live watts read."""
    r, words = go.radio, go.radio.words
    r.swr, r.fwd = 1.0, 0.1
    r.words = lambda src="usb": [10 if i == 4 else x for i, x in enumerate(words(src))]
    code, out = go("both")
    assert code == 0 and r.keyups == 1 and not proofs() and "no file for --usb-alone: SWR not measured" in out, out


ENDS = {"a trip": lambda r: r.events.append(ev(1.5, reason=2)), "low supply": lambda r: r.events.append(ev(1.0, mv=11400)),
        "the watches apart": lambda r: r.events.append(ev(1.0, usb_mv=12500)),
        "the record differs": lambda r: r.events.append(ev(1.0, usb_swr=1.3)), "refused": lambda r: setattr(r, "key", lambda src: False),
        "stopped by hand": lambda r: r.events.append((1.0, B._interrupt))}


@pytest.mark.parametrize("row,args", [("X", []), ("T2", ["--paths", "link", "--count", "1"])])
@pytest.mark.parametrize("how", ENDS)
def test_a_both_run_that_does_not_pass_leaves_no_file_of_an_earlier_one(go, how, row, args):
    assert go("both")[0] == 0 and len(proofs()) == 1
    go.radio.clock.now += 60
    ENDS[how](go.radio)
    code, out = go("both", *args, row=row)
    assert code != 0 and not proofs() and not go.radio.tx, out


def test_the_file_is_gone_before_the_first_key_up(go, monkeypatch):
    """So a killed run leaves none; a dry run, or one refused before its key-up, leaves it as it was."""
    assert go("both")[0] == 0
    r, name, key, seen = go.radio, proofs(), go.radio.key, []
    with open(os.path.join(U.KEY_DIR, name[0])) as f:
        was = f.read()
    r.clock.now += 60
    assert go("both", "--dry", tx=False)[0] == 0 and proofs() == name
    r.settings[169][0] = 1
    assert go("both")[0] == 3 and proofs() == name
    r.settings[169][0] = 0
    with open(os.path.join(U.KEY_DIR, name[0])) as f:
        assert f.read() == was
    r.key = lambda src: (seen.append(proofs()), key(src))[1]
    r.clock.now += 60
    assert go("both")[0] == 0 and seen == [[]] and proofs() == name
    monkeypatch.setattr(U.os, "remove", lambda p: 1 / 0 if "both" not in p else (_ for _ in ()).throw(OSError("read-only")))
    r.clock.now += 60
    ups = r.keyups
    code, out = go("both")
    assert code == 3 and "could not be taken away" in out and r.keyups == ups, out


@pytest.mark.parametrize("watch", ["usb", "both"])
def test_a_refused_ptt_ends_with_the_radio_s_reason(go, watch):
    go.radio.key = lambda src: False
    code, out = go(watch)
    assert code == 2 and "refused by the TX check (PTT_STATE reason 1, check 51)" in out and go.radio.keyups == 0, out


@pytest.mark.parametrize("ms,want", [(250, 0), (420, 1), (5000, 2)])
def test_t2_on_both_judges_the_unkey_by_what_the_passes_allow(go, ms, want):
    B.slow_unkey(go.radio, "link", ms)
    go.radio.stuck = {"lapse"} if ms == 5000 else set()      # nor does the radio's own 1 s limit end that one
    code, out = go("both", "--paths", "link", "--count", "1", row="T2")
    assert code == want and not go.radio.tx and bool(proofs()) == (want == 0), out


def test_the_file_s_hash_covers_every_file_the_run_loads(tmp_path):
    root = os.path.realpath(os.path.join(U.TOOLS, ".."))
    code = ("import sys, os; sys.path[:0] = sys.argv[1:3]; import usbctl, txrows, steplimit; "
            "print('\\n'.join(os.path.realpath(m.__file__) for m in list(sys.modules.values()) if getattr(m, '__file__', None)))")
    got = subprocess.run([sys.executable, "-I", "-c", code, os.path.join(U.TOOLS, "usbctl"), os.path.join(U.TOOLS, "swd")],
                         stdin=subprocess.DEVNULL, capture_output=True, text=True, check=True, timeout=120).stdout.split("\n")
    mine, have = {f for f in got if f.startswith(root + os.sep)}, {os.path.realpath(f) for f in U.KEY_FILES}
    assert len(mine) > 6 and mine <= have, mine - have
    for name in ("usbctl.py", "steplimit.py", "txrows.py", "run.py", "rx-trial.py", "oproto.py", "radiolock.py"):
        assert name in {os.path.basename(f) for f in have}
    files = [tmp_path / n for n in "abc"]
    for f in files:
        f.write_text("x")
    one = U.files_sha(files)
    for f in files:
        f.write_text("y")
        assert U.files_sha(files) != one
        f.write_text("x")
    assert U.files_sha(files) == one


def test_the_file_says_what_was_proved(go):
    assert go("both", "--max-step", "2")[0] == 0
    with open(os.path.join(U.KEY_DIR, proofs()[0])) as f:
        got = json.load(f)
    assert got["bands"] == {"7000000-7300000": 2} and got["runner_sha256"] == U.SELF_SHA
    assert U.SELF_SHA == U.files_sha(U.KEY_FILES) and got["prot"] == U.prot_defaults()
    go.radio.clock.now += 60
    assert go(proof=False)[0] == 0 and go.radio.keyups == 3


@pytest.mark.parametrize("args,says,why", [
    (["--max-step", "2"], {}, "up to step 1"), (["--bands", "20m=14200000"], {}, "did not compare SWR and watts on"),
    ([], {"bands": {}}, "did not compare SWR and watts on"), ([], {"runner_sha256": "0" * 64}, "a file it uses has changed"),
    ([], {"prot": {"swr_trip": 1}}, "a protection's default"),
    ([], {"radio": "0" * 64}, "another radio"), ([], {"t": 1000.0 - 24 * 3600 - 60}, "24.0 h old"), ([], {"t": 5000.0}, "h old")])
def test_usb_alone_keeps_to_what_was_proved(go, args, says, why):
    code, out = go("usb", *args, **says)
    assert code == 3 and why in out and go.radio.keyups == 0 and go.radio.step == 1, out


def test_usb_alone_on_t2_keeps_to_the_step(go):
    code, out = go("usb", "--paths", "link", "--count", "1", "--step", "12", row="T2")
    assert code == 3 and "up to step 1" in out and go.radio.keyups == 0, out


def test_the_24_hours_are_read_before_each_key_up(go, monkeypatch):
    monkeypatch.setattr(U, "ALONE_S", 24 * 3600)
    go.radio.events.append((1.0, lambda r: setattr(U, "ALONE_S", 10)))     # over while the first key-up runs
    code, out = go("usb", "--paths", "link", "--count", "2", row="T2")
    assert code == 2 and "h old" in out and go.radio.keyups == 1 and not go.radio.tx, out


def test_the_probe_lost_while_keyed(go, monkeypatch):
    r, nxt, read = go.radio, B.XWatch.next, B.XProbe.read

    def lost(self, timeout):
        if r.tx and r.clock() - r.since > 1.0:
            raise U.Stop("a failed probe read: the probe's session ended")
        return nxt(self, timeout)
    monkeypatch.setattr(B.XWatch, "next", lost)
    monkeypatch.setattr(B.XProbe, "read", lambda self, *a, **k: 1 // 0 if r.keyups else read(self, *a, **k))
    code, out = go("both")
    assert code == 2 and not r.tx and r.keyed_ms <= 1300 and not proofs()
    assert "the probe was lost, TX is off by USB" in out and "TX ON" not in out and "CHECK THE RADIO" not in out, out
    assert "put back as found" in out and (r.fa, r.ma) == (7074000, 1), out


# --- the dry run's hold in receive: the watch's real rate, and where the two sources differ, for how long
def test_a_dry_run_measures_the_watch(go):
    code, out = go("both", "--dry", "--paths", "link", "--count", "1", row="T2", tx=False, proof=False)
    held = [x for x in out.splitlines() if x.startswith("DRY T2: watch held 10.")]
    assert code == 0 and len(held) == 1 and not go.radio.ptt_log and not proofs(), out
    assert "both " in held[0] and "asked and answered over USB in" in held[0] and "the probe alone" in held[0]
    assert "BOTH volts   agree" in out and "BOTH pa      agree" in out and "BOTH swr     -: never compared" in out
    code, out = go("usb", "--dry", tx=False, proof=False)
    assert code == 0 and "watch held 10." in out and "usb " in out and "the probe alone" not in out, out


@pytest.mark.parametrize("kw,field", [({"mv": 12500}, "volts"), ({"pa": 34}, "pa"), ({"reason": 3}, "reason")])
def test_a_dry_run_times_a_field_that_differs(go, monkeypatch, kw, field):
    real = U.x_pre
    monkeypatch.setattr(U, "x_pre", lambda *a: (real(*a), go.radio.usb.update(kw))[0])
    code, out = go("both", "--dry", tx=False, proof=False)
    line = next(x for x in out.splitlines() if x.startswith(f"BOTH {field:7} DIFFER"))
    ms = int(re.search(r"for (\d+) ms", line).group(1))
    assert code == 1 and ms > 9000 and "watch held 10." in out and "DO NOT AGREE" in out, out


def test_a_dry_run_with_a_slow_answer_gives_its_figures_and_is_refused(go, monkeypatch):
    real, n = U.UsbWatch.next, []

    def slow(self, timeout):
        n.append(1)
        if len(n) == 20:
            self.clock.now += 0.7
        return real(self, timeout)
    monkeypatch.setattr(U.UsbWatch, "next", slow)
    code, out = go("usb", "--dry", tx=False, proof=False)
    assert code == 3 and "dry: a failed usb read: 7" in out and "watch held 10." in out and "(longest 7" in out, out
