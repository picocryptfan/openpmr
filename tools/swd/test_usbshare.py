"""tools/swd/usbshare.py: a program at the radio's port and readers of its memory beside it, against a stand-in radio on a
pseudo-terminal; the openocd of tools/swd/usb-bin; usbwhich.py. No USB device, serial port or probe is opened."""
import os
import random
import signal
import socket
import struct
import subprocess
import sys
import threading
import time

import pytest

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from test_run import Rig, app, diag_mem, diag_rig, symbol_rig  # noqa: E402
from test_usbpeek import M, Radio, T, rx  # noqa: E402

import usbshare as S  # noqa: E402

HERE = os.path.dirname(os.path.abspath(__file__))
SHIM = os.path.join(HERE, "usb-bin", "openocd")
CFG = ["-f", "interface/stlink.cfg", "-c", "set DUAL_BANK 1", "-f", "target/stm32h7x.cfg", "-c", "gdb_port disabled",
       "-c", "tcl_port disabled", "-c", "telnet_port disabled", "-c", "init"]


class Busy(Radio):
    """The stand-in radio with a program's own traffic: STATE_GET answered, a push (0x7E) all the time, bytes of CAT echoed."""
    push = True

    def answer(self, t, p):
        if t == T.STATE_GET:
            return T.STATE, b"\x11" * 14
        if t == M.PEEK and self.peek and any(struct.unpack_from("<H", p, i + 4)[0] % 4 or struct.unpack_from("<I", p, i)[0] % 4
                                             for i in range(0, len(p), 6)):
            out = b""
            for i in range(0, len(p), 6):
                a, n = struct.unpack_from("<IH", p, i)
                out += p[i:i + 6] + bytes(struct.pack("<I", self.word(x & ~3))[x & 3] for x in range(a, a + n))
            return M.PEEK_DATA, out
        return super().answer(t, p)

    def serve(self):
        import select
        cut, n = S.Splitter(), 0
        while not self.stop:
            got = select.select([self.master], [], [], 0.01)[0]
            if self.push and any(t == T.HELLO for t, _ in self.got):
                n += 1
                os.write(self.master, rx.frame(0x7E, n & 0xFF, struct.pack("<I", n) + b"\xC3\x5A" * 5))
            for b, f in cut.feed(os.read(self.master, 4096) if got else b"", time.monotonic()):
                if f is None:
                    self.got.append(("raw", b))
                    os.write(self.master, b)
                    continue
                self.got.append((f[0], f[2]))
                a, q = self.answer(f[0], f[2])
                if a == T.ERROR:
                    q = q[:2] + bytes((f[1],)) + q[3:]
                if a is not None:
                    data = rx.frame(a, f[1], q)
                    k = random.randrange(len(data))
                    os.write(self.master, data[:k])              # in two parts, as USB packets come
                    time.sleep(0.001)
                    os.write(self.master, data[k:])


class Loop(threading.Thread):
    """A Share turned in a thread of the test's own"""

    def __init__(self, share):
        super().__init__(daemon=True)
        self.s, self.end, self.err = share, False, None

    def run(self):
        try:
            while not self.end:
                self.s.serve(self.s.step(0.02))
        except S.Lost as e:
            self.err = e


@pytest.fixture
def shared(tmp_path, monkeypatch):
    rig, made = Rig(tmp_path), []
    rig.mem["words"].update({"0x%08x" % (0x24001000 + 4 * i): 0x01020304 * (i + 1) & 0xFFFFFFFF for i in range(600)})

    def make(kind=Busy, **kw):
        r = kind(rig, app(100), **kw)
        s = S.Share(r.path, str(tmp_path))
        t = Loop(s)
        made.append((r, s, t))
        t.start()
        monkeypatch.setenv("OPENPMR_TEST_SHARE", s.sock)
        return r, s, t
    make.rig = rig
    yield make
    for r, s, t in made:
        t.end = True
        t.join(5)
        s.close()
        r.close()


def ocd(share, *cmds, **kw):
    return subprocess.run([sys.executable, SHIM] + CFG + [x for c in cmds for x in ("-c", c)] + ["-c", "shutdown"],
                          env=dict(os.environ, OPENPMR_SHARE=share), capture_output=True, text=True, timeout=60, **kw)


def program(path):
    import io
    port = S.U.RadioPort(path)
    link = S.U.Link(port, io.StringIO())
    return port, link


def test_splitter_gives_back_every_byte_and_every_frame():
    rnd = random.Random(7)
    for _ in range(200):
        want, stream = [], b""
        for _ in range(rnd.randrange(1, 12)):
            k = rnd.randrange(4)
            if k == 0:
                p = bytes(rnd.randrange(256) for _ in range(rnd.randrange(60)))
                stream += rx.frame(T.STATE, 5, p)
                want.append(p)
            elif k == 1:                                          # a CAT frame with a link frame's start in it
                d = b"\xC3\x5A\x04\x00" + bytes(rnd.randrange(256) for _ in range(rnd.randrange(20)))
                stream += b"\xA5" * 4 + bytes([len(d)]) + d
            elif k == 2:
                stream += rnd.choice((b"\xC3", b"\xA5", b"\x00\xA5\xA5", b"\xC3\x5A\xFF\xFF", b"abc"))
            else:
                bad = bytearray(rx.frame(T.STATE, 1, b"1234"))
                bad[-1] ^= 1
                stream += bad
        cut, out, i = S.Splitter(), [], 0
        while i < len(stream):
            n = rnd.randrange(1, 9)
            out += cut.feed(stream[i:i + n], 1.0)
            i += n
        out += cut.feed(b"", 9.0) + cut.feed(b"", 9.0)
        assert b"".join(b for b, _ in out) == stream
        frames = [f[2] for _, f in out if f]
        assert all(p in frames for p in want) or b"\xA5\xA5" in stream    # a stray sync byte may take a frame into the raw part


def test_reads_beside_a_program_disturb_nothing(shared):
    r, s, _ = shared()
    port, link = program(s.tty)
    ack = rx.hello(link, control=False)
    assert ack["max_payload"] == 1024
    outs, stop = [], threading.Event()

    def read():
        while not stop.is_set():
            outs.append(ocd(s.sock, "mdw 0x24001000 600", "mdb 0x24001003 5"))
    th = threading.Thread(target=read)
    th.start()
    for _ in range(60):
        assert link.request(T.STATE_GET, b"", {T.STATE}, 2.0)
        link.pump(0.02)
    stop.set()
    th.join(60)
    seen = [struct.unpack_from("<I", p)[0] for t, _, p in link.inbox if t == 0x7E and p[4:] == b"\xC3\x5A" * 5]
    assert seen == list(range(seen[0], seen[0] + len(seen))) and len(seen) > 50      # not one push lost or out of order
    assert not [t for t, _, _ in link.inbox if t in (M.PEEK_DATA, M.DIAG, T.ERROR)]  # and nothing of the reader's
    assert len(outs) > 1
    for p in outs:
        assert p.returncode == 0, p.stdout + p.stderr
        got = p.stdout.splitlines()
        assert len(got) == 76 and got[0].startswith("0x24001000: 01020304 02040608 ") and got[74].startswith("0x24001940: ")
        assert got[75] == "0x24001003: 01 08 06 04 02 "
    assert [t for t, _ in r.got].count(T.HELLO) == 1                                 # the readers used the program's session
    port.close()


def test_a_program_that_closes_its_port_closes_the_radios(shared):
    r, s, _ = shared()
    port, link = program(s.tty)
    rx.hello(link, control=False)
    first = s.radio
    port.close()
    end = time.monotonic() + 5
    while s.radio is first and time.monotonic() < end:
        time.sleep(0.02)
    assert s.radio is not first and s.ack is None
    assert ocd(s.sock, "mdw 0x24001000").stdout == "0x24001000: 01020304 \n"        # the readers' own session now
    assert [t for t, _ in r.got].count(T.HELLO) == 2
    port, link = program(s.tty)                                                      # and the program can come again
    assert rx.hello(link, control=False)["max_payload"] == 1024
    port.close()


def wait_for(what, secs=5):
    end = time.monotonic() + secs
    while not what() and time.monotonic() < end:
        time.sleep(0.005)
    return what()


def cat(*d):
    import binascii
    b = bytes((len(d) + 2,)) + bytes(d)
    return b"\xA5" * 4 + b + struct.pack(">H", binascii.crc_hqx(b, 0xFFFF))


CAT_ON, CAT_OFF, CAT_POLL = cat(7, 0), cat(7, 1), cat(0x0B)
FT_ON, FT_OFF, FT_POLL = b"\0\0\0\0\x08", b"\0\0\0\0\x88", b"\0\0\0\0\xF7"


@pytest.mark.parametrize("on, off, poll", [(CAT_ON, CAT_OFF, CAT_POLL), (FT_ON, FT_OFF, FT_POLL)])
def test_a_port_in_cat_use_is_not_shared(shared, capfd, on, off, poll):
    r, s, _ = shared()
    assert ocd(s.sock, "mdw 0x24001000").returncode == 0                             # a reader's session claims the port
    fd = os.open(s.tty, os.O_RDWR | os.O_NOCTTY)
    os.write(fd, poll)
    assert wait_for(lambda: s.cat)
    p = ocd(s.sock, "mdw 0x24001000")
    assert p.returncode == 1 and "a port in CAT use isn't shared" in p.stdout
    os.write(fd, on)
    time.sleep(0.1)
    os.write(fd, off)
    raw = lambda: b"".join(b for t, b in r.got if t == "raw")  # noqa: E731
    assert wait_for(lambda: raw() == off)                                            # the PTT off alone went on
    at = [t for t, _ in r.got]
    assert at.index("raw") > at.index(T.BYE) > max(k for k, t in enumerate(at) if t == T.HELLO)   # the session out of its way first
    os.write(fd, poll + on + off + poll)
    assert wait_for(lambda: raw() == off * 2)
    os.close(fd)
    assert capfd.readouterr().err.count("a port in CAT use isn't shared") == 1
    assert wait_for(lambda: not s.cat)
    assert ocd(s.sock, "mdw 0x24001000").returncode == 0                             # closed: the readers may again


def test_cat_that_cuts_off_a_readers_ask(shared):
    r, s, _ = shared()
    was = r.answer
    r.answer = lambda t, p: (None, b"") if t == M.PEEK else was(t, p)                 # the radio never answers it
    fd, out = os.open(s.tty, os.O_RDWR | os.O_NOCTTY), []
    th = threading.Thread(target=lambda: out.append(ocd(s.sock, "mdw 0x24001000")))
    th.start()
    assert wait_for(lambda: M.PEEK in [t for t, _ in r.got])
    t0 = time.monotonic()
    os.write(fd, CAT_OFF)
    assert wait_for(lambda: ("raw", CAT_OFF) in r.got, 1) and time.monotonic() - t0 < 0.5
    assert T.BYE in [t for t, _ in r.got]
    th.join(20)
    assert out[0].returncode == 1 and "CAT use" in out[0].stdout
    os.close(fd)


class Fast(Busy):
    """Pushes as a busy radio does, about 30 KB a second, and the time of each PTT."""
    push = False

    def __init__(self, *a, **kw):
        self.ptt = []
        super().__init__(*a, **kw)

    def answer(self, t, p):
        if t == T.PTT:
            self.ptt.append((time.monotonic(), p[0]))
            return None, b""
        return super().answer(t, p)

    def serve(self):
        def more():
            n = 0
            while not self.stop:
                if any(t == T.HELLO for t, _ in self.got):
                    n += 1
                    try:
                        os.write(self.master, rx.frame(0x7E, 1, struct.pack("<I", n) * 150))
                    except OSError:
                        return
                time.sleep(0.02)
        threading.Thread(target=more, daemon=True).start()
        super().serve()


def worst_off(r, fd, times=5):
    worst = 0
    for i in range(times):
        n, t0 = len(r.ptt), time.monotonic()
        os.write(fd, rx.frame(T.PTT, 2 + i, b"\0"))
        assert wait_for(lambda: len(r.ptt) > n, 25), "no PTT off in 25 s"
        worst = max(worst, r.ptt[n][0] - t0)
        time.sleep(0.2)
    return worst


@pytest.mark.parametrize("reads", [True, False])
def test_a_ptt_off_waits_for_no_reading(shared, reads, capfd):
    """review-stlink-free M1: 17.75 s late to a program that had stopped reading."""
    r, s, _ = shared(Fast)
    fd = os.open(s.tty, os.O_RDWR | os.O_NOCTTY | os.O_NONBLOCK)
    os.write(fd, rx.frame(T.HELLO, 1, b"\x01\x06\x00\x04\x01x"))
    dec, got = rx.Decoder(), []

    def read():
        try:
            for t, _, p in dec.feed(os.read(fd, 65536), 0):
                if t == 0x7E:
                    got.append(struct.unpack_from("<I", p)[0])
                    assert p == p[:4] * 150
        except BlockingIOError:
            pass
    end = time.monotonic() + (3 if reads else 8)
    while time.monotonic() < end:
        if reads:
            read()
        time.sleep(0.01)
    late = worst_off(r, fd)
    print("a PTT off reaches the radio after %.3f s at worst, reads=%s" % (late, reads))
    assert late < 0.1
    assert s.kept <= S.KEEP + 700
    if not reads:
        assert s.lost and "doesn't read" in capfd.readouterr().err
        t0 = time.monotonic()      # 3 s at least; a busy computer gets up to 25 for the same frames
        while time.monotonic() - t0 < 3 or (time.monotonic() - t0 < 25 and (len(got) <= 100 or s.out)):
            read()
            time.sleep(0.005)
        assert len(got) > 100 and got == sorted(set(got)) and got[-1] - got[0] >= len(got)   # whole frames in order, some gone
        assert not s.out and "bytes were dropped" in capfd.readouterr().err
    os.close(fd)


def test_a_ptt_off_waits_for_no_reader_of_the_memory(shared):
    """A reader at the socket that asks and never reads its answers."""
    r, s, _ = shared(Fast)
    fd = os.open(s.tty, os.O_RDWR | os.O_NOCTTY | os.O_NONBLOCK)
    c = socket.socket(socket.AF_UNIX, socket.SOCK_STREAM)
    c.connect(s.sock)
    c.setblocking(False)
    stop = threading.Event()

    def flood():
        while not stop.is_set():
            try:
                c.send(b'{"t": 1, "p": ""}\n' * 200)
            except BlockingIOError:
                time.sleep(0.001)
            except OSError:
                return
    th = threading.Thread(target=flood, daemon=True)
    th.start()
    time.sleep(3)
    late = worst_off(r, fd, 10)
    stop.set()
    th.join(5)
    c.close()
    os.close(fd)
    print("a PTT off reaches the radio after %.3f s at worst" % late)
    assert late < 0.1


def test_nothing_that_keys_goes_through(shared, capfd):
    r, s, _ = shared()
    port, link = program(s.tty)
    rx.hello(link, control=False)
    lock = S.TX_LOCK
    keys = [(T.PTT, b"\1"), (T.PTT, b"\1\0"), (T.TEXT_SEND, b"\1\1CQ"), (T.TEXT_SEND, b"\1\3TEST"), (T.FT8_SEND, b"\1\0\0\4"),
            (T.JS8_SEND, b"\3\0\4"), (T.JS8_SEND, b"\4\xFF\0"), (0x98, b"\0\1" + bytes(20)), (0xB1, b"\1\0"), (0xD7, b"\1"),
            (0xDA, b"\2\1\1\2\0\0\0"), (0xDD, b"\1"), (T.KEY, b"\1\0\0"), (T.SET_VALUE, struct.pack("<Hi", lock, 0)),
            (T.SET_VALUE, struct.pack("<Hi", U_VOX, 1)), (T.SET_STEP, struct.pack("<Hb", lock, -1)), (0xD2, b"\0"), (0xB8, bytes(36)),
            (0x70, bytes(20)), (0xFE, b"")]
    for t, p in keys:                                                                # past usbctl's own guard, as another program may
        port.write(rx.frame(t, 9, p))
    stops = [(T.PTT, b"\0"), (T.TEXT_SEND, b"\1\2"), (T.TEXT_SEND, b"\4\2"), (T.FT8_SEND, b"\0\0\0\0"), (T.JS8_SEND, b"\0\0\0"), (T.JS8_SEND, b"\4\0\0"),
             (0xB1, b"\0\0"), (0xD7, b"\0"), (0xD8, b"\0\0\0"), (0xDA, bytes(7)), (0xDD, b"\0")]
    more = [(T.SET_VALUE, struct.pack("<Hi", lock, 1)), (T.SET_VALUE, struct.pack("<Hi", U_VOX, 0)), (T.SET_VALUE, struct.pack("<Hi", 0x1000 + 49, 5)), (T.FT8_CTL, b"\1"),
            (T.SUBSCRIBE, b"\4\1\0\0"), (T.STATE_SET, b"\1" + bytes(4))]
    for t, p in stops + more:
        port.write(rx.frame(t, 9, p))
    assert wait_for(lambda: r.got[-1] == more[-1])
    link.pump(0.5)
    sent = [x for x in r.got if x[0] not in (T.HELLO, T.PONG)]
    assert sent == stops + more
    said = [p[1] for t, _, p in link.inbox if t == T.ERROR and p[0] == S.LISTEN_ONLY]
    assert said == [t for t, _ in keys]                                              # told at once, no wait for an answer
    err = capfd.readouterr().err
    assert err.count("message 0x30 not passed") == 1 and err.count("not passed") == len({t for t, _ in keys})
    port.close()


U_VOX = 0x4000 + 506


@pytest.mark.parametrize("how", ["lost", "asked"])
def test_what_the_script_started_ends_with_it(shared, tmp_path, how):
    """review-stlink-free M3: the radio lost, the script's own children worked on. Also in groups of their own, as timeout makes."""
    r = Busy(shared.rig, app(100))
    work = "import sys,time,signal\nif sys.argv[2:]: signal.signal(signal.SIGTERM, signal.SIG_IGN)\nwhile 1: open(sys.argv[1],'a').write('x'); time.sleep(0.05)"
    notes = [str(tmp_path / n) for n in ("plain", "timeout", "session", "stubborn", "other")]
    py = '%s -c "$W"' % sys.executable
    prog = tmp_path / "prog.sh"
    prog.write_text("%s %s &\ntimeout 60 %s %s &\nsetsid %s %s &\n%s %s deaf\necho on\n" % (py, notes[0], py, notes[1], py, notes[2], py, notes[3]))
    other = subprocess.Popen([sys.executable, "-c", work, notes[4]])                 # one it didn't start
    p = subprocess.Popen([sys.executable, "-c", "import sys; sys.path.insert(0, %r); import usbshare as S; S.END = 1.0; "
                          "sys.exit(S.main(['run', '--port', %r, '--', 'bash', %r]))" % (HERE, r.path, str(prog))],
                         env=dict(os.environ, W=work), stdout=subprocess.PIPE, stderr=subprocess.PIPE, text=True)
    size = lambda n: os.path.getsize(n) if os.path.exists(n) else 0  # noqa: E731
    try:
        assert wait_for(lambda: all(size(n) for n in notes), 20)
        if how == "lost":
            r.stop = True
            r.th.join(2)
            os.close(r.master)
            r.master = os.open("/dev/null", os.O_RDWR)
        else:
            p.send_signal(signal.SIGTERM)
        out, err = p.communicate(timeout=20)
        assert (p.returncode, out) == (4 if how == "lost" else 143, ""), err
        was = [size(n) for n in notes]
        time.sleep(0.5)
        now = [size(n) for n in notes]
        assert now[:4] == was[:4] and now[4] > was[4]
    finally:
        other.kill()
        other.wait()
        p.kill()
        r.close()


@pytest.mark.parametrize("cmd", ["halt", "mww 0x24001000 1", "reset run", "flash erase_sector 0 1 1", "mdw 0x24001001", "reset",
                                 "echo [mww 0x24001000 1]", "for {set i 0} {$i < 3} {incr i} {mdw 0x24001000; halt}", "exit",
                                 "dump_image x 0x24001000 4"])
def test_the_shim_reads_nothing_when_one_command_is_no_read(shared, cmd):
    r, s, _ = shared()
    p = ocd(s.sock, "mdw 0x24001000", cmd)
    assert p.returncode == 1 and "over USB" in p.stdout and "0x24001000: " not in p.stdout
    assert M.PEEK not in [t for t, _ in r.got]


def test_the_shim_takes_the_rotas_loop(shared):
    _, s, _ = shared()
    p = ocd(s.sock, "for {set i 0} {$i < 3} {incr i} {echo [mdw 0x24001000 2]; echo [mdw 0x24001008 1]; sleep 5}")
    assert p.returncode == 0 and p.stdout == "0x24001000: 01020304 02040608 \n0x24001008: 0306090c \n" * 3


def test_a_refused_place_is_said(shared):
    _, s, _ = shared(refuse={0x24001000: 2})
    p = ocd(s.sock, "mdw 0x24001000")
    assert p.returncode == 1 and "never read over USB" in p.stdout


def test_an_image_without_peek_is_said(shared):
    _, s, _ = shared(peek=False, caps2=1)
    p = ocd(s.sock, "mdw 0x24001000")
    assert p.returncode == 1 and "not in this build" in p.stdout


def test_a_reader_can_only_read(shared):
    r, s, _ = shared()
    link = M.ShareLink(M.usbctl(), s.sock)
    for t in (T.PTT, T.CONTROL, T.SET_VALUE, T.KEY, 0xD2, 0xB8):
        with pytest.raises(S.U.LinkLost, match="isn't a read"):
            link.request(t, b"\x01", {t})
    link.close()
    assert not [x for x in r.got if x[0] in (T.PTT, T.CONTROL, T.SET_VALUE, T.KEY, 0xD2, 0xB8)]


def test_a_test_reads_no_other_share(shared, monkeypatch):
    _, s, _ = shared()
    monkeypatch.setenv("OPENPMR_TEST_SHARE", "/another")
    with pytest.raises(rx.Refused):
        M.Session(s.sock)


def test_the_radio_gone_ends_the_share(shared):
    r, s, t = shared()
    port, link = program(s.tty)
    rx.hello(link, control=False)
    r.stop = True
    r.th.join(2)
    os.close(r.master)
    t.join(5)
    assert isinstance(t.err, S.Lost)
    r.master = os.open("/dev/null", os.O_RDWR)                                       # the fixture closes it again
    port.close()


def test_run_row_by_the_share_prints_the_probes_lines(shared):
    rig = shared.rig
    elf = symbol_rig(rig)
    args = ("symbol", elf, "--sym", "ts", "--words", "200")
    probe = rig.run(*args)
    _, s, _ = shared()
    rig.env["OPENPMR_TEST_SHARE"] = s.sock
    usb = rig.run(*args, "--usb", "--port", s.sock)
    assert probe.returncode == usb.returncode == 0, probe.stdout + usb.stdout
    keep = lambda p: [x for x in p.stdout.splitlines()[1:] if not x.startswith("record: ")]  # noqa: E731
    assert keep(usb) == keep(probe)


@pytest.mark.parametrize("row", ["symbol", "diag"])
def test_a_probe_row_runs_unchanged_over_the_share(shared, row):
    """The same command line as with the ST-Link: only openocd on PATH is another, as usbshare.py run sets it."""
    rig = shared.rig
    if row == "symbol":
        args = ("symbol", symbol_rig(rig), "--sym", "ts", "--words", "200")
    else:
        args = ("diag", diag_rig(rig))
        diag_mem(rig)
    probe = rig.run(*args)
    _, s, _ = shared()
    rig.mem["words"].update({"0xe000ed00": 0x411FC271, "0x5c001000": 0x20036450, "0x5200201c": 0x0BC6AAF0})   # which chip, as the stand-in openocd says
    over = rig.tmp / "standin_openocd.py"                     # the shim itself, by a name the test guard takes; it reads the share alone
    over.write_text("import runpy\nrunpy.run_path(%r, run_name='__main__')\n" % str(SHIM))
    (rig.bindir / "openocd").write_text("#!/bin/sh\nexec %s -I %s \"$@\"\n" % (sys.executable, over))
    rig.env.update(OPENPMR_TEST_SHARE=s.sock, OPENPMR_SHARE=s.sock)
    usb = rig.run(*args)
    assert probe.returncode == usb.returncode and len(probe.stdout) > 200, probe.stdout + usb.stdout
    assert "over the shared USB cable" in usb.stdout and " V, Cortex" not in usb.stdout
    keep = lambda p: [x for x in p.stdout.splitlines() if not x.startswith(("record: ", "guards ok"))]  # noqa: E731
    assert keep(usb) == keep(probe)


def test_run_gives_the_program_its_port_and_the_readers_the_socket(shared, tmp_path):
    r = Busy(shared.rig, app(100))
    prog = tmp_path / "prog.sh"
    prog.write_text('test "$PORT" = "$OPENPMR_PORT" && test -c "$PORT" && test -S "$OPENPMR_SHARE" || exit 9\n'
                    'export OPENPMR_TEST_SHARE="$OPENPMR_SHARE"\nopenocd -c init -c "mdw 0x24001000" -c shutdown || exit 8\nexit 5\n')
    try:
        p = subprocess.run([sys.executable, os.path.join(HERE, "usbshare.py"), "run", "--port", r.path, "--", "bash", str(prog)],
                           capture_output=True, text=True, timeout=60)
        assert (p.returncode, p.stdout) == (5, "0x24001000: 01020304 \n"), p.stderr
        p = subprocess.run([sys.executable, os.path.join(HERE, "usbshare.py"), "run", "--port", r.path, "--", "/nothing/here"],
                           capture_output=True, text=True, timeout=60)
        assert p.returncode == 2
        p = subprocess.run([sys.executable, os.path.join(HERE, "usbshare.py"), "run", "--port", r.path, "true"],
                           capture_output=True, text=True, timeout=60)
        assert p.returncode == 2 and "--" in p.stderr                                # never the default port by a slip
    finally:
        r.close()


def test_which_names_the_radios_image(shared, tmp_path):
    rig = shared.rig
    elf = symbol_rig(rig)
    r = Radio(rig, app(100), peek=False, caps2=1)
    other = Radio(rig, app(100, b"\x02"), peek=False, caps2=1)
    dev = Radio(rig, app(100))
    try:
        cmd = [sys.executable, os.path.join(HERE, "usbwhich.py"), "--port"]
        p = subprocess.run(cmd + [r.path, elf], capture_output=True, text=True, timeout=60)
        assert (p.returncode, p.stdout.strip()) == (0, elf), p.stderr
        assert "calls itself dev\n" in p.stderr and "development" not in p.stderr
        p = subprocess.run(cmd + [other.path, elf], capture_output=True, text=True, timeout=60)
        assert p.returncode == 3 and "none of the 1" in p.stdout
        dev.name = b"1.0-beta1-test.16-devpeek"
        p = subprocess.run(cmd + [dev.path, elf], capture_output=True, text=True, timeout=60)
        assert (p.returncode, p.stdout.strip()) == (0, elf)
        assert "calls itself 1.0-beta1-test.16-devpeek: a development image" in p.stderr
    finally:
        r.close()
        other.close()
        dev.close()
