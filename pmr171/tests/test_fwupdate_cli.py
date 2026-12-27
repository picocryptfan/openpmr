# SPDX-License-Identifier: GPL-3.0-or-later
"""`pmr171 fw`: a fake radio that follows the writer's rules (docs/serial-update.md, the web fake in
web/test/serial-update.test.js), over a fake port that goes away and comes back, on a fake clock."""
import hashlib
import pathlib
import random
import re
import struct
import zlib

import pytest

from pmr171 import cli, fwupdate as fu
from pmr171.oproto import (T, Err, Decoder, CAP_UPDATE, CAP_CHS2, CAP_UPD11, CAP2_DIAG, CAP2_STORE, encode, frame, decode_payload, UPD_END,
                           UPD_STOCK_END)

SECTOR = fu.SECTOR


class FakeClock:
    def __init__(self):
        self.t = 0.0

    def now(self):
        return self.t

    def sleep(self, s):
        self.t += s


class FakeRadio:
    def __init__(self, clock, caps=CAP_UPDATE, held=(1,), refuse=0, press_s=1.0, max_payload=1024, accept=True, caps2=0):
        self.caps2 = caps2
        self.clock, self.caps, self.refuse, self.press_s, self.max_payload = clock, caps, refuse, press_s, max_payload
        self.accept = accept                                 # the operator's answer to CONTROL: True, False or None
        self.flash = bytearray(b"\xff" * UPD_STOCK_END)      # sectors 1-11, as far as a stock file may reach
        self.begin, self.stock, self.to_stock = None, False, 0   # UPDATE_BEGIN's fields; the stock firmware after a write; bytes it got
        self.checking_first = self.miss_done = False
        for n in held:
            self.flash[(n - 1) * SECTOR:n * SECTOR] = bytes([n]) * SECTOR
        self.held = sum(1 << n for n in held)
        self.mode, self.release = "app", "1.5.0"
        self.state, self.reason, self.next, self.size, self.sha = fu.IDLE, 0, 0, 0, bytes(32)
        self.erased = self.to_erase = 0
        self.gen, self.back_at, self.on_back, self.press_at, self.restart = 0, None, None, None, False
        self.out, self.dec, self.log, self.chunks = bytearray(), Decoder(), [], []
        self.pending = self.max_pending = self.opens = 0
        self.held_size = 0
        self.bad_crc, self.lose, self.drop_at, self.corrupt = {}, set(), set(), False

    # ---- the port ----
    def present(self):
        now = self.clock.now()
        if self.press_at is not None and now >= self.press_at:
            self.press_at = None
            self.vanish(2.0, self.become_writer)             # ▶: the app hands over, the writer re-enumerates
        if self.restart and not self.out:
            self.restart = False
            self.vanish(2.0, self.become_new_app)
        if self.back_at is not None and now >= self.back_at:
            self.back_at = None
            self.on_back()
        return self.back_at is None

    def vanish(self, secs, then):
        self.back_at, self.on_back = self.clock.now() + secs, then
        self.gen += 1
        self.out.clear()
        self.dec = Decoder()

    def open(self):
        if not self.present():
            raise OSError("no such port")
        self.opens += 1
        return FakePort(self)

    def reply(self, mtype, seq, fields=None, payload=None):
        self.out += frame(mtype, seq, payload) if payload is not None else encode(mtype, seq, fields or {})
        if mtype == T.UPDATE_ACK:
            self.pending += 1
            self.max_pending = max(self.max_pending, self.pending)

    def state_msg(self, seq, sha=None):
        self.reply(T.UPDATE_STATE, seq, {"state": self.state, "reason": self.reason, "next": self.next, "size": self.size,
                                         "sha256": sha or self.sha, "erased": self.erased, "to_erase": self.to_erase,
                                         "held": self.held})

    # ---- the modes ----
    def become_writer(self):
        self.mode, self.release, self.caps = "writer", fu.UPDATER, CAP_UPDATE
        self.state, self.erased, self.to_erase = fu.ERASING, 0, 2
        self.flash[:] = b"\xff" * len(self.flash)
        self.held = 0

    def back_waiting(self):
        self.state = fu.WAITING

    def become_new_app(self):
        self.mode, self.release, self.state = "stock" if self.stock else "app", "1.5.1", fu.IDLE

    # ---- the messages ----
    def feed(self, data):
        if self.mode == "stock":                             # no open protocol: nothing comes back
            self.to_stock += len(data)
            return
        for mtype, seq, p in self.dec.feed(data, int(self.clock.now() * 1000)):
            f = {} if mtype == T.HELLO else decode_payload(mtype, p)
            self.log.append((self.mode, T(mtype)))
            self.handle(T(mtype), seq, f)

    def handle(self, m, seq, f):
        if m == T.HELLO:
            name = self.release.encode()
            self.reply(m + 1, seq, payload=struct.pack("<BBHBBIB", 1, 5, self.max_payload, 6, 0, self.caps, 1)
                       + bytes([len(name)]) + name + (struct.pack("<I", self.caps2) if self.caps2 and self.mode != "writer" else b""))
        elif m == T.PING:
            self.reply(T.PONG, seq, {"token": f["token"]})
        elif self.mode == "writer" and m not in (T.UPDATE_GET, T.UPDATE_BEGIN, T.UPDATE_CHUNK,
                                                          T.UPDATE_END, T.FLASH_READ):
            self.reply(T.ERROR, seq, {"code": Err.BUSY, "about_type": m, "about_seq": seq, "detail": 0})
        elif m == T.CONTROL:
            self.reply(T.ACCESS, seq, {"access": 1, "reason": 0})
            if self.accept is not None:                      # ▶ (accepted, reason 1) or ◀ (refused, reason 2)
                self.reply(T.ACCESS, seq, {"access": 2 if self.accept else 0, "reason": 1 if self.accept else 2})
        elif m == T.UPDATE_GET:
            if self.state == fu.ERASING:
                self.erased += 1
                if self.erased >= self.to_erase:
                    self.state, self.next = fu.RECEIVING, 0
            self.state_msg(seq, hashlib.sha256(self.flash[:f["size"]]).digest() if "size" in f else None)
        elif m == T.FLASH_READ:
            self.reply(T.FLASH_DATA, seq, {"offset": f["offset"], "data": self.flash[f["offset"]:f["offset"] + f["length"]]})
        elif m == T.UPDATE_BEGIN:
            self.size, self.sha, self.begin = f["size"], f["sha256"], f
            if self.mode == "writer" and self.refuse:        # the updater holds another file, or none
                self.state, self.reason, self.size = fu.REFUSED, self.refuse, self.held_size
                self.state_msg(seq)
                return
            if self.refuse:
                self.state, self.reason = fu.REFUSED, self.refuse
            elif self.mode == "app":
                self.state, self.reason = fu.CONFIRM, 0
                if self.press_s is not None:
                    self.press_at = self.clock.now() + self.press_s
            else:
                self.become_writer()
            self.state_msg(seq)
        elif m == T.UPDATE_CHUNK and self.state in (fu.RECEIVING, fu.WAITING):
            off, data = f["offset"], f["data"]
            if off in self.lose:                             # lost on the way
                self.lose.discard(off)
                return
            self.chunks.append(off)
            bad = self.bad_crc.get(off, 0) > 0 or zlib.crc32(data) != f["crc"]
            if self.bad_crc.get(off, 0) > 0:
                self.bad_crc[off] -= 1
            status = 2 if off != self.next else 1 if bad else 0
            if status == 0:
                self.flash[off:off + len(data)] = bytes(b ^ (self.corrupt and off == 0) for b in data)
                self.next += len(data)
                self.state = fu.RECEIVING
            self.reply(T.UPDATE_ACK, seq, {"next": self.next, "status": status})
            if status == 0 and off in self.drop_at:          # the cable pulled: the ACK is lost with it
                self.drop_at.discard(off)
                self.vanish(3.0, self.back_waiting)
        elif m == T.UPDATE_END and self.mode == "writer":
            if self.checking_first:                          # both pushes in one read, then the restart
                self.state = fu.CHECKING
                self.state_msg(0)
            if self.next >= self.size and hashlib.sha256(self.flash[:self.size]).digest() == self.sha:
                self.state, self.restart = fu.DONE, True
            else:
                self.state, self.reason = fu.FAILED, 8
            if not self.miss_done:
                self.state_msg(seq)


class FakePort:
    def __init__(self, radio):
        self.radio, self.gen = radio, radio.gen

    def alive(self):
        if not self.radio.present() or self.radio.gen != self.gen:
            raise OSError("the port went away")

    def write(self, data):
        self.alive()
        self.radio.feed(data)

    def read(self, timeout=0.3):
        self.alive()
        if self.radio.out:
            d = bytes(self.radio.out)
            self.radio.out.clear()
            self.radio.pending = 0
            return d
        self.radio.clock.t += timeout
        return b""

    def close(self):
        pass


def image(n=40000, seed=1):
    b = bytearray(random.Random(seed).randbytes(n))
    struct.pack_into("<II", b, 0, 0x24001000, fu.APP_BASE + 0x201)
    struct.pack_into("<I", b, 28, 0x4D504FFF)               # the model mark: every model, the fake radio's too
    return bytes(b)


def test_the_model_mark():
    img = bytearray(image())
    for bits in range(256):
        struct.pack_into("<I", img, 28, 0x4D504F00 | bits)
        for m in range(8):
            no, ask = fu.model_check(img, m)
            assert bool(no) == (not bits >> m & 1) and not ask
    struct.pack_into("<I", img, 28, 0x4D504F40)
    assert fu.model_check(img, 0)[0] == "This firmware is for the PMR-171, not for this radio (Q900)."
    for word in (0, 0xFFFFFFFF, 0x4D504E40):
        struct.pack_into("<I", img, 28, word)
        no, ask = fu.model_check(img, 6)
        assert not no and "doesn't say which model" in ask


def setup(**kw):
    clock = FakeClock()
    radio = FakeRadio(clock, **{k: v for k, v in kw.items() if k not in ("bluetooth", "force")})
    said = []
    u = fu.Updater(radio.open, said.append, clock, bluetooth=kw.get("bluetooth", False), force=kw.get("force", False))
    return radio, u, said


def run_update(u, img, release=None):
    u.prepare(img, release)
    link = u.link or u.connect()
    u.check_cap(link)
    return u.write(u.resumable(link))


def written(radio, img):
    _, padded, _, _ = fu.check_image(img)
    return bytes(radio.flash[:len(padded)]) == padded


# ---- the image checks, as checkImage ----
def test_image_checks():
    assert fu.check_image(image())[0]
    assert "too short" in fu.check_image(b"\0" * 4)[2][0]
    bad = bytearray(image())
    struct.pack_into("<II", bad, 0, 0x20000000, fu.APP_BASE + 0x200)
    errs = fu.check_image(bytes(bad))[2]
    assert any("stack pointer" in e for e in errs) and any("Thumb" in e for e in errs)
    struct.pack_into("<II", bad, 0, 0x24001000, fu.APP_BASE + 0x100001)
    assert any("outside the image" in e for e in fu.check_image(bytes(bad))[2])
    assert any("past sector 11" in e for e in fu.check_image(image(UPD_END + 32))[2])   # layout-11-2: no radio
    assert any("past sector 9" in e for e in fu.check_image(image(fu.APP_END - fu.APP_BASE + 32), fu.APP_END)[2])
    ok, padded, _, info = fu.check_image(image(1000) + b"\xff" * (2 * SECTOR))
    assert ok and len(padded) == SECTOR and info["blank_tail"] == 1000 + 2 * SECTOR + 24 - SECTOR
    assert len(fu.check_image(image(1001))[1]) == 1024


TEST_IMAGES = [ln.split("\t") for ln in (pathlib.Path(__file__).parents[2] / "tools/test-images.txt").read_text().splitlines()
               if ln and not ln.startswith("#")]


def test_the_list_of_test_images_is_the_tools():
    assert len(TEST_IMAGES) >= 4 and [(a.decode(), b) for a, b in fu.TEST_IMAGES] == [tuple(r) for r in TEST_IMAGES]


@pytest.mark.parametrize("text, what", TEST_IMAGES)
def test_test_images_refused(text, what):
    """They install by probe only: never sent as an update. The same file with the text broken is taken."""
    ok, _, errs, _ = fu.check_image(image(4096) + text.encode() + b"\0")
    assert not ok and errs == ["this is " + what]
    assert fu.check_image(image(4096) + text.replace("TEST", "TOST").encode() + b"\0")[0]


def test_vu_bench_image_refused():
    """The bench-only V/UHF image (firmware-pmr171-vubench) installs by probe only: never sent as an update."""
    ok, _, errs, _ = fu.check_image(image(4096) + b"PMR171 VUHF BENCH TEST IMAGE\0")
    assert not ok and errs == ["this is the V/UHF bench image: it keys 2 m and 70 cm on one bench only, never a release"]


# ---- the whole update: the order, the window, the restart and its check ----
def test_update_in_order():
    radio, u, said = setup(held=(1, 3))
    img = image()
    u.prepare(img)
    link = u.connect()
    data, sectors = u.backup()
    assert sectors == [1, 3] and data[:SECTOR] == bytes([1]) * SECTOR and data[SECTOR:2 * SECTOR] == b"\xff" * SECTOR
    r = u.write(u.resumable(link))
    assert r["release"] == "1.5.1" and r["checked"] == "read back from the radio" and r["matches"]
    assert written(radio, img) and radio.opens == 3          # the app, the writer, the new app
    log = radio.log
    first = lambda mode, m: next(i for i, x in enumerate(log) if x == (mode, m))
    assert log[:3] == [("app", T.HELLO), ("app", T.CONTROL), ("app", T.UPDATE_GET)]
    assert max(i for i, x in enumerate(log) if x[1] == T.FLASH_READ) < first("app", T.UPDATE_BEGIN)
    assert first("app", T.UPDATE_BEGIN) < first("writer", T.HELLO) < first("writer", T.UPDATE_CHUNK)
    assert ("writer", T.CONTROL) not in log
    assert max(i for i, x in enumerate(log) if x[1] == T.UPDATE_CHUNK) < first("writer", T.UPDATE_END)
    assert log[-1] == ("app", T.UPDATE_GET) and log.index(("app", T.HELLO), first("writer", T.UPDATE_END)) > 0
    assert said[0] == fu.ASK_ON_RADIO and said.count(fu.ASK_ON_RADIO) == 1   # once: not again after the end
    assert any(s.startswith("the radio shows the update notice") for s in said)
    assert radio.chunks == sorted(set(radio.chunks))         # each chunk once, in order


@pytest.mark.parametrize("bt,win", [(False, 16), (True, 4)])
def test_window(bt, win):
    radio, u, _ = setup(bluetooth=bt)
    run_update(u, image())
    assert radio.max_pending == win


def test_bad_crc_resent_from_the_acks_offset():
    radio, u, _ = setup()
    radio.bad_crc = {992 * 5: 1}
    run_update(u, image())
    assert radio.chunks.count(992 * 5) == 2 and written(radio, image())


def test_lost_chunk_not_the_next_offset_resent():
    radio, u, _ = setup()
    radio.lose = {992 * 3}
    run_update(u, image())
    assert radio.chunks.count(992 * 3) == 1 and radio.chunks.count(992 * 4) == 2 and written(radio, image())


def test_five_tries_at_one_offset_stop():
    radio, u, _ = setup()
    radio.bad_crc = {992 * 7: 99}
    with pytest.raises(fu.UpdateError, match="after 5 tries") as e:
        run_update(u, image())
    assert e.value.kind == "waiting" and radio.chunks.count(992 * 7) == 5


def test_cable_pulled_resumes_at_the_radios_next_offset():
    radio, u, said = setup()
    radio.drop_at = {992 * 20}
    r = run_update(u, image())
    assert r["release"] == "1.5.1" and written(radio, image())
    assert radio.chunks.count(0) == 1 and radio.chunks.count(992 * 20) == 1 and radio.opens == 4
    assert "the link went: waiting for the radio to come back" in said


def test_run_again_after_the_tool_stopped_carries_on():
    radio, u, _ = setup()
    radio.drop_at = {992 * 20}
    u.ack_s = 0.5
    u.link_s = 1.0                                           # the radio stays away longer than this: the tool stops
    with pytest.raises(fu.UpdateError, match="didn't come back") as e:
        run_update(u, image())
    assert e.value.kind == "waiting"
    radio2_said = []
    u2 = fu.Updater(radio.open, radio2_said.append, radio.clock)
    begins = sum(x[1] == T.UPDATE_BEGIN for x in radio.log)
    run_update(u2, image())
    assert sum(x[1] == T.UPDATE_BEGIN for x in radio.log) == begins and radio.chunks.count(0) == 1
    assert written(radio, image())


# ---- each refusal in plain words ----
@pytest.mark.parametrize("reason", range(1, 9))
def test_refusals(reason):
    radio, u, _ = setup(refuse=reason)
    with pytest.raises(fu.UpdateError) as e:
        run_update(u, image())
    assert e.value.kind == "refused" and str(e.value) == "The radio said no: " + fu.REASON[reason] + "."
    assert not radio.chunks


def test_nothing_pressed_refused_after_the_window():
    radio, u, said = setup(press_s=None)
    with pytest.raises(fu.UpdateError, match="didn't go ahead"):
        run_update(u, image())
    assert radio.clock.t >= 45 and said.count(said[-1]) == 1 and "update notice" in said[-1]


@pytest.mark.parametrize("accept, words", [(False, "The radio said no"), (None, "Nobody answered")])
def test_control_refused_or_unanswered_on_the_radio(accept, words):
    radio, u, said = setup(accept=accept)
    with pytest.raises(fu.UpdateError, match=words) as e:
        run_update(u, image())
    assert e.value.kind == "refused" and said == [fu.ASK_ON_RADIO]
    assert not any(m in (T.FLASH_READ, T.UPDATE_BEGIN) for _, m in radio.log)
    pings = [t for t, (_, m) in zip(range(len(radio.log)), radio.log) if m == T.PING]
    assert len(pings) >= (40 if accept is None else 0)      # the session kept alive while the radio asks


def test_writer_check_failed_stops():
    radio, u, _ = setup()
    radio.corrupt = True
    with pytest.raises(fu.UpdateError, match="didn't arrive whole") as e:
        run_update(u, image())
    assert e.value.kind == "stopped"


def test_after_the_writer_failed_the_same_command_begins_again():
    radio, u, _ = setup()
    radio.corrupt = True
    with pytest.raises(fu.UpdateError, match="stopped"):
        run_update(u, image())
    radio.corrupt, radio.begin = False, None
    link = u.link or u.connect()
    assert u.failed(link) and not u.resumable(link)
    assert u.write(u.resumable(link))["matches"] and radio.begin is not None and written(radio, image())


def test_bad_image_refused_before_the_radio():
    radio, u, _ = setup()
    with pytest.raises(fu.UpdateError, match="can't be written"):
        u.prepare(b"\0" * 64)
    assert radio.opens == 0


def test_hash_mismatch_after_restart():
    radio, u, _ = setup()
    orig = radio.become_new_app

    def flipped():
        orig()
        radio.flash[100] ^= 1
    radio.become_new_app = flipped
    with pytest.raises(fu.UpdateError, match="doesn't match") as e:
        run_update(u, image())
    assert e.value.kind == "check"


# ---- bit 28 and --force ----
def test_no_bit28_refused_and_force_goes_on():
    radio, u, _ = setup(caps=0)
    with pytest.raises(fu.UpdateError, match="bit 28"):
        run_update(u, image())
    assert not any(x[1] == T.UPDATE_BEGIN for x in radio.log)
    radio, u, _ = setup(caps=0, force=True)
    assert run_update(u, image())["release"] == "1.5.1"


# ---- the command line ----
@pytest.fixture
def fake_cli(monkeypatch):
    box = {}

    def make(a):
        radio, u, _ = setup(held=(1, 2), force=a.force, **box.get("kw", {}))
        u.say = print
        box["radio"] = radio
        return u
    monkeypatch.setattr(cli, "_fw_updater", make)
    return box


def test_cli_backup_skips_blank_sectors_and_never_overwrites(fake_cli, tmp_path, capsys):
    f = tmp_path / "b.bin"
    assert cli.main(["fw", "backup", str(f)]) == 0
    data = f.read_bytes()
    reads = [x for x in fake_cli["radio"].log if x[1] == T.FLASH_READ]
    assert len(data) == fu.APP_END - fu.APP_BASE and data[2 * SECTOR:] == b"\xff" * (fu.APP_END - fu.APP_BASE - 2 * SECTOR)   # the backup: sectors 1-9
    assert len(reads) == -(-2 * SECTOR // 1020)               # sectors 1 and 2 only, 1020 bytes a read
    assert hashlib.sha256(data).hexdigest() in capsys.readouterr().out
    assert cli.main(["fw", "backup", str(f)]) == 1 and "exists" in capsys.readouterr().err
    assert f.read_bytes() == data


def test_cli_update_with_backup_and_release(fake_cli, tmp_path, capsys):
    img = tmp_path / "fw.bin"
    img.write_bytes(image())
    assert cli.main(["fw", "update", str(img), "--backup", str(tmp_path / "pre.bin"), "--release", "1.5.1"]) == 0
    out = capsys.readouterr().out
    assert (tmp_path / "pre.bin").exists() and "updated: the radio runs 1.5.1" in out and "read back" in out
    assert cli.main(["fw", "update", str(img), "--no-backup", "--release", "other"]) == 1
    assert "isn't other" in capsys.readouterr().err


def test_cli_model_mark(fake_cli, tmp_path, capsys, monkeypatch):
    img, b = tmp_path / "fw.bin", bytearray(image())
    asked = []

    def answer(words):
        def _input(q):
            asked.append(q)
            if words is None:
                raise EOFError
            return words
        monkeypatch.setattr("builtins.input", _input)
    struct.pack_into("<I", b, 28, 0x4D504F00)                # a mark that names no model: another radio's
    img.write_bytes(bytes(b))
    answer("yes")
    assert cli.main(["fw", "update", str(img), "--no-backup", "--unmarked"]) == 1 and not asked
    assert "not for this radio" in capsys.readouterr().err
    struct.pack_into("<I", b, 28, 0)
    img.write_bytes(bytes(b))
    for words in ("no", "", None):
        answer(words)
        assert cli.main(["fw", "update", str(img), "--no-backup"]) == 1
        r = capsys.readouterr()
        assert "doesn't say which model" in r.out and "nothing was written" in r.err
    assert len(asked) == 3
    answer("yes")
    assert cli.main(["fw", "update", str(img), "--no-backup"]) == 0 and len(asked) == 4
    assert cli.main(["fw", "update", str(img), "--no-backup", "--unmarked"]) == 0 and len(asked) == 4


def laid(words, at=0x2A8):
    b = bytearray(image())
    struct.pack_into("<4I", b, at, *words)
    return bytes(b)


OLDER, NEWER = (0x08140000, 0x08180000, 0x08140000, 0x081C0000), (0x08180000, 0x081C0000, 0x08180000, 0x081C0000)


def test_store_start_finds_the_layout_table_and_nothing_like_it():
    assert fu.store_start(laid(OLDER)) == fu.store_start(laid(OLDER, 0x2B8)) == 0x08140000
    assert fu.store_start(laid(NEWER)) == 0x08180000 and fu.store_start(image()) is None
    for w in ((0x08140000, 0x08160000, 0x08140000, 0x08180000), (0x08140000, 0x08180000, 0x08120000, 0x081C0000),
              (0x08140010, 0x08180000, 0x08140000, 0x081C0000), (0x08180000, 0x08180000, 0x08140000, 0x081C0000),
              (0x08140000, 0x081C0000, 0x08180000, 0x081C0000)):
        assert fu.store_start(laid(w)) is None, w
    assert fu.store_start(laid(OLDER, 0x2AA)) is None and fu.store_start(laid(OLDER)[0x2A8:0x2B8]) == 0x08140000


def test_the_older_store_words_are_the_apps():
    js = (pathlib.Path(__file__).parents[2] / "web" / "fwimage.js").read_text()
    fn = js[js.index("function storeAsk("):]
    for state in ("shut", True):                             # the two questions, in the function's order
        text = "".join(re.findall(r"'((?:[^'\\\n]|\\.)*)'", fn[fn.index("return 'This"):fn.index("?';") + 2])).replace("\\'", "'")
        assert text == fu.store_ask(laid(OLDER), state) + " Write the older firmware?"
        assert ("Nothing is erased" in text) == (state is True)
        fn = fn[fn.index("?';") + 2:]


def test_cli_asks_when_the_new_store_is_shut_or_the_updater_runs(fake_cli, tmp_path, capsys, monkeypatch):   # store-next-7
    img, asked = tmp_path / "fw.bin", []
    monkeypatch.setattr("builtins.input", lambda q: asked.append(q) or "no")
    img.write_bytes(laid(OLDER))
    assert CAP2_STORE == 1 << 4
    fake_cli["kw"] = {"caps": CAP_UPDATE, "caps2": CAP2_DIAG | CAP2_STORE}
    assert cli.main(["fw", "update", str(img), "--no-backup"]) == 1
    out = capsys.readouterr().out
    assert len(asked) == 1 and not written(fake_cli["radio"], laid(OLDER))
    assert T.UPDATE_BEGIN not in [t for _, t in fake_cli["radio"].log]
    assert "It may also erase the settings, keys and channels" in out and "Nothing is erased" not in out
    img.write_bytes(laid(NEWER))
    assert cli.main(["fw", "update", str(img), "--no-backup"]) == 0 and len(asked) == 1
    img.write_bytes(laid(OLDER))
    fake_cli["kw"] = {"caps": CAP_UPDATE, "caps2": CAP2_DIAG}
    assert cli.main(["fw", "update", str(img), "--no-backup"]) == 0 and len(asked) == 1
    assert fu.store_here({"caps": CAP_UPDATE, "release": fu.UPDATER}) == "shut"
    assert fu.store_here({"caps": CAP_UPDATE | CAP_CHS2, "caps2": CAP2_STORE}) is True
    assert fu.store_here({"caps": CAP_UPDATE, "release": "1.5.0"}) is False


def test_cli_asks_before_an_older_store_over_the_new_one(fake_cli, tmp_path, capsys, monkeypatch):
    img, asked, reply = tmp_path / "fw.bin", [], []

    def answer(q):
        asked.append(q)
        if reply[0] is None:
            raise EOFError
        return reply[0]
    monkeypatch.setattr("builtins.input", answer)

    def run(data, caps, *more):
        img.write_bytes(data)
        fake_cli["kw"] = {"caps": caps}
        asked.clear()
        code = cli.main(["fw", "update", str(img), "--no-backup", *more])
        return code, capsys.readouterr(), written(fake_cli["radio"], data)
    new = CAP_UPDATE | CAP_CHS2
    for words in ("no", "", None):
        reply[:] = [words]
        code, r, wrote = run(laid(OLDER), new)
        assert code == 1 and len(asked) == 1 and not wrote
        assert "check TX lock after it" in r.out and "nothing was written (--allow-older-image" in r.err
        assert T.UPDATE_BEGIN not in [t for _, t in fake_cli["radio"].log]
    reply[:] = ["yes"]
    code, r, wrote = run(laid(OLDER), new)
    assert code == 0 and len(asked) == 1 and wrote
    code, r, wrote = run(laid(OLDER), new, "--allow-older-image")
    assert code == 0 and not asked and wrote and "check TX lock after it" in r.out
    for data, caps in ((laid(NEWER), new), (image(), new), (laid(OLDER), CAP_UPDATE)):
        code, r, wrote = run(data, caps)
        assert code == 0 and not asked and wrote and "older" not in r.out, r.out


def test_cli_update_refusal_words(fake_cli, tmp_path, capsys):
    fake_cli["kw"] = {"caps": 0}
    img = tmp_path / "fw.bin"
    img.write_bytes(image())
    assert cli.main(["fw", "update", str(img), "--no-backup"]) == 1
    assert "--force skips this check, for the device runs only" in capsys.readouterr().err
    fake_cli["kw"] = {"refuse": 4}
    assert cli.main(["fw", "update", str(img), "--no-backup"]) == 1
    assert "battery is too low" in capsys.readouterr().err


def test_cli_status(fake_cli, capsys):
    assert cli.main(["fw", "status", "--hash", "64"]) == 0
    out = capsys.readouterr().out
    assert "state    : idle" in out and "held     : sectors 1, 2" in out
    assert hashlib.sha256(bytes([1]) * 64).hexdigest() in out and "1.5.0, serial update yes" in out


@pytest.mark.parametrize("caps,line", [(CAP_UPDATE | CAP_CHS2, "store    : CHS2\n"),
                                       (CAP_UPDATE, "store    : older layout (bit 30 unset)\n")])
def test_cli_status_names_the_store(fake_cli, capsys, caps, line):   # store-v3-2: HELLO_ACK bit 30
    assert CAP_CHS2 == 1 << 30
    fake_cli["kw"] = {"caps": caps}
    assert cli.main(["fw", "status"]) == 0
    assert line in capsys.readouterr().out


def test_cli_help_names_the_three_commands_and_force(capsys):
    with pytest.raises(SystemExit):
        cli.main(["fw", "--help"])
    out = capsys.readouterr().out
    assert all(c in out for c in ("backup", "update", "status"))
    with pytest.raises(SystemExit):
        cli.main(["fw", "update", "--help"])
    assert "device runs only" in capsys.readouterr().out


def test_status_asks_no_control():
    radio, u, said = setup(accept=None)
    radio_info, st = u.status()
    assert st["state"] == 0 and said == [] and not any(m == T.CONTROL for _, m in radio.log)


def test_backup_reads_all_when_the_app_says_none_held():
    radio, u, said = setup()
    radio.held = 0                                           # test.3's app answered UPDATE_GET with held 0
    data, sectors = u.backup()
    assert sectors == list(range(1, 10))


def test_a_radio_in_rescue_takes_the_update_with_no_backup_and_no_question(fake_cli, tmp_path, capsys, monkeypatch):
    """boot-rescue: three starts that didn't finish, so the radio opened its writer by itself: idle, nothing begun."""
    make = cli._fw_updater

    def rescued(a):
        u = make(a)
        fake_cli["radio"].mode, fake_cli["radio"].release = "writer", fu.UPDATER
        return u
    monkeypatch.setattr(cli, "_fw_updater", rescued)
    img = tmp_path / "fw.bin"
    img.write_bytes(image())
    assert cli.main(["fw", "update", str(img), "--backup", str(tmp_path / "pre.bin"), "--release", "1.5.1"]) == 0
    radio, out = fake_cli["radio"], capsys.readouterr().out
    assert "updated: the radio runs 1.5.1" in out and written(radio, image())
    assert not (tmp_path / "pre.bin").exists() and "5 s" not in out
    assert T.CONTROL not in [t for mode, t in radio.log if mode == "writer"]


@pytest.mark.parametrize("named", [False, True])
def test_after_a_crash_the_update_starts_with_no_backup(named, fake_cli, tmp_path, capsys, monkeypatch):
    """review-361 M1: a firmware that crashes may not last a backup; one asked for by name is still taken."""
    from pmr171 import diag
    monkeypatch.setattr(diag, "crashed", lambda u: "a crash")
    monkeypatch.chdir(tmp_path)
    img = tmp_path / "fw.bin"
    img.write_bytes(image())
    args = ["fw", "update", str(img), "--release", "1.5.1"] + (["--backup", str(tmp_path / "pre.bin")] if named else [])
    assert cli.main(args) == 0
    out = capsys.readouterr().out
    assert "updated: the radio runs 1.5.1" in out and written(fake_cli["radio"], image())
    assert ("last start ended in a crash: no backup, the update starts now" in out) != named
    assert [p.name for p in sorted(tmp_path.glob("p*.bin"))] == (["pre.bin"] if named else [])


# ---- layout-11: an image past sector 9 goes only where nothing is left in sectors 10-11 (bits 31 and 30, or the updater's look) ----
def begins(radio):
    return sum(x[1] == T.UPDATE_BEGIN for x in radio.log)


BIG = 9 * SECTOR + 4096


@pytest.mark.parametrize("caps,words", [(CAP_UPDATE, "too big for the one on the radio"), (CAP_UPDATE | CAP_CHS2, "too big for the one on the radio"),
                                        (CAP_UPDATE | CAP_UPD11, "may still keep its settings and keys.*Reset store")])
def test_layout11_past_sector_9_refused(caps, words):
    big = image(BIG)
    assert fu.check_image(big)[0] and not fu.check_image(big, fu.APP_END)[0] and not fu.check_image(image(11 * SECTOR + 32))[0]
    radio, u, _ = setup(caps=caps)
    with pytest.raises(fu.UpdateError, match=words + ".*Nothing was written") as e:
        run_update(u, big)
    assert e.value.kind == "refused" and begins(radio) == 0


def test_layout11_past_sector_9_written_once_moved():
    radio, u, _ = setup(caps=CAP_UPDATE | CAP_CHS2 | CAP_UPD11)
    assert run_update(u, image(BIG))["release"] == "1.5.1" and written(radio, image(BIG))


def test_layout11_every_radio_takes_an_image_in_1_to_9():
    for caps in (0, CAP_UPDATE, CAP_UPDATE | CAP_UPD11):
        assert fu.radio_refusal(image(9 * SECTOR), {"caps": caps}) == ""


def test_layout11_the_updater_looks_for_itself():
    """In the updater there is no bit 30; with bit 31 the radio's own look decides, without it its writer stops at sector 9."""
    big = image(BIG)
    assert fu.radio_refusal(big, {"caps": CAP_UPDATE | CAP_UPD11, "release": fu.UPDATER}) == ""
    assert "too big" in fu.radio_refusal(big, {"caps": CAP_UPDATE, "release": fu.UPDATER})
    assert "1.0-beta1-test.13 or older" in fu.KEPT and "start it once" in fu.KEPT


def test_layout11_backup_reads_1_to_11_with_bit31():
    radio, u, _ = setup(caps=CAP_UPDATE | CAP_UPD11, held=(1, 11))
    buf, secs = u.backup()
    assert len(buf) == 11 * SECTOR and secs == [1, 11] and buf[10 * SECTOR:] == bytes([11]) * SECTOR
    radio, u, _ = setup(caps=CAP_UPDATE, held=(1, 11))
    buf, secs = u.backup()
    assert len(buf) == 9 * SECTOR and secs == [1]


@pytest.mark.parametrize("held,secs", [((1, 2), [1, 2]), ((), list(range(1, 10)))])   # none held: all read, 10-11 blank
def test_layout11_backup_with_10_and_11_blank_keeps_the_size_every_release_reads(held, secs):
    radio, u, _ = setup(caps=CAP_UPDATE | CAP_CHS2 | CAP_UPD11, held=held)
    buf, got = u.backup()
    assert len(buf) == fu.APP_END - fu.APP_BASE and got == secs and bytes(buf) == bytes(radio.flash[:9 * SECTOR])


def test_layout11_a_file_with_only_part_of_a_firmware_is_refused():
    big, blank = image(9 * SECTOR + 4096), b"\xff"
    for part, why in ((big[:9 * SECTOR], "only part of it"), (big[:9 * SECTOR] + blank * 2 * SECTOR, "gave sectors 10-11 as blank")):
        radio, u, _ = setup(caps=CAP_UPDATE | CAP_CHS2 | CAP_UPD11)
        with pytest.raises(fu.UpdateError, match="can't be written: .*" + why) as e:
            run_update(u, part)
        assert e.value.kind == "refused" and begins(radio) == 0
    for whole in (big + blank * (11 * SECTOR - len(big)), big[:9 * SECTOR - 32] + blank * 32, big[:9 * SECTOR - 32] + blank * (2 * SECTOR + 32)):
        setup()[1].prepare(whole)


# ---- back to the stock firmware: made-up files, never the maker's, in a list of the test's own: one of V3.7.7's size,
# which reaches sector 11, and a small one for V3.7.2, so the tests stay quick ----
def stock_file(n, seed=5):
    b = bytearray((i * 13 + seed) & 0xFF for i in range(256)) * (n // 256 + 1)
    struct.pack_into("<II", b, 0, 0x24080000, fu.APP_BASE + 0x401)
    return bytes(b[:n])


S372, S377 = stock_file(140000), stock_file(1369200, 6)


@pytest.fixture
def listed(monkeypatch):
    monkeypatch.setattr(fu, "STOCK_KNOWN", tuple((6, name, len(b), hashlib.sha256(b).hexdigest())
                                                 for name, b in (("made-up V3.7.2", S372), ("made-up V3.7.7", S377))))


def test_the_stock_list_is_the_apps():
    js = (pathlib.Path(__file__).parents[2] / "web" / "stockimage.js").read_text()
    part = js[js.index("const KNOWN = "):js.index("]);", js.index("const KNOWN = "))]
    rows = re.findall(r"model: PMR171, name: '([^']+)', size: (\d+),\s*sha256: '([0-9a-f]{64})'", part)
    assert len(rows) == 3 == part.count("model:")
    assert fu.STOCK_KNOWN == tuple((6, n, int(z), h) for n, z, h in rows)
    assert "const PMR171 = 6;" in js and "STOCK_LAST = Object.freeze({ [PMR171]: 11 })" in js and fu.STOCK_LAST == {6: 11}


def test_stock_match_and_the_last_sector(listed):
    assert fu.stock_match(S377) == (6, "made-up V3.7.7", S377)
    assert fu.stock_match(S372 + b"\xff" * (9 * SECTOR - len(S372)))[1] == "made-up V3.7.2"     # a copy of sectors 1-9
    assert fu.stock_match(b"\0" * SECTOR + S372 + b"\xff" * (fu.DUMP - SECTOR - len(S372)))[2] == S372   # a whole flash read
    assert fu.stock_match(S372[:-1]) is None and fu.stock_match(S372[:-1] + bytes([S372[-1] ^ 1])) is None and fu.stock_match(image()) is None
    assert not fu.check_image(S377, fu.APP_END)[0] and "past sector 9" in fu.check_image(S377, fu.APP_END)[2][0]
    assert fu.check_image(S377, fu.stock_end(6))[0] and fu.stock_end(6) == 0x08180000 and fu.stock_end(3) == fu.APP_END
    over = fu.check_image(stock_file(11 * SECTOR + 32), fu.stock_end(6))
    assert not over[0] and "past sector 11" in over[2][0]


def cli_stock(box, tmp_path, monkeypatch, data, answers, *more, **kw):
    """`fw update` with a stock file; answers to its questions in order (None: no terminal). (exit, radio, questions)"""
    f, asked = tmp_path / "FW-NEW.bin", []
    f.write_bytes(data)
    left = list(answers)

    def _input(q):
        asked.append(q)
        if left[0] is None:
            raise EOFError
        return left.pop(0)
    monkeypatch.setattr("builtins.input", _input)
    after = {k: kw.pop(k) for k in ("stock", "checking_first", "miss_done") if k in kw}
    make = cli._fw_updater

    def made(a):
        u = make(a)
        for k, v in {"stock": True, **after}.items():
            setattr(box["radio"], k, v)
        return u
    box["kw"] = {k: v for k, v in kw.items()}
    with monkeypatch.context() as m:
        m.setattr(cli, "_fw_updater", made)
        r = cli.main(["fw", "update", str(f), "--no-backup", *more])
    return r, box["radio"], asked


def test_cli_stock_asks_then_writes_with_the_flag(listed, fake_cli, tmp_path, capsys, monkeypatch):
    for data, answers, more, flags, says in (
            (S372, ["", "yes"], (), 1, "keys stay on the radio"),
            (S377, ["yes", "yes"], (), 3, "are erased"),
            (S372, ["yes"], ("--erase-openpmr",), 3, "are erased"),
            (S377, [], ("--to-stock",), 1, "those are erased without --erase-openpmr too"),
            (S372, [], ("--to-stock", "--erase-openpmr"), 3, "are erased")):
        r, radio, asked = cli_stock(fake_cli, tmp_path, monkeypatch, data, answers, *more)
        out = capsys.readouterr().out
        assert r == 0 and says in out and "written: the radio restarts into made-up V3.7." in out and len(asked) == len(answers)
        assert radio.begin["flags"] == flags and radio.begin["model"] == 6 and "press ▶" in out
        padded = data + b"\xff" * (-len(data) % 32)
        assert bytes(radio.flash[:len(padded)]) == padded and radio.begin["size"] == len(padded)
        assert radio.to_stock == 0, "nothing sent to the stock firmware"


def test_cli_stock_a_no_writes_nothing(listed, fake_cli, tmp_path, capsys, monkeypatch):
    for answers in (["", ""], ["", "no"], ["yes", "no"], [None]):
        r, radio, _ = cli_stock(fake_cli, tmp_path, monkeypatch, S372, answers)
        assert r == 1 and radio.begin is None and "nothing was written" in capsys.readouterr().err
    for more in ("--to-stock", "--erase-openpmr"):           # a file it doesn't know as stock
        r, radio, asked = cli_stock(fake_cli, tmp_path, monkeypatch, image(), [], more)
        assert r == 1 and not asked and "isn't a stock firmware file this tool knows" in capsys.readouterr().err


def test_cli_stock_keeps_the_new_stores_words(listed, fake_cli, tmp_path, capsys, monkeypatch):
    r, _, _ = cli_stock(fake_cli, tmp_path, monkeypatch, S377, [], "--to-stock", caps=CAP_UPDATE | CAP_CHS2, press_s=None)
    assert r == 1 and "keys stay on the radio" in capsys.readouterr().out


def test_cli_stock_ends_well_and_leaves_the_port_alone(listed, fake_cli, tmp_path, capsys, monkeypatch):
    r, radio, _ = cli_stock(fake_cli, tmp_path, monkeypatch, S372, [], "--to-stock", checking_first=True)
    assert r == 0 and "written: the radio restarts" in capsys.readouterr().out and radio.opens == 2 and radio.to_stock == 0
    r, radio, _ = cli_stock(fake_cli, tmp_path, monkeypatch, S372, [], "--to-stock", miss_done=True)
    err = capsys.readouterr().err
    assert r == 1 and "it is done" in err and "WAITING FOR THE APP" in err and radio.opens == 2 and radio.to_stock == 0


def test_cli_stock_refusals(listed, fake_cli, tmp_path, capsys, monkeypatch):
    for kw, says, never in (({"refuse": 5}, "couldn't confirm it is a PMR-171", "another model"),
                            ({"refuse": 6}, "doesn't know this file as a stock release", "part-way"),
                            ({"press_s": None}, "didn't go ahead", "part-way")):
        r, _, _ = cli_stock(fake_cli, tmp_path, monkeypatch, S372, [], "--to-stock", **kw)
        err = capsys.readouterr().err
        assert r == 1 and says in err and never not in err
    st = {"state": fu.REFUSED, "reason": 6, "size": 1127552}
    assert "part-way through another file" in fu.stock_words(st, False, True) and "Start OpenPMR" not in fu.stock_words(st, False, True)
    assert "may be gone" in fu.stock_words({**st, "reason": 7}, True, False)
    assert "may be gone" not in fu.stock_words({**st, "reason": 7}, False, False)
    assert "cancelled on the radio" in fu.stock_words({**st, "state": fu.IDLE}, False, False)


def test_layout11_refusals_are_not_for_a_stock_file(monkeypatch):   # L4
    j = {"image": stock_file(1369200), "stock": "V3.7.7", "erase": False, "size": 1369200, "sha": bytes(32), "model": 6}
    asked = []

    class Link:
        release, radio = "OpenPMR", {"caps": CAP_UPDATE, "model": 6}

        def request(self, t, f, reply):
            asked.append(f)
            return {"state": fu.REFUSED, "reason": 6, "size": 0}
    _, u, _ = setup()
    monkeypatch.setattr(u, "check_model", lambda link: "")
    for stock in (True, False):
        u.job = {**j, "stock": j["stock"] if stock else ""}
        with pytest.raises(fu.UpdateError) as e:
            u.begin(Link())
        assert ("too big for the one on the radio" in str(e.value)) is not stock and len(asked) == 1
        if stock:
            assert "doesn't know this file as a stock release" in str(e.value) and "test.13" not in str(e.value)


def test_words_after_failed_and_after_a_cut_with_the_erase():
    st = {"state": fu.FAILED, "reason": 8, "size": 0}
    for f in (fu.state_words(st), fu.stock_words(st, True, True)):
        assert "Leave the radio on and don't take its battery out" in f and "Run the same command again" in f
    low = {"state": fu.REFUSED, "reason": 4, "size": 0}
    for f in (fu.state_words(low, True), fu.stock_words(low, False, True)):
        assert "12 V power to its DC input (not the charger jack)" in f and "Leave the radio on" in f and "harge it" not in f
    assert "Charge it" in fu.state_words(low, False)
    idle = {"state": fu.IDLE, "reason": 0, "size": 0}
    assert "may already be erased" in fu.stock_words(idle, True, False) and "Nothing changed" not in fu.stock_words(idle, True, False)
    assert "Nothing changed" in fu.stock_words(idle, False, False)
    # after a cut with the erase asked for, an older layout's settings can come back: said before the start and after
    old = "old settings and keys from an earlier"
    assert old in fu.stock_ask(1000, True, True) and "TX lock as it was then" in fu.stock_ask(1000, True, True)
    assert old not in fu.stock_ask(1000, False, True) + fu.stock_ask(1369200, False, False)
    assert old in fu.stock_words(idle, True, False) and "gone or old" in fu.stock_words(idle, True, False)
    assert old in fu.stock_words({**low, "reason": 7}, True, False) and old not in fu.stock_words(idle, False, False)
    for reason in (5, 6):
        assert "may already be erased" in fu.stock_words({**low, "reason": reason}, True, False)
        assert "may already be erased" not in fu.stock_words({**low, "reason": reason}, False, False)


def test_the_updater_refuses_a_stock_file_it_never_held(listed):
    radio, u, _ = setup()
    radio.mode, radio.release, radio.refuse, radio.held_size = "writer", fu.UPDATER, 6, 1127552
    with pytest.raises(fu.UpdateError, match="part-way through another file"):
        run_update(u, S377)


def test_a_stock_file_for_another_model_is_refused(listed, monkeypatch):
    radio, u, _ = setup()
    monkeypatch.setattr(fu, "STOCK_KNOWN", ((3, "made-up TBR-119", len(S372), hashlib.sha256(S372).hexdigest()),))
    with pytest.raises(fu.UpdateError, match="for another model of radio"):
        run_update(u, S372)
    assert radio.begin is None
