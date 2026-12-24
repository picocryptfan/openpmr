# SPDX-License-Identifier: GPL-3.0-or-later
"""`pmr171 diag` and `pmr171 restart` against a stand-in radio on a fake clock."""
import pathlib
import re
import struct

import pytest

from pmr171 import cli, diag, fwupdate as fu
from pmr171.oproto import CAP2_DIAG, Decoder, Err, T, decode_payload, encode, frame


class FakeClock:
    def __init__(self):
        self.t = 100.0

    def now(self):
        return self.t

    def sleep(self, s):
        self.t += s


class Radio:
    def __init__(self, clock, caps2=CAP2_DIAG, old=False, keyed=False, save_ok=True, restarts=True, up=500, writes=0, ptt=False, near=True, silent=False):
        self.clock, self.caps2, self.old, self.keyed = clock, caps2, old, keyed
        self.save_ok, self.restarts = save_ok, restarts
        self.writes, self.ptt, self.near, self.silent = writes, ptt, near, silent
        self.boot, self.away_till, self.out, self.dec, self.log = clock.now() - up, 0.0, bytearray(), Decoder(), []
        self.control = False

    def words(self, section):
        if section == 0:
            fault = [0xFA17FA17, 0x08031234, 0x08035678, 0x400, 0x40000000, 0x24000010, 3]
            return [0x01000000, int((self.clock.now() - self.boot) * 1000), 2] + fault + [0x44494147] + list(range(22))
        if section == 1:
            return [0x54584C34, 7, 14250000, 3000, 5200, 90, 130, 9, 0x07D007D0, 900, 100, 0x0500, 0x0028001E] + [0] * 9
        return [3 << 16, 4 << 16, 0, 0, 4 | 0 << 8, 1200 | 4094 << 16, 0, 5, 0, 1]

    def open(self):
        if self.clock.now() < self.away_till:
            raise OSError("no such port")
        self.out.clear()
        self.dec = Decoder()
        self.control = False
        return self

    def close(self):
        pass

    def write(self, data):
        for t, seq, p in self.dec.feed(data, int(self.clock.now() * 1000)):
            f = decode_payload(t, p)
            self.log.append((t, f))
            if t == T.HELLO:
                ack = struct.pack("<BBHBBIB", 1, 6, 1024, 6, 0, 0, 0) + b"\x03dev"
                self.out += frame(T.HELLO_ACK, seq, ack + (struct.pack("<I", self.caps2) if self.caps2 else b""))
            elif t == T.CONTROL:
                self.control = bool(f["want"])
                self.out += encode(T.ACCESS, 0, {"access": 2 if self.control else 0, "reason": 1})
            elif t == T.DIAG_GET and not self.old:
                if f["section"] == 3 and self.keyed:
                    self.error(Err.BUSY, t, seq)
                    continue
                if f["section"] == 3 and self.writes:
                    self.writes -= 1
                    self.error(Err.BUSY, t, seq, 1)
                    continue
                data = bytes(range(32)) if f["section"] == 3 else struct.pack(f"<{len(self.words(f['section']))}I", *self.words(f["section"]))
                self.out += encode(T.DIAG, seq, {"section": f["section"], "arg": f["arg"], "data": data})
            elif t == T.RESTART and not self.old:
                if not self.control:
                    self.error(Err.LISTEN_ONLY, t, seq)
                elif not self.near:
                    self.error(Err.LINK_REFUSED, t, seq, 1)
                elif self.keyed:
                    self.error(Err.BUSY, t, seq)
                else:
                    how = 2 if f["how"] == 0 and not self.save_ok else f["how"]
                    if not self.silent:
                        self.out += encode(T.RESTART, seq, {"how": how})
                    if self.ptt:
                        self.error(Err.BUSY, t, seq)
                    elif how != 2 and self.restarts:
                        self.boot = self.away_till = self.clock.now() + 3
            else:
                self.error(Err.UNKNOWN_TYPE, t, seq)

    def error(self, code, t, seq, detail=0):
        self.out += encode(T.ERROR, 0, {"code": code, "about_type": t, "about_seq": seq, "detail": detail})

    def read(self, timeout):
        if self.clock.now() < self.away_till and not self.out:
            raise OSError("port gone")
        if not self.out:
            self.clock.sleep(timeout)
        d = bytes(self.out)
        self.out.clear()
        return d


def make(bluetooth=False, **k):
    clock = FakeClock()
    r = Radio(clock, **k)
    said = []
    return r, fu.Updater(r.open, said.append, clock, bluetooth=bluetooth), said


def test_diag_reads_with_no_control():
    r, u, _ = make()
    d = diag.read(u)
    assert T.CONTROL not in [t for t, _ in r.log]
    assert d[0]["uptime_ms"] == 500000 and d[0]["faulted_starts"] == 2 and d[0]["fault_pc"] == 0x08031234
    assert d[1]["keyups"] == 7 and d[1]["tx_hz"] == 14250000 and d[2]["slots_used"] == 1200 and d[2]["slots_total"] == 4094
    text = "\n".join(diag.lines(d))
    assert "HardFault" in text and "page 10: valid" in text and "page 11: erased" in text


def test_diag_words_a_newer_radio_adds_are_kept():
    d = diag.name_words(2, struct.pack("<12I", *range(12)))
    assert d["more"] == [10, 11]
    assert "more" not in diag.name_words(2, struct.pack("<10I", *range(10)))
    assert diag.name_words(2, struct.pack("<4I", 1, 2, 3, 4))["init"] == 1     # an older radio's shorter section


def test_sector_hash_and_its_refusal():
    r, u, _ = make()
    assert diag.sector_hash(u, 14) == bytes(range(32)).hex()
    r.keyed = True
    with pytest.raises(fu.UpdateError, match="transmitting"):
        diag.sector_hash(u, 14)


@pytest.mark.parametrize("k", [{"caps2": 0, "old": True}, {"caps2": 0}])
def test_an_old_radio_is_named_not_asked(k):
    r, u, _ = make(**k)
    with pytest.raises(fu.UpdateError, match="doesn't have"):
        diag.read(u)
    assert T.DIAG_GET not in [t for t, _ in r.log]


def test_a_sector_written_during_its_hash_is_asked_again():
    r, u, _ = make(writes=2)
    assert diag.sector_hash(u, 12) == bytes(range(32)).hex()
    r, u, _ = make(writes=99)
    with pytest.raises(fu.UpdateError, match="kept saving"):
        diag.sector_hash(u, 12)
    assert r.writes == 99 - diag.HASH_TRIES


def _js_names(name):
    """A word list out of the app's own report (web/devreport.js): a name, or None for a word it leaves out."""
    js = (pathlib.Path(__file__).parents[2] / "web" / "devreport.js").read_text()
    body = re.search(rf"const {name} = \[(.*?)\]", js, re.S).group(1)
    return [None if w == "null" else w.strip("'") for w in re.findall(r"null|'\w+'", body)]


def test_diag_prints_what_the_apps_file_holds():
    """Without --full: the app's words and no other; calibration and the exact frequency only with it."""
    r, u, _ = make()
    d = diag.read(u)
    d[2]["more"] = [0xDEADBEEF]
    s = diag.shared(d)
    assert set(s[1]) == {w for w in _js_names("KEYUP") if w} | {"tx_mhz"}
    assert list(s[0])[:10] == _js_names("START") and len(s[0]) == 33
    assert set(s[2]) == set(_js_names("STORE")) | {"slots_used", "slots_total"}
    text = "\n".join(diag.lines(d))
    assert "14 MHz" in text and "14.25" not in text and "d9" + "0c40" not in text and "deadbeef" not in text
    assert not any(w + "=" in text for w in diag.PRIVATE)
    full = "\n".join(diag.lines(d, full=True))
    assert "14.250000 MHz" in full and all(w + "=" in full for w in diag.PRIVATE) and "public" in full


@pytest.mark.parametrize("up", [0.5, 2, 500])
def test_restart_of_a_radio_just_started_is_seen(up):
    r, u, _ = make(up=up)
    boot = r.boot
    diag.restart(u)
    assert r.boot > boot
    r, u, _ = make(up=up, restarts=False)
    with pytest.raises(fu.UpdateError, match="didn't restart"):
        diag.restart(u)


def test_a_restart_dropped_by_a_key_up_is_said_at_once():
    r, u, _ = make(ptt=True)
    t = r.clock.now()
    with pytest.raises(fu.UpdateError, match="key-up came first"):
        diag.restart(u)
    assert r.clock.now() - t < 3


def test_restart_sees_the_radio_come_back():
    r, u, said = make()
    up = diag.restart(u)
    assert up < 60000 and (T.RESTART, {"how": 0}) in r.log
    assert any("saved" in s for s in said)


def test_restart_without_the_save():
    r, u, said = make()
    diag.restart(u, save=False)
    assert (T.RESTART, {"how": 1}) in r.log and any("not saved" in s for s in said)


def test_restart_over_bluetooth_says_the_link_drops_with_it():
    r, u, said = make(bluetooth=True)
    boot = r.boot
    assert diag.restart(u) < 60000 and r.boot > boot
    assert any("Bluetooth link drops" in s and "Settings saved" in s for s in said)
    r, u, said = make()
    diag.restart(u)
    assert not any("Bluetooth" in s for s in said)


@pytest.mark.parametrize("save", [True, False])
def test_a_restart_whose_answer_went_with_the_link_is_learned_from_the_drop(save):
    r, u, said = make(bluetooth=True, silent=True)
    boot = r.boot
    assert diag.restart(u, save=save) < 60000 and r.boot > boot
    assert not any("Settings saved" in s for s in said)       # only the radio's own answer says so
    assert any("not known" in s for s in said) == save
    r, u, _ = make(bluetooth=True, silent=True, restarts=False)
    with pytest.raises(fu.UpdateError, match="didn't restart"):
        diag.restart(u, save=save)


def test_bluetooth_errors_are_a_lost_link():
    import asyncio
    import threading
    from pmr171.transport import BleTransport

    class Gone:
        async def write_gatt_char(self, *a, **k):
            raise RuntimeError("Not connected")     # bleak's own error is no OSError either

        async def disconnect(self):
            raise RuntimeError("Not connected")

    loop = asyncio.new_event_loop()
    th = threading.Thread(target=loop.run_forever, daemon=True)
    th.start()
    t = BleTransport(Gone(), {"write": "x"}, loop, th)
    with pytest.raises(OSError, match="Not connected"):
        t.write(b"x")
    with pytest.raises(OSError):
        t.close()
    th.join(5)
    assert not th.is_alive()


def test_restart_that_never_happens_is_not_called_done():
    r, u, _ = make(restarts=False)
    with pytest.raises(fu.UpdateError, match="didn't restart"):
        diag.restart(u)


@pytest.mark.parametrize("k, words", [({"keyed": True}, "transmitting"), ({"near": False}, "USB cable or Bluetooth"), ({"save_ok": False}, "--no-save")])
def test_restart_refused(k, words):
    r, u, _ = make(**k)
    boot = r.boot
    with pytest.raises(fu.UpdateError, match=words):
        diag.restart(u)
    assert r.boot == boot


def test_the_commands(monkeypatch, capsys):
    r, u, _ = make()
    monkeypatch.setattr(cli, "_fw_updater", lambda a: u)
    assert cli.main(["diag"]) == 0
    assert "dac=" not in (out := capsys.readouterr().out) and "uptime" in out
    assert cli.main(["diag", "--full"]) == 0
    assert "dac=" in capsys.readouterr().out
    assert cli.main(["diag", "--sector", "14", "--sector", "0"]) == 0
    out = capsys.readouterr().out
    assert "sector 14: " + bytes(range(32)).hex() in out and "sector 0: " in out
    assert cli.main(["restart", "--no-save"]) == 0
    r.keyed = True
    assert cli.main(["restart"]) == 1


class _Stub:
    """A link that answers from a list, and an updater that hands out such links."""
    def __init__(self, release, answers, caps2=CAP2_DIAG):
        self.release, self.answers, self.radio, self.asked = release, answers, {"caps2": caps2}, []

    def request(self, mtype, fields, reply, timeout=2.0):
        self.asked.append(mtype)
        a = self.answers.pop(0)
        if isinstance(a, Exception):
            raise a
        return a


class _Updater:
    bluetooth = False

    def __init__(self, *links):
        self.links, self.link, self.said = list(links), None, []
        self.clock = type("C", (), {"t": 0.0, "now": lambda s: s.t, "sleep": lambda s, x: setattr(s, "t", s.t + x)})()

    def connect(self, cap=None, control=True):
        self.link = self.links.pop(0) if len(self.links) > 1 else self.links[0]
        return self.link

    def drop(self):
        self.link = None

    def say(self, words):
        self.said.append(words)


def _start(end, words=34):
    return {"data": struct.pack(f"<{words}I", *([7] * (words - 1) + [end]))}


def test_crashed_reads_how_the_last_start_ended():
    from pmr171.fwupdate import RadioError
    for end, words in ((0, ""), (1, "a crash"), (2, "a hang the watchdog ended"), (3, "a crash, and the radio was in its rescue"), (9, "")):
        assert diag.crashed(_Updater(_Stub("1.5", [_start(end)]))) == words
    assert diag.crashed(_Updater(_Stub("1.5", [_start(1, 33)]))) == ""            # a radio without the word
    assert diag.crashed(_Updater(_Stub("1.5", [RadioError(Err.BUSY, T.DIAG_GET)]))) == ""
    for link in (_Stub("1.5", [], caps2=0), _Stub("updater", [])):
        assert diag.crashed(_Updater(link)) == "" and link.asked == []


def test_restart_leaves_a_rescue():
    rescue, still, app = (_Stub("updater", [{"how": 1}], 0), _Stub("updater", [], 0), _Stub("1.5", [_start(3)]))
    u = _Updater(rescue, still, app)
    assert diag.restart(u) == 7 and rescue.asked == [T.RESTART] and "leaves its rescue" in u.said[0]
    with pytest.raises(diag.UpdateError, match="didn't start normally"):       # it came back to the rescue
        diag.restart(_Updater(_Stub("updater", [{"how": 1}], 0), _Stub("updater", [], 0)))
