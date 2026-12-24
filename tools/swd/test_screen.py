"""Host tests for screen.py: a fake core, GPIO, SPI2 and ST7789V answer the row's register accesses."""

import importlib.util
import os
import re
import shlex
import shutil
import signal
import struct
import subprocess
import sys
import time
import zlib

import pytest

HERE = os.path.dirname(os.path.abspath(__file__))
spec = importlib.util.spec_from_file_location("pmr171_screen", os.path.join(HERE, "screen.py"))
sc = importlib.util.module_from_spec(spec)
spec.loader.exec_module(sc)
rspec = importlib.util.spec_from_file_location("pmr171_run", os.path.join(HERE, "run.py"))
run = importlib.util.module_from_spec(rspec)
rspec.loader.exec_module(run)

# the firmware's pins: PI1, PI3 alternate, PI2 alternate, PI8 output; PD7, PD6 outputs
MODER_I = 0xFFFF0000 & ~(3 << 16) | 2 << 2 | 2 << 4 | 2 << 6 | 1 << 16
MODER_D = 1 << 14 | 1 << 12


def id_bits(dummy=1):
    out = [0] * dummy
    for b in sc.ST7789V_ID:
        out += [b >> i & 1 for i in range(7, -1, -1)]
    return out + [0] * 16


class Panel:
    """Takes bits on rising SCK edges with the select low; answers RDDID and RAMRD on `line`."""

    def __init__(self, line, pixel_bytes=b"", dummy=1):
        self.line, self.pixel_bytes, self.dummy = line, pixel_bytes, dummy
        self.out, self.cmds, self.params = 0, [], []
        self.reset()

    def reset(self):
        self.shift, self.n, self.cmd, self.reply, self.k = 0, 0, None, [], 0

    def edge(self, mosi, dc):
        if not dc:
            self.shift, self.n = (self.shift << 1 | mosi) & 0xFF, self.n + 1
            if self.n == 8:
                self.cmd, self.n, self.reply, self.k = self.shift, 0, [], 0   # a new command ends a read
                self.cmds.append(self.cmd)
                if self.cmd == sc.RDDID:
                    self.reply = id_bits(self.dummy)
                elif self.cmd == sc.RAMRD:
                    self.reply = [0] * self.dummy + [b >> i & 1 for b in self.pixel_bytes
                                                     for i in range(7, -1, -1)] + [0] * 16
        elif self.reply:
            self.out = self.reply[self.k] if self.k < len(self.reply) else 0
            self.k += 1
        else:
            self.shift, self.n = (self.shift << 1 | mosi) & 0xFF, self.n + 1
            if self.n == 8:
                self.params.append((self.cmd, self.shift))
                self.n = 0


class Bus:
    def __init__(self, panel=None, odr_d=1 << 7 | 1 << 6, cr1=1, fail_at=None, sr=0x101a,
                 dma_cr=0x440, ndtr=0):
        self.r = {(sc.GPIOI, sc.MODER): MODER_I, (sc.GPIOI, sc.ODR): 1 << 8,
                  (sc.GPIOD, sc.MODER): MODER_D, (sc.GPIOD, sc.ODR): odr_d,
                  (sc.GPIOB, sc.ODR): 1 << 13, (sc.GPIOG, sc.ODR): 1 << 3 | 1 << 7,
                  (sc.SPI2, sc.SPI_CR1): cr1, (sc.SPI2, sc.SPI_SR): sr,
                  (sc.DMA1, sc.S4CR): dma_cr, (sc.DMA1, sc.S4NDTR): ndtr,
                  (sc.SPI2, sc.SPI_CR2): 0x1234, (sc.SPI2, sc.SPI_CFG1): 0x70008007,
                  (sc.SPI2, sc.SPI_CFG2): 1 << 31 | 1 << 26 | 1 << 22 | 1 << 17,   # simplex TX
                  (sc.SPI2, sc.SPI_IER): 0}
        self.rx_left, self.words, self.on, self.budget, self.tx_left = 0, 0, False, 0, 0
        self.start = dict(self.r)
        self.panel, self.halts, self.halted_, self.writes, self.ops, self.fail_at = \
            panel, 0, False, [], 0, fail_at
        self.on_halt = None
        self.stale = 0                                         # words left in SPI2's receive FIFO

    def halt(self):
        self.halts += 1
        self.halted_ = True
        if self.on_halt:
            self.on_halt(self)

    def resume(self):
        self.halted_ = False

    def pin(self, port, p):
        return self.r[(port, sc.ODR)] >> p & 1

    def exec(self, ops):
        assert self.halted_
        vals = []
        for op in ops:
            if op[0] == "d":                                   # screen.drain_script
                n = min(self.stale, op[1])
                self.stale -= n
                if self.stale:
                    raise sc.RunError("SPI2's receive FIFO not empty")
                self.r[(sc.SPI2, sc.SPI_SR)] &= ~(sc.RXFIFO | sc.DXP)
                continue
            if op[0] == "x":                                   # screen.spi_loop_script's loop
                assert not self.stale, "a stale word would be read as a frame"
                n, i = op[1], 0
                while n and i < 4 * op[1] + 64:
                    i += 1
                    if self.read(sc.SPI2 + sc.SPI_SR) & sc.RXP:
                        vals.append(self.read(sc.SPI2 + sc.SPI_RXDR))
                        n -= 1
                    elif self.read(sc.SPI2 + sc.SPI_SR) & sc.SUSP:
                        self.write(sc.SPI2 + sc.SPI_IFCR, sc.SUSP)
                        self.write(sc.SPI2 + sc.SPI_CR1, op[2])
                if n:
                    raise sc.RunError("SPI2 read stopped")
            elif op[0] == "r":
                vals.append(self.read(op[1]))
            else:
                self.write(op[1], op[2], op[3] if len(op) > 3 else 32)
        return vals

    def tick(self):
        self.ops += 1
        if self.fail_at is not None and self.ops == self.fail_at:
            self.fail_at = None
            raise sc.RunError("link lost")

    def read(self, a):
        self.tick()
        if a == sc.GPIOI + sc.IDR:
            mi = sc.mode_of(self.r[(sc.GPIOI, sc.MODER)], sc.MOSI)
            out = self.panel.out if self.panel else 0
            v = self.r[(sc.GPIOI, sc.ODR)] & ~(1 << sc.MISO | 1 << sc.MOSI)
            if self.panel and self.panel.line == "pi2":
                v |= out << sc.MISO
            if mi == 0:
                v |= (out if self.panel and self.panel.line == "pi3" else 0) << sc.MOSI
            else:
                v |= self.pin(sc.GPIOI, sc.MOSI) << sc.MOSI
            return v
        if a == sc.DHCSR:
            return sc.S_HALT if self.halted_ else 0
        if a == sc.SPI2 + sc.SPI_RXDR:
            return self.spi_word()
        if a == sc.SPI2 + sc.SPI_SR:
            sr = self.r[(sc.SPI2, sc.SPI_SR)] & ~sc.RXP
            return sr | (sc.RXP if self.rx_left and self.budget else 0)
        return self.r[(a & ~0x3FF, a & 0x3FF)]

    def write(self, a, v, width=32):
        self.tick()
        self.writes.append((a, v))
        port, off = a & ~0x3FF, a & 0x3FF
        if a == sc.SPI2 + sc.SPI_TXDR:                     # a simplex run, off the pins
            mi = self.r[(sc.GPIOI, sc.MODER)]
            assert self.tx_left > 0 and sc.mode_of(mi, sc.SCK) == 1 and sc.mode_of(mi, sc.MOSI) == 1
            self.tx_left -= width // 8
            if self.tx_left <= 0:
                assert self.tx_left == 0
                self.r[(sc.SPI2, sc.SPI_SR)] |= sc.EOT | 1 << 4 | sc.TXC
                self.r[(sc.SPI2, sc.SPI_CR1)] &= ~sc.CSTART
            return
        if off == sc.BSRR and port != sc.SPI2:              # SPI2 IFCR shares the offset
            old_sck, old_cs = self.pin(sc.GPIOI, sc.SCK), self.pin(sc.GPIOD, sc.CS)
            o = self.r[(port, sc.ODR)]
            self.r[(port, sc.ODR)] = (o | v & 0xFFFF) & ~(v >> 16)
            if self.panel and port == sc.GPIOD and not old_cs and self.pin(sc.GPIOD, sc.CS):
                self.panel.reset()
            if (self.panel and port == sc.GPIOI and not old_sck and self.pin(sc.GPIOI, sc.SCK)
                    and not self.pin(sc.GPIOD, sc.CS)):
                self.panel.edge(self.pin(sc.GPIOI, sc.MOSI), self.pin(sc.GPIOI, sc.DC))
        elif a == sc.SPI2 + sc.SPI_IFCR:
            self.r[(sc.SPI2, sc.SPI_SR)] &= ~(v & sc.SR_FLAGS)
        else:
            if a == sc.SPI2 + sc.SPI_CR1:
                self.spi_cr1(v)
                if v & sc.CSTART and self.tx_left == 0 and not self.rx_left:
                    v &= ~sc.CSTART
            self.r[(port, off)] = v

    def spi_cr1(self, v):
        if not v & sc.SPE:
            # the model: EOT does not outlive SPE off (15 Dec 2026, the radio: EOT lost, the
            # firmware timed out); RM0433's own rule not checked
            if self.r[(sc.SPI2, sc.SPI_CR1)] & sc.SPE:
                self.r[(sc.SPI2, sc.SPI_SR)] &= ~sc.EOT
            self.rx_left, self.on, self.tx_left = 0, False, 0
            return
        cfg2 = self.r[(sc.SPI2, sc.SPI_CFG2)]
        if v & sc.CSTART and cfg2 & 3 << 17 == 1 << 17:    # simplex transmitter: the restore's re-run
            fb = ((self.r[(sc.SPI2, sc.SPI_CFG1)] & 0x1F) + 8) // 8
            self.tx_left = (self.r[(sc.SPI2, sc.SPI_CR2)] & 0xFFFF) * fb
            self.r[(sc.SPI2, sc.SPI_SR)] &= ~sc.EOT
            return
        if v & sc.CSTART and self.on:                      # a resume: 4 frames to the FIFO, 1 shifted
            self.budget = 5 if not self.budget else self.budget
        elif v & sc.CSTART:
            self.on, self.budget = True, 5
            cfg2 = self.r[(sc.SPI2, sc.SPI_CFG2)]
            assert cfg2 & 3 << 17 == 3 << 17 and cfg2 & 1 << 22 and not v & 1 << 11 and v & sc.MASRX
            assert self.r[(sc.SPI2, sc.SPI_CFG1)] & 0x1F == 31
            self.rx_left = self.r[(sc.SPI2, sc.SPI_CR2)] & 0xFFFF
            self.r[(sc.SPI2, sc.SPI_SR)] &= ~sc.EOT

    def spi_word(self):
        """32 clocks of SPI2 as a half-duplex receiver: PI1 and PI3 must be its, the panel selected."""
        assert self.rx_left and self.budget and not self.pin(sc.GPIOD, sc.CS)
        mi = self.r[(sc.GPIOI, sc.MODER)]
        assert sc.mode_of(mi, sc.SCK) == 2 and sc.mode_of(mi, sc.MOSI) == 2
        w = 0
        for _ in range(32):
            self.panel.edge(0, self.pin(sc.GPIOI, sc.DC))
            w = w << 1 | (self.panel.out if self.panel.line == "pi3" else 0)
        self.rx_left, self.words, self.budget = self.rx_left - 1, self.words + 1, self.budget - 1
        if self.rx_left and not self.budget:
            self.r[(sc.SPI2, sc.SPI_SR)] |= sc.SUSP                # MASRX: suspended, until CSTART
        if not self.rx_left:
            self.r[(sc.SPI2, sc.SPI_SR)] |= sc.EOT
        return w


def test_probe_finds_the_panel_on_pi2():
    b = Bus(Panel("pi2"))
    st, out, ok = sc.session(b, "probe")
    lines = sc.summary("probe", st, out, ok)
    assert "85 85 52 after 1 dummy" in lines[1] and "PI2" in lines[1]
    assert "idle level" in lines[2]
    assert ok and b.r == b.start and not b.halted_ and b.panel.cmds == [sc.RDDID]


def test_probe_finds_the_panel_on_pi3_sda():
    b = Bus(Panel("pi3"))
    st, out, ok = sc.session(b, "probe")
    lines = sc.summary("probe", st, out, ok)
    assert "idle level" in lines[1] and "85 85 52 after 1 dummy" in lines[2]
    assert ok and b.r == b.start


def test_no_panel_reports_the_idle_level():
    b = Bus(None)
    lines = sc.summary("probe", *sc.session(b, "probe"))
    assert "all 0" in lines[1] and "all 0" in lines[2] and "read back as saved" in lines[3]


def test_a_selected_panel_with_no_transfer_is_read_with_pd7_held_low():
    # radio-check-16: PD7 low at every halt; the fork holds it low for a whole draw
    b = Bus(Panel("pi2"), odr_d=1 << 6)
    b.panel.cmd = 0x2C                                    # mid-RAMWR, between DMA runs
    st, out, ok = sc.session(b, "probe", wait=lambda s: None)
    lines = sc.summary("probe", st, out, ok)
    assert "85 85 52 after 1 dummy" in lines[1] and "held low, not written" in lines[0]
    assert b.halts == 1 and ok and b.r == b.start and not b.halted_
    assert [v for a, v in b.writes if a == sc.GPIOD + sc.BSRR] == [sc.rst(sc.CS)]   # the restore, a no-op


def test_a_selected_panel_region_read_keeps_pd7_low():
    px = bytes([0xFC, 0x00, 0x00]) * 4
    b = Bus(Panel("pi2", px), odr_d=1 << 6)
    st, out, ok = sc.session(b, "pixels", (0, 0, 2, 2), wait=lambda s: None)
    assert b.panel.cmds == [sc.CASET, sc.RASET, sc.RAMRD, sc.CASET, sc.RASET]
    assert ok and b.r == b.start and not b.pin(sc.GPIOD, sc.CS)


def test_guard_refuses_the_panel_dma_in_flight_and_writes_nothing():
    b = Bus(Panel("pi2"), dma_cr=0x441, ndtr=1234)
    with pytest.raises(sc.Refused, match="DMA1 stream 4 enabled, NDTR 1234"):
        sc.session(b, "probe", wait=lambda s: None)
    assert b.writes == [] and b.halts == sc.GUARD_TRIES and not b.halted_


def test_guard_refuses_spi2_still_sending():
    b = Bus(Panel("pi2"), sr=0x0002)
    with pytest.raises(sc.Refused, match="TXC clear"):
        sc.session(b, "probe", wait=lambda s: None)
    assert b.writes == []


def test_guard_ignores_stale_flags_with_spi2_off():
    # after Pmr171Dma_Finish: SPE clear, flags cleared; CSTART and TXC mean nothing then
    b = Bus(Panel("pi2"), cr1=sc.CSTART, sr=0)
    st, out, ok = sc.session(b, "probe", wait=lambda s: None)
    assert ok and "85 85 52" in sc.summary("probe", st, out, ok)[1]


def test_guard_refuses_another_device_selected():
    b = Bus(Panel("pi2"), odr_d=1 << 7)
    with pytest.raises(sc.Refused, match="PD6 low"):
        sc.session(b, "probe", wait=lambda s: None)
    assert b.writes == []


def test_guard_refuses_a_transfer_in_flight():
    b = Bus(Panel("pi2"), cr1=1 | sc.CSTART)
    with pytest.raises(sc.Refused, match="CSTART"):
        sc.session(b, "probe", wait=lambda s: None)
    assert b.writes == []


def test_guard_waits_for_the_bus_to_come_free():
    b = Bus(Panel("pi2"), dma_cr=0x441, ndtr=40)

    def free(bus):
        if bus.halts == 3:
            bus.r[(sc.DMA1, sc.S4CR)] &= ~sc.DMA_EN
            bus.r[(sc.DMA1, sc.S4NDTR)] = 0
            bus.start = dict(bus.r)
    b.on_halt = free
    st, out, ok = sc.session(b, "probe", wait=lambda s: None)
    assert ok and b.halts == 3 and "85 85 52" in sc.summary("probe", st, out, ok)[1]


def test_restore_runs_when_the_link_fails_mid_frame():
    b = Bus(Panel("pi2"), fail_at=60)
    with pytest.raises(sc.RunError):
        sc.session(b, "probe")
    assert b.r == b.start and not b.halted_


def test_check_ops_refuses_other_writes():
    b = Bus()
    b.halt()
    st = sc.read_state(b)
    for bad in [sc.W(sc.SPI2 + sc.SPI_CR1, 0), sc.W(0x08020000, 0), sc.W(sc.GPIOI + sc.BSRR, 1 << 2),
                sc.W(sc.GPIOI + sc.MODER, MODER_I ^ 3 << 4), sc.W(sc.GPIOD + sc.BSRR, 1 << 6),
                sc.R(0x24000000)]:
        with pytest.raises(sc.Refused):
            sc.check_ops(st, [bad])
    sc.check_ops(st, sc.frame_ops(MODER_I, sc.RAMRD, (1, 2), 30) + sc.restore_ops(st))


def test_pixels_decode_and_png():
    px = [(0xFC, 0x00, 0x00), (0x00, 0xFC, 0x00), (0x00, 0x00, 0xFC), (0x84, 0x40, 0x10)]
    raw = bytes(c for p in px for c in p)
    b = Bus(Panel("pi2", raw, dummy=8))
    st, out, ok = sc.session(b, "pixels", (10, 20, 2, 2))
    assert b.panel.params[:4] == [(sc.CASET, 0), (sc.CASET, 10), (sc.CASET, 0), (sc.CASET, 11)]
    assert b.panel.cmds == [sc.CASET, sc.RASET, sc.RAMRD, sc.CASET, sc.RASET]
    bs = sc.bits(out[2], sc.MISO)
    rows = sc.pixels(bs, 8, 2, 2)
    assert rows == [[(0xFF, 0, 0), (0, 0xFF, 0)], [(0, 0, 0xFF), (0x86, 0x41, 0x10)]]
    png = sc.png_bytes(2, 2, rows)
    assert png[:8] == b"\x89PNG\r\n\x1a\n" and struct.unpack(">II", png[16:24]) == (2, 2)
    idat = png[33 + 8:33 + 8 + struct.unpack(">I", png[33:37])[0]]
    assert zlib.decompress(idat) == b"\x00" + bytes([0xFF, 0, 0, 0, 0xFF, 0]) + b"\x00" + bytes(
        [0, 0, 0xFF, 0x86, 0x41, 0x10])
    lines = sc.summary("pixels", st, out, ok, (10, 20, 2, 2), 8, None)
    assert "8 dummy clock(s) (--dummy)" in lines[1]


def test_region_limits():
    assert sc.parse_region("0,0,32,32") == (0, 0, 32, 32)
    assert sc.parse_region("0,0,320,240") == (0, 0, 320, 240)   # past 1024 pixels: SPI2 reads it
    for bad in ("0,200,320,41", "300,0,30,1", "a,b", "0,0,0,1"):
        with pytest.raises(sc.Refused):
            sc.parse_region(bad)


def test_tcl_script_and_reply():
    t = sc.tcl_script([sc.W(0x58022018, 2), sc.R(0x58022010)])
    assert t == ("set _r {}; write_memory 0x58022018 32 {0x00000002}; "
                 "lappend _r [lindex [read_memory 0x58022010 32 1] 0]; set _r")
    assert sc.parse_tcl("0x4 0x10", 2) == [4, 16]
    with pytest.raises(sc.RunError):
        sc.parse_tcl("Error: target not halted", 1)


def test_run_row_needs_write_and_dry_run_sends_nothing(capsys, tmp_path):
    assert "screen" in run.SCREEN_ROWS
    args = type("A", (), {"region": None, "out": None, "dry_run": True, "write": False,
                          "dummy": None, "runs_dir": str(tmp_path), "probe": True})()
    assert run.screen_row(args, None, "<tmp>") == (0, [])
    assert "frames 0x04" in capsys.readouterr().out
    args.probe = False                                    # no --region: the whole screen
    assert run.screen_row(args, None, "<tmp>") == (0, [])
    assert "screen frame: " in capsys.readouterr().out
    args.dry_run = False
    with pytest.raises(run.Refused, match="--write"):
        run.screen_row(args, None, "<tmp>")


def test_run_row_written_read_returns_its_exit(monkeypatch, tmp_path):
    """#342: a held frame read and a region each end with the restore's result
    (radio-342-3 crashed here: NameError on ok after a frame read)."""
    m = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(m)
    seen = {}

    class Bus:
        argv = ["openocd"]
        unresumed = None

        def __init__(self, *a):
            pass

        def exec(self, ops):
            assert ops == [("r", 0x2001F100)]                  # the model id's word
            return [6]

        def close(self):
            return 0, ""

    def bands(bus, kind, regions, hold=None, seq=1, tx=None):
        seen["hold"], seen["tx"] = hold, tx
        return [(r, "st", "out", seen["ok"](i), {"held": hold is not None}) for i, r in enumerate(regions)]

    class Rec:
        def session(self, *a):
            pass

        def add(self, ln):
            pass

    monkeypatch.setattr(m, "OcdTcl", Bus)
    monkeypatch.setattr(m, "read_bands", bands)
    monkeypatch.setattr(m, "frame_summary", lambda b, d, p: ["frame %d bands" % len(b)])
    monkeypatch.setattr(m, "summary", lambda kind, st, out, ok, *a: ["%s %s %s %s" % (kind, st, out, ok)])
    monkeypatch.setattr(run, "load_screen", lambda: m)
    monkeypatch.setattr(run, "run_guards", lambda rec: (None, "guards ok"))
    monkeypatch.setattr(run, "other_openocd", lambda: [])
    monkeypatch.setattr(run, "openocd_exe", lambda: "/usr/bin/openocd")
    monkeypatch.setattr(run, "screen_hold", lambda elf, sym: (0x2001F000, "hold: on"))
    monkeypatch.setattr(run, "nm_symbol", lambda elf, sym: (0x2001F100, 1, 0))
    monkeypatch.setattr(run, "image_differs", lambda bus, sc, elf: None)
    args = type("A", (), {"region": None, "out": str(tmp_path / "r.png"), "dry_run": False, "write": True,
                          "dummy": None, "runs_dir": str(tmp_path), "probe": False, "elf": "fw.elf",
                          "band": None, "no_hold": False})()
    seen["ok"] = lambda i: True
    rc, lines = run.screen_row(args, Rec(), str(tmp_path))
    assert rc == 0 and seen["hold"] == 0x2001F000
    assert lines[0] == "guards ok" and any("bands held before the halt" in ln for ln in lines), lines
    seen["ok"] = lambda i: i != 3                          # one band's restore differs: exit 1
    assert run.screen_row(args, Rec(), str(tmp_path))[0] == 1
    args.region = "0,0,32,8"                               # a region: its one session's result
    seen["ok"] = lambda i: True
    rc, lines = run.screen_row(args, Rec(), str(tmp_path))
    assert rc == 0 and seen["hold"] is None and "st out True" in lines[2], lines
    assert lines[1].startswith("TX read 0 times") and seen["tx"].addr == 0x2001F100, lines
    seen["ok"] = lambda i: False
    assert run.screen_row(args, Rec(), str(tmp_path))[0] == 1


def frame_bytes(n):
    return bytes((i * 37 + 11) & 0xFC for i in range(3 * n))


def test_frame_read_through_spi2(tmp_path, odr_d=1 << 7 | 1 << 6):
    region = (10, 20, 40, 30)                                # 1200 pixels: past the bit-bang limit
    assert sc.kind_of(region) == "frame"
    pb = frame_bytes(1200)
    bus = Bus(Panel("pi3", pb, dummy=1), odr_d=odr_d, cr1=0, sr=0x1002)
    st, out, ok = sc.session(bus, "frame", region)
    assert ok and bus.halted_ is False and bus.words == sc.nwords(40, 30)
    assert bus.panel.params[:8] == [(sc.CASET, b) for b in (0, 10, 0, 49)] + [(sc.RASET, b) for b in (0, 20, 0, 49)]
    for k in [(sc.GPIOI, sc.MODER), (sc.GPIOD, sc.MODER)] + [(sc.SPI2, o) for o in (
            sc.SPI_CR1, sc.SPI_CR2, sc.SPI_CFG1, sc.SPI_CFG2, sc.SPI_IER)]:
        assert bus.r[k] == bus.start[k], k
    assert bus.pin(sc.GPIOD, sc.CS) == odr_d >> 7 & 1
    png = str(tmp_path / "f.png")
    lines = sc.summary("frame", st, out, ok, region, None, png)
    assert "every frame read once" in lines[1] and "1 dummy clock(s)" in lines[2]
    assert open(png, "rb").read() == sc.png_bytes(40, 30, sc.pixels(
        [b >> i & 1 for b in pb for i in range(7, -1, -1)], 0, 40, 30))
    again = str(tmp_path / "g.png")
    assert sc.decode_main([png[:-4] + ".raw", "40", "30", "1", again]) == 0
    assert open(again, "rb").read() == open(png, "rb").read()


IDLE = dict(cr1=0, sr=0x1002)                                    # after Pmr171Dma_Finish


@pytest.mark.parametrize("kw,why", [(dict(sr=0x101a), "SPE 1"),   # fix-342-6: FIFO bits at SPE 0 no refusal
                                    (dict(cr1=0, sr=0x1042), "OVR" and "flag set"),
                                    (dict(IDLE, odr_d=1 << 6), "PD7 low"),
                                    (dict(IDLE, dma_cr=0x441, ndtr=5), "DMA stream is on")])
def test_a_band_waits_for_an_idle_bus_and_gives_up_at_the_cap(kw, why):
    b, waits = Bus(Panel("pi3", frame_bytes(1100)), **kw), []
    with pytest.raises(sc.Refused, match="no idle bus in 7 halts .*%s.* 7" % why):
        sc.session(b, "frame", (0, 0, 44, 25), tries=7, wait=waits.append, rnd=lambda: 0.5)
    assert b.writes == [] and b.halts == 7 and not b.halted_
    assert waits == [sc.IDLE_WAIT_S * 0.5] * 7


def test_a_band_is_read_once_the_bus_goes_idle_and_put_back_as_found():
    b, info = Bus(Panel("pi3", frame_bytes(1100)), sr=0x101a), {}  # a run ended, SPE still on

    def finish(bus):
        if bus.halts == 4:                                       # Pmr171Dma_Finish ran
            bus.r[(sc.SPI2, sc.SPI_CR1)], bus.r[(sc.SPI2, sc.SPI_SR)] = 0, 0x1002
            bus.start = dict(bus.r)
    b.on_halt = finish
    st, out, ok = sc.session(b, "frame", (0, 0, 44, 25), info=info, wait=lambda s: None)
    assert ok and info["tries"] == 4 and info["diffs"] == []
    assert all(b.r[k] == b.start[k] for k in b.start if k[0] == sc.SPI2)
    assert not any(a == sc.SPI2 + sc.SPI_TXDR for a, v in b.writes)       # no re-send


def test_the_restore_names_a_lost_eot():
    bus = Bus(Panel("pi3", frame_bytes(1100)))
    st = sc.read_state(type("B", (), {"exec": lambda self, ops: [bus.read(o[1]) for o in ops]})())
    back = [st[(sc.SPI2, o)] for o in sc.SPI_BACK[:-1]] + [st[(sc.SPI2, sc.SPI_SR)] & ~sc.EOT]
    pins = [st[(sc.GPIOI, sc.MODER)], st[(sc.GPIOI, sc.ODR)], st[(sc.GPIOD, sc.ODR)], st[(sc.GPIOD, sc.MODER)]]
    d = sc.differences(st, back, pins)
    assert d == ["SPI2 SR saved 0000101a written (IFCR) read back 00001012"]
    assert not sc.spi_restored(st, back)


def test_guard_refuses_spi2_on_with_eot_clear():
    b = Bus(Panel("pi2"), sr=0x1002)                         # SPE on, no run ended: Start mid-way
    with pytest.raises(sc.Refused, match="EOT clear"):
        sc.session(b, "probe", wait=lambda s: None)
    assert b.writes == []


def test_frame_in_bands_decodes_as_one(tmp_path):
    region, pb = (0, 0, 40, 30), frame_bytes(1200)
    regs = sc.band_regions(region, 8)
    assert regs == [(0, 0, 40, 8), (0, 8, 40, 8), (0, 16, 40, 8), (0, 24, 40, 6)]
    bands, t = [], iter(range(100))
    for (x, y, w, h) in regs:
        part = pb[3 * w * y:3 * w * (y + h)]
        bus, info = Bus(Panel("pi3", part, dummy=8), **IDLE), {}
        st, out, ok = sc.session(bus, "frame", (x, y, w, h), info=info, clock=lambda: next(t))
        assert ok and info["halt_s"] == 1 and bus.r[(sc.SPI2, sc.SPI_SR)] == 0x1002
        bands.append(((x, y, w, h), st, out, ok, info))
    png = str(tmp_path / "b.png")
    lines = sc.frame_summary(bands, None, png)
    assert "band y 24-29: 1 halt(s) to an idle bus; halt 1.00 s" in lines[4] and "8 dummy clock(s) (the default)" in lines[5]
    assert "4 band(s) of 8 row(s), halts 1.00 s longest, 4.0 s in all; restore read back as saved every time" in lines[6]
    want = sc.png_bytes(40, 30, sc.pixels([b >> i & 1 for b in pb for i in range(7, -1, -1)], 0, 40, 30))
    assert open(png, "rb").read() == want
    again = str(tmp_path / "c.png")
    assert sc.decode_main([png[:-4] + ".raw", "40", "30", "8", again, "8"]) == 0
    assert open(again, "rb").read() == want


def test_frame_restore_runs_when_the_link_fails_mid_read():
    bus = Bus(Panel("pi3", frame_bytes(1100)), fail_at=900, **IDLE)
    with pytest.raises(sc.RunError):
        sc.session(bus, "frame", (0, 0, 44, 25))
    assert not bus.halted_ and bus.r[(sc.SPI2, sc.SPI_CFG1)] == bus.start[(sc.SPI2, sc.SPI_CFG1)]
    assert bus.r[(sc.GPIOI, sc.MODER)] == MODER_I


def test_frame_summary_says_when_a_read_is_not_whole():
    st = dict((k, 0) for k in sc.STATE_READS)
    words = [0] * sc.nwords(40, 30)
    for sr in (sc.OVR | sc.EOT, sc.RXP | sc.EOT, 0):
        lines = sc.summary("frame", st, [[], [], words + [sr]], True, (0, 0, 40, 30))
        assert "NOT whole" in lines[1]


def test_whole_screen_fits_one_transfer():
    assert sc.nwords(sc.WIDTH, sc.HEIGHT) <= sc.WORDS_MAX
    assert sc.kind_of((0, 0, 32, 32)) == "pixels" and sc.kind_of((0, 0, 33, 32)) == "frame"
    assert sc.op_count("frame", (0, 0, sc.WIDTH, sc.HEIGHT)) < 2 * sc.nwords(sc.WIDTH, sc.HEIGHT) + 2000


def test_check_ops_lets_spi2_set_up_but_not_its_data_register():
    st = dict((k, 0) for k in sc.STATE_READS)
    sc.check_ops(st, [sc.W(sc.SPI2 + o, 1) for o in sc.SPI_WRITES], spi=True)
    with pytest.raises(sc.Refused):
        sc.check_ops(st, [sc.W(sc.SPI2 + 0x20, 0)], spi=True)
    st[(sc.GPIOI, sc.MODER)] = MODER_I                       # PI1, PI3 in SPI2's alternate mode
    with pytest.raises(sc.Refused):
        sc.check_ops(st, [sc.W(sc.SPI2 + 0x20, 0)], spi=True)
    out = sc.field(sc.field(MODER_I, sc.SCK, 1), sc.MOSI, 1)  # GPIO: SPI2 off the wires
    sc.check_ops(st, [sc.W(sc.GPIOI + sc.MODER, out), sc.W(sc.SPI2 + 0x20, 0)], spi=True)
    with pytest.raises(sc.Refused):
        sc.check_ops(st, [sc.W(sc.GPIOI + sc.MODER, out), sc.W(sc.SPI2 + 0x20, 0)])
    with pytest.raises(sc.Refused):
        sc.check_ops(st, [sc.W(sc.SPI2 + sc.SPI_CR1, 0)])


def test_spi_loop_script_resumes_on_susp():
    t = sc.spi_loop_script(7, 0x1301)
    assert "set _n 7" in t and "_i < 92" in t and "read_memory 0x40003814 32 1" in t
    assert "lappend _r [lindex [read_memory 0x40003830 32 1] 0]" in t
    assert "write_memory 0x40003818 32 {0x00000800}; write_memory 0x40003800 32 {0x00001301}" in t
    assert sc.parse_tcl("", None) == [] and sc.parse_tcl("0x1 0x2", None) == [1, 2]


HOLD_AT = 0x2001F000


class HoldBus(Bus):
    """The firmware's screen hold: hold and idle words read and written with the core running;
    the main loop echoes a request after lag reads of the idle word and leaves SPI2 idle
    (Pmr171Dma_Finish's SPE 0); stuck never echoes (an image whose loop doesn't run)."""
    def __init__(self, lag=2, stuck=False, **kw):
        Bus.__init__(self, **kw)
        self.hold, self.idle, self.lag, self.left, self.stuck, self.reqs = 0, 0, lag, 0, stuck, []

    held_sr = 0x1002

    def exec(self, ops):
        if self.halted_:
            if ops == [sc.R(HOLD_AT + 4)]:
                return [self.idle]                             # the idle word, read halted
            return Bus.exec(self, ops)
        vals = []
        for op in ops:
            assert op[1] in (HOLD_AT, HOLD_AT + 4), "only the hold words with the core running"
            if op[0] == "w":
                assert op[1] == HOLD_AT
                self.hold, self.left = op[2], self.lag
                self.reqs.append(op[2])
                if op[2] == 0:
                    self.idle = 0
            else:
                if self.hold and not self.stuck:
                    if self.left == 0:
                        self.idle = self.hold
                        self.r[(sc.SPI2, sc.SPI_CR1)], self.r[(sc.SPI2, sc.SPI_SR)] = 0, self.held_sr
                    self.left -= 1
                vals.append(self.idle)
        return vals


def test_the_hold_is_set_echoed_then_the_band_read_at_the_first_halt():
    b, info, waits = HoldBus(panel=Panel("pi3", frame_bytes(1100)), sr=0x101a), {}, []
    st, out, ok = sc.session(b, "frame", (0, 0, 44, 25), wait=waits.append, info=info, hold=HOLD_AT, seq=41)
    assert ok and info["held"] is True and info["tries"] == 1 and b.halts == 1
    assert b.reqs == [41] and b.idle == 41 and waits == [sc.HOLD_POLL_S] * 2
    sc.hold_off(b, HOLD_AT)
    assert b.reqs == [41, 0] and b.idle == 0


def test_a_hold_never_echoed_gives_up_at_its_cap_and_falls_back_to_the_halts():
    b, info, waits = HoldBus(stuck=True, panel=Panel("pi3", frame_bytes(1100)), sr=0x101a), {}, []
    with pytest.raises(sc.Refused, match="no idle bus in 5 halts"):
        sc.session(b, "frame", (0, 0, 44, 25), tries=5, wait=waits.append, info=info, hold=HOLD_AT, seq=3,
                   rnd=lambda: 1.0)
    assert info["held"] is False and b.halts == 5
    assert waits == [sc.HOLD_POLL_S] * (sc.HOLD_POLLS - 1) + [sc.IDLE_WAIT_S] * 5


def test_without_a_hold_nothing_is_written_with_the_core_running():
    b = Bus(Panel("pi3", frame_bytes(1100)), **IDLE)
    st, out, ok = sc.session(b, "frame", (0, 0, 44, 25))
    assert ok and b.halts == 1


def test_a_stale_idle_word_is_not_taken_for_this_request():
    b = HoldBus(stuck=True)
    b.idle = 6                                                   # left by an earlier run's request
    assert sc.hold_on(b, HOLD_AT, 7, wait=lambda s: None) is False
    assert b.reqs == [7]


class OffBus:
    """A bus that records the hold's writes; hold_off fails when told to."""
    def __init__(self, fail_off=False):
        self.writes, self.fail_off = [], fail_off

    def exec(self, ops):
        for op in ops:
            if op[0] == "w":
                self.writes.append((op[1], op[2]))
                if op[2] == 0 and self.fail_off:
                    raise sc.RunError("bus gone")
        return []


def fake_session(calls, fail_at=None):
    def sess(bus, kind, r, info=None, hold=None, seq=1, tx=None):
        calls.append((r, hold, seq))
        if fail_at is not None and len(calls) == fail_at:
            raise sc.Refused("band %d failed" % fail_at)
        info["held"] = hold is not None
        return "st", [], True
    return sess


def test_read_bands_holds_each_band_then_ends_the_hold():
    bus, calls = OffBus(), []
    bands = sc.read_bands(bus, "frame", ["a", "b", "c"], hold=0x2001F000, seq=7,
                          clock=lambda: 0.0, sess=fake_session(calls))
    assert calls == [("a", 0x2001F000, 7), ("b", 0x2001F000, 8), ("c", 0x2001F000, 9)]
    assert [b[4]["held"] for b in bands] == [True, True, True]
    assert bus.writes == [(0x2001F000, 0)]


def test_read_bands_caps_one_reads_hold():
    bus, calls, t = OffBus(), [], iter([0.0, 1.0, 50.0, 90.0, 95.0])
    bands = sc.read_bands(bus, "frame", ["a", "b", "c", "d"], hold=0x2001F000, seq=1,
                          clock=lambda: next(t), total=90.0, sess=fake_session(calls))
    assert [c[1] for c in calls] == [0x2001F000, 0x2001F000, None, None]
    assert [b[4].get("capped", False) for b in bands] == [False, False, True, True]
    assert bus.writes[0] == (0x2001F000, 0)   # ended at the cap, so the screen draws again


def test_read_bands_without_a_hold_writes_nothing():
    bus, calls = OffBus(), []
    sc.read_bands(bus, "frame", ["a"], sess=fake_session(calls))
    assert calls == [("a", None, 1)] and bus.writes == []


def test_read_bands_keeps_the_first_error_when_hold_off_fails():
    with pytest.raises(sc.Refused, match="band 2 failed"):
        sc.read_bands(OffBus(fail_off=True), "frame", ["a", "b", "c"], hold=0x2001F000,
                      clock=lambda: 0.0, sess=fake_session([], fail_at=2))
    with pytest.raises(sc.RunError, match="bus gone"):   # no error before it: its own
        sc.read_bands(OffBus(fail_off=True), "frame", ["a"], hold=0x2001F000,
                      clock=lambda: 0.0, sess=fake_session([]))


TX_AT = 0x24001000
TX_OPS = [("r", sc.GPIOB + sc.ODR), ("r", sc.GPIOA + sc.ODR), ("r", TX_AT), ("r", TX_AT + 44)]


def check():
    """The PMR-171's TX check, its record at TX_AT."""
    return sc.TxCheck(TX_AT, sc.TX_PINS[6])


class TxBus(OffBus):
    """OffBus with the TX key lines low and the last key-up's record: each TX read takes the next
    state (True keyed, "PB1" or "PA9" that line high with the record still off)."""
    def __init__(self, states, magic=0x54584C34):
        OffBus.__init__(self)
        self.states, self.magic, self.tx_reads = list(states), magic, 0

    def exec(self, ops):
        OffBus.exec(self, ops)
        if ops and ops[0][0] == "r":
            assert [op for op in ops] == TX_OPS
            self.tx_reads += 1
            s = self.states.pop(0)
            return [~(1 << 1) & 0xFFFF | (s == "PB1") << 1, ~(1 << 9) & 0xFFFF | (s == "PA9") << 9,   # the others high
                    self.magic, 0x301 if s is True else 0x300]   # bits 8-15 a trip reason, not keyed
        return []


def test_tx_check_reads_the_records_flag_and_distrusts_a_bad_magic():
    c = check()
    assert c.why(TxBus([True]), "start", "now") == "keyed now (pmr171_txlast)"
    assert c.why(TxBus([False]), "start", "now") is None
    for m in (0x54584C33, 0x54584C32, 0x54584C31):
        assert c.why(TxBus([False], magic=m), "halts", "now") is None
    assert "can't be read now" in c.why(TxBus([False], magic=0), "bands", "now")
    assert c.field() == "tx_reads=6 tx_off=4 start=1 bands=0 halts=3"
    assert c.line() == ("TX read 6 times, off 4 times (1 at the start, 0 between bands, 3 in halts): "
                        "PB1 and PA9 low, pmr171_txlast not keyed")


@pytest.mark.parametrize("pin,band", [("PB1", "HF"), ("PA9", "VHF/UHF")])
def test_a_tx_key_line_high_is_keyed_whatever_the_record_says(pin, band):
    # review-342-3 high 1: the record is set after the drive is on, and in cached RAM
    c = check()
    assert c.why(TxBus([pin]), "start", "now") == "keyed now (%s high, %s)" % (pin, band)
    assert c.why(TxBus([pin], magic=0), "start", "now") == "keyed now (%s high, %s)" % (pin, band)
    calls = []
    with pytest.raises(sc.Refused, match="keyed at the start .%s high.*nothing halted" % pin):
        sc.read_bands(TxBus([pin]), "frame", ["a", "b"], sess=fake_session(calls), tx=check())
    assert calls == []
    with pytest.raises(sc.Refused, match="keyed mid-read .%s high.* after 1 of 2 bands" % pin):
        sc.read_bands(TxBus([False, pin]), "frame", ["a", "b"], sess=fake_session(calls), tx=check())
    assert len(calls) == 1


def firmware(*path):
    with open(os.path.join(HERE, "..", "..", *path)) as f:
        return f.read()


def test_the_tx_key_lines_are_the_firmwares_own_table():
    c, h = firmware("firmware", "txswitch", "txswitch.c"), firmware("firmware", "txswitch", "txswitch.h")
    rows = re.findall(r"\{ \.model = (\w+), \.variant = (\w+),\s*\.key = "
                      r"\{ \{ P(\w), (\d+) \}, \{ P(\w), (\d+) \} \}", c)
    assert len(rows) == c.count(".model = ") == len(sc.TX_PINS) > 0
    for name, variant, hp, hn, vp, vn in rows:
        assert variant == "TXSW_ANY_VARIANT"                     # TX_PINS has no variant: a row for one needs it
        model = int(re.search(r"#define %s\s+(\d+)u" % name, h).group(1))
        port = lambda p: 0x58020000 + 0x400 * (ord(p) - ord("A"))
        assert sc.TX_PINS[model] == ((port(hp), int(hn), "P%s%s" % (hp, hn), "HF"),
                                     (port(vp), int(vn), "P%s%s" % (vp, vn), "VHF/UHF"))


def test_the_firmwares_record_magic_is_known():
    # review-342-3 medium 3: batch 4's TXL4 was refused at every read
    m = re.search(r"#define METERS_TXLAST_MAGIC\s+(0x[0-9A-Fa-f]+)u", firmware("firmware", "meters", "meters.h"))
    assert int(m.group(1), 16) in sc.TX_MAGICS


class Words:
    """A bus of plain words, read only."""
    def __init__(self, words):
        self.words = words

    def exec(self, ops):
        return [self.words[a] for _, a in ops]


def test_the_model_id_picks_the_key_lines_and_an_unknown_one_is_refused():
    assert sc.model_pins(Words({0x24000190: 0x00060000}), 0x24000192) is sc.TX_PINS[6]
    for w in (0x00FF0606, 0x00000606, 0x00050606):               # 0xFF not set, 0 the Q900, 5
        with pytest.raises(sc.Refused, match="has no TX key lines .*nothing halted"):
            sc.model_pins(Words({0x24000190: w}), 0x24000192)


@pytest.mark.parametrize("hold", [0x2001F000, None])
def test_read_bands_refuses_to_start_while_keyed(hold):
    # fix-342-6: keyed at band 1 used to read every band with the halts alone, TX never read again
    bus, calls = TxBus([True]), []
    with pytest.raises(sc.Refused, match="keyed at the start .*did not start, nothing halted"):
        sc.read_bands(bus, "frame", ["a", "b"], hold=hold, seq=7, clock=lambda: 0.0,
                      sess=fake_session(calls), tx=check())
    assert calls == [] and bus.tx_reads == 1 and bus.writes == []
    with pytest.raises(sc.Refused, match="TX state can't be read at the start"):
        sc.read_bands(TxBus([False], magic=0), "probe", [None], sess=fake_session(calls), tx=check())
    assert calls == []


def test_read_bands_stops_and_ends_the_hold_when_keyed_mid_read():
    bus, calls = TxBus([False, False, True]), []
    with pytest.raises(sc.Refused, match="keyed mid-read .* after 2 of 4 bands"):
        sc.read_bands(bus, "frame", ["a", "b", "c", "d"], hold=0x2001F000, seq=1, clock=lambda: 0.0,
                      sess=fake_session(calls), tx=check())
    assert calls == [("a", 0x2001F000, 1), ("b", 0x2001F000, 2)]
    assert bus.writes == [(0x2001F000, 0)]


def test_read_bands_reads_the_tx_state_before_every_band_held_or_not():
    bus, calls, t = TxBus([False] * 3), [], iter([0.0, 1.0, 2.0, 95.0])
    sc.read_bands(bus, "frame", ["a", "b", "c"], hold=0x2001F000, seq=1, clock=lambda: next(t),
                  total=90.0, sess=fake_session(calls), tx=check())
    assert bus.tx_reads == 3 and [c[1] for c in calls] == [0x2001F000, 0x2001F000, None]


def test_read_bands_without_a_hold_stops_at_a_key_up_between_bands():
    bus, calls = TxBus([False, False, True]), []
    with pytest.raises(sc.Refused, match="keyed mid-read .*after 2 of 3 bands$"):
        sc.read_bands(bus, "frame", ["a", "b", "c"], sess=fake_session(calls), tx=check())
    assert [c[0] for c in calls] == ["a", "b"] and bus.writes == []


TXL4 = 0x54584C34


class TxHaltBus(HoldBus):
    """HoldBus with the TX key lines and the last key-up's record at TX_AT, read halted or not:
    keyed from halt keyed_at on (None: never), shown by the record or by the line pin names, the
    record then still off; log: each halt, TX read, other halted read and resume, in order.
    tx_fails and state_fails: that halted read ends in a RunError, or in the exception given."""
    resume_cmd = "openocd -c init -c halt -c resume -c shutdown"

    def __init__(self, keyed_at=None, pin=None, magic=TXL4, tx_fails=None, state_fails=None, resume_fails=0, **kw):
        HoldBus.__init__(self, **kw)
        self.keyed_at, self.log, self.key_line, self.magic = keyed_at, [], pin, magic
        self.tx_fails, self.state_fails, self.resume_fails = tx_fails, state_fails, resume_fails

    def halt(self):
        HoldBus.halt(self)
        self.log.append("halt")

    def resume(self):
        if self.resume_fails:
            self.resume_fails -= 1
            self.log.append("resume failed")
            raise sc.RunError("link lost")
        HoldBus.resume(self)
        self.log.append("resume")

    def exec(self, ops):
        if ops == TX_OPS:
            if self.halted_ and self.tx_fails:
                raise self.tx_fails
            k = self.keyed_at is not None and self.halts >= self.keyed_at
            self.log.append("tx keyed" if k else "tx")
            return [(k and self.key_line == "PB1") << 1, (k and self.key_line == "PA9") << 9, self.magic,
                    0x301 if k and not self.key_line else 0x300]
        if self.halted_:
            if self.state_fails and len(ops) == len(sc.STATE_READS):
                raise self.state_fails
            self.log.append("ops")
        return HoldBus.exec(self, ops)


@pytest.mark.parametrize("pin", [None, "PB1", "PA9"])
def test_a_key_up_during_the_echo_poll_is_found_at_the_halt_and_resumed_at_once(pin):
    b = TxHaltBus(keyed_at=1, pin=pin, panel=Panel("pi3", frame_bytes(1100)), sr=0x101a)
    with pytest.raises(sc.Refused, match="keyed at halt 1 .*resumed at once"):
        sc.session(b, "frame", (0, 0, 44, 25), wait=lambda s: None, info={}, hold=HOLD_AT, seq=5, tx=check())
    assert b.log == ["halt", "tx keyed", "resume"] and not b.halted_ and b.writes == []


def test_an_untrusted_record_found_halted_is_refused_and_resumed():
    b = TxHaltBus(magic=0, panel=Panel("pi3", frame_bytes(1100)), **IDLE)
    with pytest.raises(sc.Refused, match="can't be read at halt 1 .*resumed at once"):
        sc.session(b, "frame", (0, 0, 44, 25), wait=lambda s: None, tx=check())
    assert b.log == ["halt", "tx", "resume"] and not b.halted_ and b.writes == []


class Stop(BaseException):
    """run.py's Stopped: a stop signal."""


@pytest.mark.parametrize("err", [sc.RunError("link lost"), Stop()])
@pytest.mark.parametrize("where", ["halt", "tx_fails", "state_fails", "resume"])
def test_an_error_or_a_stop_anywhere_in_a_halt_resumes_the_core(where, err):
    # review-342-3 high 2: an error at the halt, the TX read or the state read left the core halted
    kw = {where: err} if where.endswith("fails") else {}
    b = TxHaltBus(panel=Panel("pi3", frame_bytes(1100)), **dict(IDLE, **kw))
    if where == "halt":
        def broken(bus):                                       # halted, then the DHCSR read fails
            raise err
        b.on_halt = broken
    elif where == "resume":                                    # the first resume, then a retry
        real, first = b.resume, [err]

        def resume():
            if first:
                raise first.pop()
            real()
        b.resume = resume
        if isinstance(err, sc.RunError):                       # a later try resumed: the read is good
            assert sc.session(b, "frame", (0, 0, 44, 25), wait=lambda s: None, tx=check())[2] is True
            assert not b.halted_
            return
    with pytest.raises(type(err)):
        sc.session(b, "frame", (0, 0, 44, 25), wait=lambda s: None, tx=check())
    assert not b.halted_ and b.log[-1] == "resume"


def test_a_resume_that_keeps_failing_says_so_with_the_command_to_run():
    b = TxHaltBus(tx_fails=sc.RunError("probe gone"), resume_fails=99, **IDLE)
    with pytest.raises(sc.ResumeFailed) as e:
        sc.session(b, "frame", (0, 0, 44, 25), wait=lambda s: None, tx=check())
    assert b.log == ["halt"] + ["resume failed"] * sc.RESUME_TRIES and b.halted_
    assert "CORE MAY STILL BE HALTED" in str(e.value) and b.resume_cmd in str(e.value)


def test_a_key_up_during_the_guards_retries_is_found_at_that_halt():
    b = TxHaltBus(keyed_at=3, cr1=1)                           # SPE 1: the idle guard refuses each halt
    with pytest.raises(sc.Refused, match="keyed at halt 3 "):
        sc.session(b, "frame", (0, 0, 44, 25), tries=10, wait=lambda s: None, rnd=lambda: 0.0, tx=check())
    assert b.halts == 3 and b.log[-3:] == ["halt", "tx keyed", "resume"] and not b.halted_
    assert b.log[:4] == ["halt", "tx", "ops", "resume"] and b.writes == []


def test_a_key_up_between_bands_is_found_at_the_next_halt():
    # band 1 read; the key-up after the core-running check before band 2, so band 2's halt finds it
    b = TxHaltBus(panel=Panel("pi3", frame_bytes(1100)), **IDLE)
    b.on_halt = lambda bus: setattr(bus, "keyed_at", 2) if bus.halts == 2 else None
    with pytest.raises(sc.Refused, match="keyed at halt 1 "):
        sc.read_bands(b, "frame", sc.band_regions((0, 0, 44, 25)), tx=check())
    assert b.halts == 2 and b.log[-3:] == ["halt", "tx keyed", "resume"] and not b.halted_


def test_a_whole_read_counts_its_tx_reads():
    b, c = TxHaltBus(panel=Panel("pi3", frame_bytes(1100)), **IDLE), check()
    regions = sc.band_regions((0, 0, 44, 25))
    sc.read_bands(b, "frame", regions, tx=c)
    n = len(regions)
    assert n > 1 and c.field() == "tx_reads=%d tx_off=%d start=1 bands=%d halts=%d" % (2 * n, 2 * n, n - 1, n)


class RowBus(TxHaltBus):
    """screen_row's whole bus: the model id's word, and OcdTcl's constructor, argv and close."""
    argv, model, kw, unresumed, late = ["openocd"], 6, {}, None, False

    def __init__(self, *a):
        TxHaltBus.__init__(self, panel=Panel("pi3", frame_bytes(1100)), **dict(IDLE, **self.kw))
        RowBus.last = self

    def exec(self, ops):
        if ops == [("r", MODEL_AT & ~3)]:
            return [self.model << 8 * (MODEL_AT & 3)]
        return TxHaltBus.exec(self, ops)

    def close(self):
        return 0, "log"


MODEL_AT = 0x24000192


class Rec:
    def __init__(self):
        self.lines = []

    def session(self, *a):
        pass

    def add(self, *ln):
        self.lines += ln


@pytest.fixture
def row(monkeypatch, tmp_path):
    """run.screen_row on RowBus: only the ELF's symbols, its image check, the guards and openocd
    are stood in for, so the TX check runs as run.py wires it (review-342-3 medium 5)."""
    m = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(m)
    symbols = {"pmr171_txlast": TX_AT, "pmr171_rfpath_model": MODEL_AT, "pmr171_scrhold": HOLD_AT}
    real = m.read_bands
    monkeypatch.setattr(m, "OcdTcl", type("RowBusHere", (RowBus,), {}))
    monkeypatch.setattr(m, "read_bands", lambda *a, **k: real(*a, clock=lambda: 0.0, **k))
    monkeypatch.setattr(run, "load_screen", lambda: m)
    monkeypatch.setattr(run, "run_guards", lambda rec: (None, "guards ok"))
    monkeypatch.setattr(run, "other_openocd", lambda: [])
    monkeypatch.setattr(run, "openocd_exe", lambda: "/usr/bin/openocd")
    monkeypatch.setattr(run, "nm_symbol", lambda elf, sym: (symbols.get(sym), 1, 0))
    monkeypatch.setattr(run, "image_differs", lambda bus, sc, elf: None)
    args = type("A", (), {"region": "0,0,44,25", "out": str(tmp_path / "r.png"), "dry_run": False, "write": True,
                          "dummy": None, "runs_dir": str(tmp_path), "probe": False, "elf": "fw.elf",
                          "band": None, "no_hold": False})()

    def go(symbols_=None, differs=None, model=6, **kw):
        symbols.update(symbols_ or {})
        monkeypatch.setattr(RowBus, "kw", kw)
        monkeypatch.setattr(RowBus, "model", model)
        monkeypatch.setattr(run, "image_differs", lambda bus, sc, elf: differs)
        rec = Rec()
        return run.screen_row(args, rec, str(tmp_path)), rec
    go.args = args
    return go


def test_run_row_reads_tx_and_says_how_often(row):
    (rc, lines), rec = row()
    n = len(sc.band_regions((0, 0, 44, 25)))
    assert rc == 0 and lines[1] == (
        "TX read %d times, off %d times (1 at the start, %d between bands, %d in halts): PB1 and PA9 low, "
        "pmr171_txlast not keyed" % (2 * n, 2 * n, n - 1, n)), lines
    assert "tx_reads=%d tx_off=%d start=1 bands=%d halts=%d" % (2 * n, 2 * n, n - 1, n) in rec.lines


@pytest.mark.parametrize("no_hold", [False, True])
@pytest.mark.parametrize("pin", [None, "PB1", "PA9"])
def test_run_row_refuses_a_keyed_radio(row, pin, no_hold):
    row.args.no_hold = no_hold
    with pytest.raises(run.Refused, match="keyed at the start"):
        row(keyed_at=0, pin=pin)
    assert RowBus.last.halts == 0 and RowBus.last.writes == [] and RowBus.last.reqs in ([], [0])
    with pytest.raises(run.Refused, match="keyed at halt 1 "):
        row(keyed_at=1, pin=pin)
    assert RowBus.last.halts == 1 and not RowBus.last.halted_ and RowBus.last.writes == []


def test_run_row_refuses_what_hides_the_tx_state(row):
    for sym in ("pmr171_txlast", "pmr171_rfpath_model"):
        with pytest.raises(run.Refused, match="has no %s" % sym):
            row({sym: None})
        row.args.elf, elf = None, row.args.elf
        with pytest.raises(run.Refused, match="name the running image's ELF"):
            row()
        row.args.elf = elf
        row({"pmr171_txlast": TX_AT, "pmr171_rfpath_model": MODEL_AT})
    for model in (0, 5, 0xFF):
        with pytest.raises(run.Refused, match="model id %d .*nothing halted" % model):
            row(model=model)
        assert RowBus.last.halts == 0 and RowBus.last.writes == []
    with pytest.raises(run.Refused, match="the image is another: .*nothing halted"):
        row(differs="the image is another")
    assert RowBus.last.halts == 0 and RowBus.last.writes == []


def test_run_row_says_loudly_when_the_core_may_be_halted(row, capsys):
    with pytest.raises(run.RunError, match="CORE MAY STILL BE HALTED"):
        row(tx_fails=sc.RunError("probe gone"), resume_fails=99)
    assert "*** THE RADIO'S CORE MAY STILL BE HALTED" in capsys.readouterr().err


def test_run_row_with_its_terminal_closed_still_ends_with_the_loud_error(row, monkeypatch):
    class Closed:
        def write(self, s):
            raise BrokenPipeError(32, "Broken pipe")

        flush = write
    monkeypatch.setattr(run.sys, "stderr", Closed())
    with pytest.raises(run.RunError, match="CORE MAY STILL BE HALTED"):     # main puts it in the record
        row(tx_fails=sc.RunError("probe gone"), resume_fails=99)


class Link:
    """A socket to openocd's Tcl port: each send takes the next reply; an exception is raised at
    the read, its reply still to come (late, for a reader that kept this connection)."""
    def __init__(self, replies):
        self.replies, self.sent, self.closed = replies, [], False

    def settimeout(self, s):
        pass

    def sendall(self, b):
        self.sent.append(b)

    def recv(self, n):
        r = self.replies.pop(0)
        if isinstance(r, BaseException):
            raise r
        return r + b"\x1a"

    def close(self):
        self.closed = True


@pytest.mark.parametrize("err", [TimeoutError("timed out"), Stop()])
def test_a_late_reply_is_not_taken_for_the_next_calls(monkeypatch, err):
    old, new = Link([err, b"late"]), Link([b"", b"0x00030003", b"", b"0x00010001"])
    bus = sc.OcdTcl.__new__(sc.OcdTcl)
    bus.sock, bus.port = old, 1234
    monkeypatch.setattr(sc.socket, "create_connection", lambda at, timeout: new if at == ("127.0.0.1", 1234) else None)
    with pytest.raises(sc.RunError if isinstance(err, OSError) else Stop):
        bus.exec([sc.R(0x24000000)])
    assert old.closed and bus.sock is None
    with pytest.raises(sc.RunError, match="did not resume"):    # S_HALT still set
        bus.resume()
    bus.resume()
    assert new.sent[0] == b"resume\x1a" and len(new.sent) == 4


STALE_SR = 0x1002 | sc.DXP | sc.RXWNE | 1 << 13                  # radio-342-2: SPE 0, the FIFO not empty


@pytest.mark.parametrize("sr", [STALE_SR, 0x00018007])   # 00018007: radio-342 run 5, every band
def test_idle_guard_takes_the_fifo_bits_at_spe_0_held_or_not(sr):
    st = Bus(cr1=0, sr=sr).r
    assert sc.idle_guard(st) is None
    st[(sc.SPI2, sc.SPI_CR1)] = sc.SPE                         # SPE 1 is still refused
    assert sc.idle_guard(st) == "SPI2 is on (SPE 1)"
    st[(sc.SPI2, sc.SPI_CR1)], st[(sc.SPI2, sc.SPI_SR)] = 0, sr | sc.OVR   # a flag the read can't put back
    assert "flag set" in sc.idle_guard(st)
    st[(sc.SPI2, sc.SPI_SR)], st[(sc.DMA1, sc.S4CR)] = sr, sc.DMA_EN       # a panel DMA run in flight
    assert sc.idle_guard(st) == "the panel DMA stream is on"


def test_a_held_band_drains_a_stale_fifo_and_is_read_at_the_first_halt():
    b, info = HoldBus(panel=Panel("pi3", frame_bytes(1100)), sr=0x101a), {}
    b.held_sr, b.stale = STALE_SR, 3
    st, out, ok = sc.session(b, "frame", (0, 0, 44, 25), wait=lambda s: None, info=info, hold=HOLD_AT, seq=41)
    assert ok and info["held"] is True and info["tries"] == 1 and b.halts == 1 and b.stale == 0
    assert info["diffs"] == []


def test_a_lapsed_hold_reads_at_spe_0_and_drains_the_fifo_first():
    # fix-342-6: a lapsed hold used to refuse on the FIFO bits SPE 0 makes meaningless
    b, info = HoldBus(panel=Panel("pi3", frame_bytes(1100)), sr=0x101a), {}
    b.held_sr, b.stale = STALE_SR, 3

    def lapse(bus):
        bus.idle = 0                                           # the firmware's 2 s ran out
    b.on_halt = lapse
    st, out, ok = sc.session(b, "frame", (0, 0, 44, 25), tries=3, wait=lambda s: None, info=info, hold=HOLD_AT, seq=41)
    assert ok and info["tries"] == 1 and b.stale == 0


def test_without_a_hold_a_stale_fifo_is_drained_and_read():
    b, info = Bus(Panel("pi3", frame_bytes(1100)), cr1=0, sr=STALE_SR), {}
    b.stale = 3
    st, out, ok = sc.session(b, "frame", (0, 0, 44, 25), tries=3, wait=lambda s: None, info=info)
    assert ok and info["tries"] == 1 and b.stale == 0 and info["diffs"] == []


def test_read_ops_drain_first_only_with_a_stale_fifo_and_always_after_the_frames():
    st = Bus(cr1=0, sr=0x1002).r
    drains = lambda ops: [o for o in ops if o[0] == "d"]
    assert drains(sc.spi_read_ops(st, sc.RAMRD, 10)) == [("d", sc.DRAIN_CAP, 32)]
    st[(sc.SPI2, sc.SPI_SR)], st[(sc.SPI2, sc.SPI_CFG1)] = STALE_SR, 0x7
    ops = sc.spi_read_ops(st, sc.RAMRD, 10)
    assert drains(ops) == [("d", sc.DRAIN_CAP, 8), ("d", sc.DRAIN_CAP, 32)]
    assert ops.index(("d", sc.DRAIN_CAP, 8)) < [o[0] for o in ops].index("x")
    sc.check_ops(st, ops, spi=True)
    with pytest.raises(sc.Refused):
        sc.check_ops(st, [("d", sc.DRAIN_CAP + 1, 8)], spi=True)


def test_ocdtcl_refuses_a_fifo_still_not_empty_after_the_drain():
    o = object.__new__(sc.OcdTcl)
    o.cmd = lambda script: "0x%x" % (sc.RXP | sc.RXWNE | 0x1002)
    with pytest.raises(sc.RunError, match="receive FIFO not empty after 16 reads"):
        o.exec([("d", 16, 32)])
    o.cmd = lambda script: "0x1002"
    assert o.exec([("d", 16, 32)]) == []


def test_drain_script_reads_rxdr_while_the_fifo_shows_a_frame():
    t = sc.drain_script(16, 8)
    assert "$_i < 16" in t and "0x%08x 8 1" % (sc.SPI2 + sc.SPI_RXDR) in t
    assert "& 0x%x" % (sc.RXP | sc.RXWNE | sc.RXPLVL) in t
    assert "& 0x%x" % (sc.RXP | sc.RXWNE) in sc.drain_script(16, 32)


# fix-342-5: radio-342-4 read SR 00018007 with SPE 0 after every band, saved 00010002 (band 1) or
# 00018007 (later bands), and flagged each restore DIFFERS though the IFCR flags matched
RUN4_SPE0 = 1 << 16 | sc.RXWNE | sc.DXP | 1 << 1 | sc.RXP       # CTSIZE 1, RXWNE, DXP, TXP, RXP


@pytest.mark.parametrize("saved", [0x00010002, RUN4_SPE0])
def test_the_restore_leaves_out_sr_bits_no_write_sets(saved):
    st = Bus(cr1=0, sr=saved).r
    back = [st[(sc.SPI2, o)] for o in sc.SPI_BACK[:-1]] + [RUN4_SPE0]
    pins = [st[(sc.GPIOI, sc.MODER)], st[(sc.GPIOI, sc.ODR)], st[(sc.GPIOD, sc.ODR)], st[(sc.GPIOD, sc.MODER)]]
    assert sc.differences(st, back, pins) == [] and sc.spi_restored(st, back)
    back[-1] |= sc.EOT                                         # a flag the restore clears is still named
    assert sc.differences(st, back, pins) == [
        "SPI2 SR saved %08x written (IFCR) read back %08x" % (saved, RUN4_SPE0 | sc.EOT)]


class Run4Bus(HoldBus):
    """The radio in radio-342-4: once SPI2 has run, SR reads 00018007's status bits with SPE 0."""
    ran = False

    def read(self, a):
        v = HoldBus.read(self, a)
        if a == sc.SPI2 + sc.SPI_SR and self.ran and not self.r[(sc.SPI2, sc.SPI_CR1)] & sc.SPE:
            v |= RUN4_SPE0
        return v

    def write(self, a, v, width=32):
        if a == sc.SPI2 + sc.SPI_CR1 and v & sc.SPE:
            self.ran = True
        return HoldBus.write(self, a, v, width)


@pytest.mark.parametrize("ran", [False, True])                  # band 1, then a band after another
def test_a_held_band_with_the_radios_spe_0_status_bits_restores_as_saved(ran):
    b, info = Run4Bus(panel=Panel("pi3", frame_bytes(1100)), sr=0x101a), {}
    b.held_sr, b.ran = 0x00010002, ran
    st, out, ok = sc.session(b, "frame", (0, 0, 44, 25), wait=lambda s: None, info=info, hold=HOLD_AT, seq=41)
    assert info["held"] is True and info["diffs"] == [] and ok


# fix-342-8 (review-342-4): the whole path with the real openocd on its dummy adapter, a file standing
# in for the core. ocd-dummy is a script that names the dummy adapter ahead of its arguments: openocd keeps the
# first adapter it's given, so run.py's own configuration can't bring a real probe back (review-342-5 medium 3).
# tools/testguard.py lets a test run that script, whole and named in OPENPMR_TEST_OPENOCD, and no other openocd.
# The process calls itself ocd-dummy, so a run on the radio meanwhile isn't refused.
OCD_SCRIPT = """#!/bin/sh
exec %s -c "adapter driver dummy" "$@"
"""
OCD_CFG = """set f [open /proc/self/comm w]; puts -nonewline $f ocd-dummy; close $f
adapter speed 100
transport select jtag
rename init real_init
proc init {} { real_init; uplevel #0 {source "@/core.tcl"} }
"""
OCD_CORE = """proc put {name v} { set f [open "@/$name" w]; puts -nonewline $f $v; close $f }
proc get {name} { set f [open "@/$name"]; set v [read $f]; close $f; return $v }
proc halt {} { put core halted; return }
proc resume {} {
    if {[file exists "@/stuck"] && [set n [get stuck]] ne "0"} {
        if {$n ne ""} { put stuck [expr {$n - 1}] }
        error "no link"
    }
    put core running; return
}
proc reset {how} { put reset $how; if {[file exists "@/noreset"]} { error "no link" }; put core running; return }
proc write_memory {args} { put wrote 1 }
proc read_memory {a w n} { if {$a == 0xE000EDF0 && [get core] eq "halted"} { return 0x00020000 }; return 0 }
set f [open /proc/self/stat]; put pid [lindex [read $f] 0]; close $f
"""
OCD_CHILD = """import importlib.util, signal, sys, time, types
here, tmp, mode = sys.argv[1:]
spec = importlib.util.spec_from_file_location("pmr171_run", here + "/run.py")
run = importlib.util.module_from_spec(spec)
spec.loader.exec_module(run)
run.OPENOCD_CFG = ["-f", tmp + "/dummy.cfg", "-c", "gdb_port disabled", "-c", "tcl_port disabled",
                   "-c", "telnet_port disabled"]
rec = types.SimpleNamespace(session=lambda *a: None, add=lambda *a: None)
for s in (signal.SIGTERM, signal.SIGINT, signal.SIGHUP):
    signal.signal(s, run.on_stop)
if mode == "runner":                    # a reset or write row's one session: halt, work, resume
    run.openocd(["init", "halt", "sleep 1500", "resume", "shutdown"], 20, rec, "row")
    sys.exit(0)
m = run.load_screen()
m.model_pins = lambda bus, at: ()
m.TxCheck = lambda at, pins: types.SimpleNamespace(why=lambda *a: None, line=lambda: "", field=lambda: "")


def mid_halt(bus):
    if mode == "gap":                   # a stop between the last probe reply and the resume call
        m.resume_core, real = lambda *a: run.on_stop(signal.SIGTERM, None), m.resume_core
        bus.close = lambda close=bus.close: (setattr(m, "resume_core", real), close())[1]
        raise m.Refused("the halt ends")
    if mode == "touched":               # a panel pin written
        bus.exec([m.W(m.GPIOI + 0x18, 1)])
    while True:
        bus.exec([m.R(m.DHCSR)])
        time.sleep(0.01)


m.read_state = mid_halt
run.load_screen = lambda: m
run.nm_symbol = lambda elf, sym: (0x24001000, 4, 0)
run.image_differs = lambda *a: None
run.run_guards = lambda rec: (None, "guards ok")
run.other_openocd = lambda: []
args = types.SimpleNamespace(region=None, out=None, dry_run=False, write=True, dummy=None, runs_dir=tmp,
                             probe=False, elf="fw.elf", band=None, no_hold=True)
try:
    run.screen_row(args, rec, tmp)
except run.RunError as e:
    print(e, file=sys.stderr)
    sys.exit(1)
"""


def gone(pid):
    try:
        with open("/proc/%d/stat" % pid) as f:
            return f.read().rsplit(")", 1)[1].split()[0] == "Z"
    except OSError:
        return True


def until(what, s=15):
    end = time.monotonic() + s
    while not what() and time.monotonic() < end:
        time.sleep(0.02)
    return what()


def on_usb(devices="/sys/bus/usb/devices", nodes="/dev/bus/usb"):
    """What of a probe or the radio is on USB, "" for none. An empty or missing list is none only on a Linux
    with no USB device nodes either (a sandbox): a computer with USB lists its own hubs."""
    seen, found = 0, []
    for d in sorted(os.listdir(devices)) if os.path.isdir(devices) else []:
        try:
            v, p = [open(os.path.join(devices, d, f)).read().strip().lower() for f in ("idVendor", "idProduct")]
        except OSError:
            continue
        seen += 1
        what = ("an ST-Link" if v == "0483" and p.startswith("37") else "a J-Link" if v == "1366" else
                "the radio" if (v, p) == ("5680", "5740") else None)
        if what:
            found.append("%s (%s:%s)" % (what, v, p))
    if not seen and (not sys.platform.startswith("linux") or os.path.isdir(nodes) and os.listdir(nodes)):
        found.append("not known: no USB list")
    return ", ".join(found)


def cannot_run(why):
    """A skip, but a failure in the merge check (tools/merge-check.sh sets PMR171_MERGE_CHECK): there these
    tests must not stop running unnoticed."""
    (pytest.fail if os.environ.get("PMR171_MERGE_CHECK") else pytest.skip)(why)


def ocd_dummy(path, exe):
    path.write_text(OCD_SCRIPT % shlex.quote(os.path.realpath(exe)))
    path.chmod(0o755)
    return str(path)


class Ocd:
    def __init__(self, tmp):
        self.tmp = tmp
        usb, exe = on_usb(), shutil.which("openocd")
        if usb:
            cannot_run("on USB: " + usb)
        if not exe or subprocess.run([ocd_dummy(tmp / "ocd-dummy", exe), "-c", "shutdown"], stdin=subprocess.DEVNULL,
                                     stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL, timeout=20).returncode:
            cannot_run("no openocd with the dummy adapter")
        for name, text in (("dummy.cfg", OCD_CFG), ("core.tcl", OCD_CORE), ("child.py", OCD_CHILD)):
            (tmp / name).write_text(text.replace("@", str(tmp)))

    def core(self):
        return (self.tmp / "core").read_text() if (self.tmp / "core").exists() else None

    def start(self, mode="screen", *wrap, err=None):
        """The child in a session of its own, returned once the core is halted. err: its stderr, else a file."""
        with open(self.tmp / "err", "w") if err is None else os.fdopen(err, "w") as err:
            self.p = subprocess.Popen([*wrap, sys.executable, "-I", str(self.tmp / "child.py"), HERE, str(self.tmp), mode],
                                      stdin=subprocess.DEVNULL, stdout=subprocess.DEVNULL, stderr=err, start_new_session=True)
        if mode != "gap":
            assert until(lambda: self.core() == "halted"), (self.tmp / "err").read_text()
        if mode == "touched":
            assert until(lambda: (self.tmp / "wrote").exists())
        return self.p

    def ended(self):
        """The core's state and whether openocd has ended, up to 3 s after the child."""
        pid = int((self.tmp / "pid").read_text())
        return until(lambda: gone(pid), 3) and self.core()

    def stop(self):
        for pid in [self.p.pid] + [int(f.read_text()) for f in [self.tmp / "pid"] if f.exists()]:
            if not gone(pid):
                os.kill(pid, signal.SIGKILL)
        self.p.wait()


@pytest.fixture
def ocd(tmp_path, monkeypatch):
    o = Ocd(tmp_path)
    monkeypatch.setenv("OPENPMR_TEST_OPENOCD", str(tmp_path / "ocd-dummy"))
    yield o
    if hasattr(o, "p"):
        o.stop()


@pytest.mark.parametrize("mode", ["screen", "runner"])
@pytest.mark.parametrize("sig", ["TERM", "HUP", "INT"])
@pytest.mark.parametrize("to", ["group", "alone"])
def test_a_stop_in_a_halt_resumes_the_core_and_ends_openocd(ocd, mode, sig, to):
    n = getattr(signal, "SIG" + sig)
    p = ocd.start(mode)
    (os.killpg if to == "group" else os.kill)(p.pid, n)
    assert p.wait(20) == 128 + n and ocd.ended() == "running", (ocd.tmp / "err").read_text()


@pytest.mark.parametrize("mode", ["screen", "runner"])
@pytest.mark.parametrize("sig", ["TERM", "HUP", "INT"])
@pytest.mark.parametrize("far", ["pty", "pipe"])
def test_a_stop_with_the_terminal_or_pipe_closed_resumes_the_core(ocd, mode, sig, far):
    n = getattr(signal, "SIG" + sig)
    there, err = os.openpty() if far == "pty" else os.pipe()
    p = ocd.start(mode, err=err)
    os.close(there)                     # the terminal's window closed, or `| tee` ended by the same Ctrl-C
    os.killpg(p.pid, n)
    assert p.wait(20) == 128 + n and ocd.ended() == "running"


@pytest.mark.parametrize("mode", ["screen", "runner"])
def test_timeout_in_a_halt_resumes_the_core_and_ends_openocd(ocd, mode):
    p = ocd.start(mode, "timeout", "1.2" if mode == "runner" else "2")
    assert p.wait(20) == 124 and ocd.ended() == "running", (ocd.tmp / "err").read_text()


@pytest.mark.parametrize("mode", ["screen", "runner"])
def test_a_killed_run_leaves_no_openocd_and_the_core_running(ocd, mode):
    p = ocd.start(mode)
    os.killpg(p.pid, signal.SIGKILL)
    p.wait(20)
    assert ocd.ended() == "running" and not (ocd.tmp / "reset").exists()


@pytest.mark.parametrize("noreset", [False, True])
def test_a_run_killed_with_the_panel_pins_written_restarts_the_radio(ocd, noreset):
    p = ocd.start("touched")
    if noreset:                         # the reset fails: the core is resumed as it is
        (ocd.tmp / "noreset").write_text("")
    os.killpg(p.pid, signal.SIGKILL)
    p.wait(20)
    assert ocd.ended() == "running" and (ocd.tmp / "reset").read_text() == "run"


def test_a_stop_with_the_panel_pins_written_never_restarts_the_radio(ocd):
    p = ocd.start("touched")
    os.killpg(p.pid, signal.SIGTERM)
    assert p.wait(20) == 128 + signal.SIGTERM and ocd.ended() == "running" and not (ocd.tmp / "reset").exists()


def test_two_stops_at_once_are_one_unwind(ocd):
    p = ocd.start()
    for s in (signal.SIGTERM, signal.SIGHUP, signal.SIGINT):
        os.killpg(p.pid, s)
    assert p.wait(20) in (128 + signal.SIGTERM, 128 + signal.SIGHUP, 128 + signal.SIGINT)
    assert ocd.ended() == "running"


def test_a_stop_just_before_the_resume_is_resumed_at_the_close(ocd):
    p = ocd.start("gap")
    assert p.wait(20) == 128 + signal.SIGTERM and ocd.ended() == "running", (ocd.tmp / "err").read_text()


def test_a_stop_whose_resumes_fail_says_so_and_ends_openocd(ocd, monkeypatch):
    monkeypatch.setenv("OPENPMR_PROBE", "as set")   # not "yes": the dummy adapter needs none
    p = ocd.start()
    (ocd.tmp / "stuck").write_text("")
    os.killpg(p.pid, signal.SIGTERM)
    assert p.wait(30) == 1 and ocd.ended() == "halted"
    err = (ocd.tmp / "err").read_text()
    assert "*** THE RADIO'S CORE MAY STILL BE HALTED" in err and err.count("***") == 2
    assert "Resume it now with: OPENPMR_PROBE='as set' " in err   # else a guarded computer refuses the command
    assert "run it again" in err and "remove the battery" in err and "turn the radio off" not in err


def test_resumes_that_work_at_the_close_say_the_core_runs(ocd):
    p = ocd.start()
    (ocd.tmp / "stuck").write_text(str(sc.RESUME_TRIES))
    os.killpg(p.pid, signal.SIGTERM)
    assert p.wait(30) == 1 and ocd.ended() == "running"
    err = (ocd.tmp / "err").read_text()
    assert "HALTED" not in err and "the core runs" in err and "%d resumes failed" % sc.RESUME_TRIES in err


def test_the_dummy_adapter_comes_before_run_pys_own_configuration(tmp_path):
    exe = tmp_path / "args"
    exe.write_text("#!/bin/sh\nprintf '%s\\n' \"$@\"\n")
    exe.chmod(0o755)
    out = subprocess.run([ocd_dummy(tmp_path / "ocd-dummy", str(exe)), *run.OPENOCD_CFG], stdin=subprocess.DEVNULL,
                         stdout=subprocess.PIPE, text=True, timeout=20, check=True).stdout.splitlines()
    assert out[:2] == ["-c", "adapter driver dummy"] and "interface/stlink.cfg" in out[2:]


@pytest.mark.parametrize("ids,nodes,want", [
    (["1d6b:0002"], True, ""), (["1d6b:0002", "0483:3748"], True, "an ST-Link (0483:3748)"),
    (["0483:374B"], True, "an ST-Link (0483:374b)"), (["1366:0101"], True, "a J-Link (1366:0101)"),
    (["5680:5740", "1366:1015"], True, "the radio (5680:5740), a J-Link (1366:1015)"), (["0483:5740"], True, ""),
    ([], True, "not known: no USB list"), (None, True, "not known: no USB list"), ([], False, ""), (None, False, "")])
def test_on_usb_names_a_probe_or_the_radio(tmp_path, ids, nodes, want):
    for k, i in enumerate(ids or []):
        d = tmp_path / "devices" / ("1-%d" % k)
        d.mkdir(parents=True)
        for f, v in zip(("idVendor", "idProduct"), i.split(":")):
            (d / f).write_text(v + "\n")
    if ids == []:
        (tmp_path / "devices").mkdir()
    if nodes:
        (tmp_path / "nodes" / "001").mkdir(parents=True)
    assert on_usb(str(tmp_path / "devices"), str(tmp_path / "nodes")) == want


def test_a_skip_is_a_failure_in_the_merge_check(monkeypatch):
    monkeypatch.delenv("PMR171_MERGE_CHECK", raising=False)
    with pytest.raises(pytest.skip.Exception):
        cannot_run("why")
    monkeypatch.setenv("PMR171_MERGE_CHECK", "1")
    with pytest.raises(pytest.fail.Exception):
        cannot_run("why")


def test_an_openocd_whose_port_never_opens_is_ended(ocd):
    cfg = ["-f", str(ocd.tmp / "dummy.cfg"), "-c", "tcl_port disabled", "-c", "gdb_port disabled",
           "-c", "telnet_port disabled"]
    (ocd.tmp / "core.tcl").write_text(OCD_CORE.replace("@", str(ocd.tmp)) + "sleep 9000\n")
    with pytest.raises(sc.RunError, match="did not open"):
        sc.OcdTcl(str(ocd.tmp / "ocd-dummy"), cfg, str(ocd.tmp / "log"), connect_s=1.5)
    assert until(lambda: gone(int((ocd.tmp / "pid").read_text())), 1)


def test_an_openocd_that_is_refused_says_why(tmp_path, monkeypatch):
    exe = tmp_path / "guard"
    monkeypatch.setenv("OPENPMR_TEST_OPENOCD", str(exe))
    exe.write_text("#!/bin/sh\n# standin_openocd.py\necho 'Error: refused: no probe allowed' >&2\nexit 97\n")
    exe.chmod(0o755)
    with pytest.raises(sc.RunError, match=r"ended \(97\) before its Tcl port opened: Error: refused: no probe allowed"):
        sc.OcdTcl(str(exe), ["-c", "tcl_port disabled"], str(tmp_path / "log"))


def test_on_stop_ignores_every_stop_signal_after_the_first():
    old = {s: signal.getsignal(s) for s in (signal.SIGTERM, signal.SIGINT, signal.SIGHUP)}
    try:
        with pytest.raises(run.Stopped):
            run.on_stop(signal.SIGTERM, None)
        assert all(signal.getsignal(s) == signal.SIG_IGN for s in old)
    finally:
        for s, h in old.items():
            signal.signal(s, h)
