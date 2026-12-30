#!/usr/bin/env python3
"""Panel simulator check: builds tools/panelsim/sim on the host (plain cc, the fork's
LCD code with the stubs in stub/), runs each scene, decodes the ST7789V command
stream into a 320x240 RGB565 frame, writes build/panelsim/<scene>.png, and exits 0
only when, for every scene:
  - the start-up matches the Panel start-up line of docs/hardware-reference.md
    (the software reset 0x01 standing in for "reset"), then fills the frame black;
  - every byte goes out with the panel selected, the other SPI2 selects high and
    SPI2 in mode 0; no pixel lands outside its window or the frame;
  - the panel ends awake, on, inverted, backlight on;
  - each box in the scene's manifest holds the colours and counts it lists, and
    every pixel outside the boxes is the black background.
The main scenes (main, lsb, battery) run UHSDR's own main screen, built by
mainbuild.py with arm-none-eabi-gcc and run under qemu-arm-static: the same bus,
start-up and end-state checks, then each area in the manifest (the frequency
digits, the S-meter, the scope and the waterfall, where the layout puts them)
must hold at least its count of non-black pixels.  Fork code must build with no
warnings beyond the firmware build's own (KNOWN_FORK_WARNINGS).
Run: ~/Work/.venv/bin/python -I tools/panelsim/check.py
"""
import concurrent.futures
import multiprocessing
import os
import pathlib
import re
import struct
import subprocess
import sys
import zlib

ROOT = pathlib.Path(__file__).resolve().parents[2]
SIM = ROOT / "tools" / "panelsim"
sys.path.insert(0, str(SIM))
import mainbuild  # noqa: E402  (tools/panelsim/mainbuild.py, -I drops the script folder)
FORK = ROOT / "uhsdr" / "mchf-eclipse"
OUT = ROOT / "build" / "panelsim"
W, H = 320, 240
SCENES = ("boot", "test")
# fix-338: the settings walk runs as this many scenes (sim_main.c's SETWALK_PARTS), each in its own record
SETWALK_PARTS = int(re.search(r"#define SETWALK_PARTS (\d+)u", (SIM / "main" / "sim_main.c").read_text()).group(1))
RELAY_SCENES = ("rlykeys", "rlyauto", "rlyfail", "rlywait", "rlystrobe",
                "tsgrun", "tsgout", "tsgfar", "tsgcool", "tsgnone", "tsgownrun", "tsgown", "tsgownno", "tsgback")   # relays-on-2: main-relays/sim_main.elf (PMR171_TUNER_RELAYS)
MAIN_SCENES = ("main", "sqlshut", "setout", "lsb", "lsbtr", "battery", "batgreen", "batyellow", "fm", "strong", "split", "cwdec", "spec", "wf", "zoom", "l25", "l12", "startup", "startfail",
               "wlpage", "wlpageeu", "wlpageend", "wlmarine", "wlunsure", "wldata", "wllong", "wlchan", "wllongch", "wlmenu", "wlcopy", "wlthere", "wlfull", "wllistcopy", "wlscan", "vswrup", "vswrstep", "vswrtrip", "vswrnone", "txnoaudio", "alspur", "alpanel0", "alpanel1", "alpanel2", "alpanel3", "allinked0", "allinked1", "allinked2", "allinked3", "alfu0", "alfu1", "alfu2", "alfu3", "allist0", "allist1", "allist2", "alset0", "alset1", "alset2", "alset3", "alft80", "alft81", "alft82", "alft83", "alheld", "alheldgone", "alself", "almain1", "almain2", "almain3", "alfulist", "alfulistref", "chanlist", "chandial", "chanclose", "chandialsave", "pickft8", "pickwspr60", "ft8side", "ft8side144", "apps", "set", "setgroups", "setpage", "setedit", "settext", "setdisp", "setsound", "setfm", "setbeacon", "setkoch", "setcoil", "setclip", *(f"setwalk{k}" for k in range(1, SETWALK_PARTS + 1)), "txmeter", "links", "vswr", "vswr2m", "vswrdone", "vswrbad", "vswrlive", "linked", "text", "ft8", "js8", "js8tx", "js8auto", "js8sel", "js8off", "js8to", "js8cq", "js8edit", "js8ready", "js8refuse", "js8wait", "js8air", "js8stop", "js8free", "js8hz", "js8wrong", "wspr", "wsprfull", "wsprpan", "wsprno", "wsprtx", "wsproff", "modes", "modesdigi", "modeshide", "digipage", "digimain", "declist", "decrtty", "decpsk", "decam", "keys", "keysentry", "keysmake", "about", "aboutend", "gps", "gpsnone", "hfssoff", "hfss", "hfssnosync", "hfsschan", "setchlev", "sethopch", "radio", "radiopre", "acall", "acallrun", "acallhell", "music", "gpsrun", "hfssrun", "aprsrun", "musicrun", "keyer", "wsprexit", "wsprback", "ft8exit", "js8exit", "textexit", "wsprapps", "ft8apps", "js8apps", "fulink", "fulinkref", "fulinkout", "fumain", "fuapps", "fuappsref", "fuappsout", "furow", "sulink", "sulinkref", "sulinkout", "sulinkstock", "sulinkstockref", "sulinkstockerase", "sulinkstockfile", "sulinkstockgo", "fulinkkey", "sulinkkey", "promptmenu", "promptapps", "promptnone", "tiletext", "aprsnone", "aprs", "aprsdetail", "aprsmsgs", "tunoff", "tunon", "tunmatch", "tunfail", "modelask", "modelno", "modelyes", "modelown", "modelrx", "modelnone", "txpwr", "pwrstep", "papanel", "papanelend", "menudir", "bandtip", "bandfirst", "bandlist", "keepdial", "chanclear", "chanhint", "chansave", "chanscan", "chanout", "palow", "pafloor", "pafloortx", "pafloorend", "wattpa", "wattlow", "wattmax", "wattmain", "wattnear", "wattnearp", "wattstep", "cwstored", "txoffnote", "mutenote", "bothnote", "rxmark", "txmark", "txread", "txreadsplit", "txback", "rxback", "promptup", "promptgone", "aboutpick", "aboutscroll", "gpscompass",
               "rsopen", "rsrow", "rsask", "rsask2", "rsask3", "rsask4", "rsask5", "rsno", "rsyes", "rsout", "rsnote", "rstxoff",
               "rsleft", "rslong", "rsenc", "rslink", "rsrestore")
# warnings the firmware build itself gives for the same files (build/uhsdr/firmware-pmr171.log)
# (file, message): no line numbers, which move whenever the fork adds code above them
KNOWN_FORK_WARNINGS = (("ui_driver.c:", "warning: variable 'samples' set but not used"),)
PARAM_CMDS = {0x04, 0x09, 0x0A, 0x0C, 0xDA, 0xDB, 0xDC, 0x36, 0x3A, 0x2A, 0x2B, 0xB2, 0xB7, 0xBB, 0xC0, 0xC2, 0xC3, 0xC4, 0xC6, 0xD0, 0xE0, 0xE1}
PLAIN_CMDS = {0x00, 0x01, 0x10, 0x11, 0x20, 0x21, 0x28, 0x29, 0x2C}


# text later covered: listed, not failing, until the covers it finds are fixed (set-fix, 2 Dec 2026)
COVERED_FAILS = True
covers = set()

def build():
    srcs = [SIM / "sim.c"] + [FORK / p for p in (
        "drivers/ui/lcd/ui_lcd_hy28.c", "drivers/ui/lcd/ui_lcd_st7789.c",
        "drivers/ui/lcd/ui_lcd_hy28_fonts.c", "drivers/pmr171/pmr171_font.c", "drivers/pmr171/pmr171_font_tables.c", "drivers/pmr171/pmr171_font_big.c")]
    inc = ["-I" + str(d) for d in (SIM / "stub", FORK / "hardware", FORK / "drivers/ui/lcd", FORK / "drivers/pmr171")]
    cmd = ["cc", "-std=gnu11", "-O1", "-Wall", "-Wno-unused-function", "-DPMR171_BOARD", *inc,
           *map(str, srcs), "-o", str(OUT / "sim")]
    r = subprocess.run(cmd, capture_output=True, text=True, stdin=subprocess.DEVNULL)
    warnings = r.stderr.count("warning:")
    if r.returncode:
        print("host build failed:\n" + "\n".join(r.stderr.splitlines()[:10]))
        sys.exit(1)
    return warnings


def doc_startup():
    """[(cmd or 'reset', [params], delay_ms or None)] up to the final memory write"""
    text = " ".join((ROOT / "docs" / "hardware-reference.md").read_text().split())
    m = re.search(r"\*\*Panel start-up\*\*.*?\):\s*(.*?);\s*then the whole (\d+)x(\d+) window filled black", text)
    if not m or (int(m.group(2)), int(m.group(3))) != (W, H):
        sys.exit("docs/hardware-reference.md: Panel start-up line not found")
    seq = []
    for item in m.group(1).split(";"):
        item = re.sub(r"\([^)]*\)", "", item).strip()
        if item == "reset":
            seq.append(("reset", [], None))
            continue
        c = re.match(r"0x([0-9A-Fa-f]{2})\b(.*)", item)
        if not c:
            sys.exit(f"docs: can't read start-up item {item!r}")
        rest = c.group(2)
        d = re.search(r"wait (\d+) ms", rest)
        rest = re.sub(r"wait \d+ ms", "", rest)
        rng = re.search(r"(\d+)-(\d+)", rest)
        if rng:
            a, b = int(rng.group(1)), int(rng.group(2))
            params = [a >> 8, a & 0xFF, b >> 8, b & 0xFF]
        else:
            params = [int(t, 16) for t in re.findall(r"(?<![\w/])(?:0x)?([0-9A-F]{2})(?![\w/])", rest)]
        seq.append((int(c.group(1), 16), params, int(d.group(1)) if d else None))
    if seq[-1][0] != 0x2C:
        sys.exit("docs: start-up does not end in 0x2C")
    return seq[:-1]


class Panel:
    def __init__(self):
        self.frame = [None] * (W * H)
        self.errors, self.cmds, self.nerr, self.empty, self.areas = [], [], 0, False, []      # cmds: [cmd, params, delay after, pixels written]
        self.madctl = self.colmod = None
        self.sleep, self.on, self.inverted, self.backlight = True, False, False, False
        self.win = (0, W - 1, 0, H - 1)
        self.cmd, self.half, self.pos = None, None, None
        # text later covered: each print's box; owner[i] the print whose pixel i is, cur the print drawing now
        self.owner, self.texts, self.cur, self.tbuf, self.covered = [-1] * (W * H), [], -1, bytearray(), {}
        # bands (UiLcdHy28_BandBegin/End): each goes out as one full-width window; a print a band cuts
        # waits in pending until bands have redrawn all its rows (a redraw), else it is covered at the end
        self.band_rows, self.pending = {}, {}
        # prints made while a band is open (record 0x63): [print, first row, rows, the pixels it drew
        # into the band]; the band's window must send exactly those, else "band sent other pixels"
        self.band_texts, self.bbuf, self.drawn = [], bytearray(), {}

    def err(self, msg):
        self.nerr += 1
        if len(self.errors) < 20:
            self.errors.append(msg)

    def command(self, c):
        self.half = None
        if c not in PARAM_CMDS | PLAIN_CMDS:
            self.err(f"unknown command 0x{c:02X}")
        if c == 0x00:            # NOP: ends a memory write, nothing else
            self.cmd = None
            return
        self.cmds.append([c, [], 0, 0])
        self.cmd = c
        if c == 0x01:
            self.__init_state()
        elif c == 0x11:
            self.sleep = False
        elif c == 0x10:
            self.sleep = True
        elif c in (0x28, 0x29):
            self.on = c == 0x29
        elif c in (0x20, 0x21):
            self.inverted = c == 0x21
        elif c == 0x2C:
            xs, xe, ys, ye = self.win
            if self.madctl != 0x60 or self.colmod != 0x05:
                self.err(f"memory write with MADCTL {self.madctl} COLMOD {self.colmod}: only 0x60 and 0x05 modelled")
            if self.sleep:
                self.err("memory write while asleep")
            if not (xe < W and ye < H):
                self.err(f"window {self.win} outside the frame")
            # an end before its start (a zero-width draw) is harmless until a pixel is sent
            self.empty = xe < xs or ye < ys
            self.pos = (xs, ys)

    def __init_state(self):
        self.madctl = self.colmod = None
        self.sleep, self.on, self.inverted = True, False, False

    def data(self, b):
        c = self.cmd
        if c == 0x2C:
            if self.half is None:
                self.half = b
                return
            pix, self.half = (self.half << 8) | b, None
            x, y = self.pos
            xs, xe, ys, ye = self.win
            if self.empty:
                self.err(f"pixel sent into the empty window {self.win}")
                return
            if y > ye:
                self.err(f"pixel past the end of window {self.win}")
                return
            if 0 <= x < W and 0 <= y < H:
                k = y * W + x
                o = self.owner[k]
                if o >= 0 and o != self.cur:
                    self.cover(o, k, pix)
                self.owner[k] = self.cur   # -1 outside a print: the pixel is no text's now
                self.frame[k] = pix
            else:
                self.err(f"pixel at {x},{y} outside the frame")
            self.cmds[-1][3] += 1
            if xs == 0 and xe == W - 1 and self.cur < 0 and x == xe and y == ye:
                self.band_end(ys, ye)   # a band's window is complete
            self.pos = (x + 1, y) if x < xe else (xs, y + 1)
        elif c in PARAM_CMDS:
            p = self.cmds[-1][1]
            p.append(b)
            if c == 0x36 and len(p) == 1:
                self.madctl = b
            elif c == 0x3A and len(p) == 1:
                self.colmod = b
            elif c in (0x2A, 0x2B) and len(p) == 4:
                a, e = (p[0] << 8) | p[1], (p[2] << 8) | p[3]
                xs, xe, ys, ye = self.win
                self.win = (a, e, ys, ye) if c == 0x2A else (xs, xe, a, e)
        else:
            self.err(f"data byte 0x{b:02X} after command {c}")

    def text(self, b):
        self.tbuf.append(b)
        if len(self.tbuf) > 8 and b == 0:
            t = self.tbuf
            x, y, w, h, bg = t[0] | t[1] << 8, t[2], t[3] | t[4] << 8, t[5], t[6] | t[7] << 8
            s = t[8:-1].decode("utf-8", "replace")
            self.tbuf = bytearray()
            for u in self.texts:   # a print over a whole earlier box is its redraw
                if u[6] and x <= u[0] and u[0] + u[2] <= x + w and y <= u[1] and u[1] + u[3] <= y + h:
                    u[6] = False
            self.texts.append([x, y, w, h, s, bg, True])
            self.cur = len(self.texts) - 1

    def cover(self, o, k, pix):
        # a pixel of print o drawn over: fine when the window clears o's whole box (a redraw)
        # or the pixel was its background or keeps its colour; else o is covered in part
        u = self.texts[o]
        if not u[6]:
            return
        xs, xe, ys, ye = self.win
        ry0, ry1 = self.drawn.get(o, (u[1], u[1] + u[3] - 1))   # a print made in a band drew only its rows there
        if xs <= u[0] and u[0] + u[2] - 1 <= xe and ys <= ry0 and ry1 <= ye:
            u[6] = False
            self.pending.pop(o, None)   # a band's earlier cut is redrawn too (tiletext: the staged clear's first band, then the screen's fill)
            return
        old = self.frame[k]
        band = xs == 0 and xe == W - 1 and self.cur < 0
        if band:
            rows = self.band_rows.setdefault(o, set())
            rows.update(range(max(ys, ry0), min(ye, ry1) + 1))
            if len(rows) >= ry1 - ry0 + 1:   # bands have now redrawn every row of its box
                u[6] = False
                self.pending.pop(o, None)
                return
        if old == u[5] or old == pix or o in self.covered or o in self.pending:
            return
        by = f"the text '{self.texts[self.cur][4]}'" if self.cur >= 0 else f"a draw in x {xs}-{xe} y {ys}-{ye}, colour 0x{pix:04X}"
        (self.pending if band else self.covered)[o] = f"text '{u[4]}' at {u[0]},{u[1]} ({u[2]}x{u[3]}) covered in part at {k % W},{k // W} by {by}"

    def band_text(self, b):
        # record 0x63 at the end of a print made in a band: its first row, its row count, then
        # its box's pixels in those rows as the band holds them, high byte first
        if self.cur < 0:
            self.err("band pixels outside a print")
            return
        self.bbuf.append(b)
        u = self.texts[self.cur]
        cw = max(0, min(u[2], W - u[0]))
        if len(self.bbuf) < 2 or len(self.bbuf) < 2 + 2 * cw * self.bbuf[1]:
            return
        r0, n, d = self.bbuf[0], self.bbuf[1], self.bbuf[2:]
        self.bbuf = bytearray()
        # a print over a whole earlier band print's box is its redraw
        x0, x1, y0, y1 = u[0], u[0] + u[2], u[1], u[1] + u[3]
        inside = lambda v: x0 <= v[0] and v[0] + v[2] <= x1 and y0 <= v[1] and v[1] + v[3] <= y1
        self.band_texts = [e for e in self.band_texts if not inside(self.texts[e[0]])]
        if n:
            self.band_texts.append([self.cur, r0, n, [(d[2 * k] << 8) | d[2 * k + 1] for k in range(cw * n)]])

    def band_end(self, ys, ye):
        # a band's window is sent: each print made in it must be there as it drew it
        keep = []
        for e in self.band_texts:
            o, r0, n, px = e
            if not (ys <= r0 and r0 + n - 1 <= ye):
                keep.append(e)
                continue
            u = self.texts[o]
            cw = len(px) // n
            ks = [(r0 + j) * W + u[0] + i for j in range(n) for i in range(cw)]
            # a pixel it left as its background may be drawn over later, as the covered-text rule allows
            bad = [k for k, v in zip(ks, px) if self.frame[k] != v and v != u[5]]
            if bad:
                self.err(f"band sent other pixels for text '{u[4]}' at {u[0]},{u[1]} ({u[2]}x{u[3]}): "
                         f"{len(bad)} of {len(ks)} differ, the first at {bad[0] % W},{bad[0] // W}")
                continue
            self.drawn[o] = (r0, r0 + n - 1)
            for k in ks:
                self.owner[k] = o   # the print's pixels again: a later draw over them covers it
        self.band_texts = keep

    def feed(self, rec):
        i, n = 0, len(rec)
        while i < n:
            tag = rec[i]
            if tag & 0xF0 == 0x10:
                f, b = tag & 0x0F, rec[i + 1]
                if f & 2:
                    self.err("byte sent with the panel select high")
                if f & 4:
                    self.err("byte sent with another SPI2 select low")
                if f & 8:
                    self.err("byte sent with SPI2 not in mode 0")
                self.data(b) if f & 1 else self.command(b)
                i += 2
            elif tag == 0x30:
                if self.half is not None:
                    self.err("select rose inside a pixel")
                i += 2
            elif tag == 0x40:
                if self.cmds:
                    self.cmds[-1][2] += struct.unpack_from("<I", rec, i + 1)[0]
                i += 5
            elif tag == 0x60:
                self.text(rec[i + 1])
                i += 2
            elif tag == 0x61:
                self.cur = -1
                i += 2
            elif tag == 0x62:   # the scene starts: what start-up drew is no scene's text
                self.owner, self.texts, self.cur, self.covered = [-1] * (W * H), [], -1, {}
                self.band_rows, self.pending = {}, {}
                self.band_texts, self.bbuf, self.drawn = [], bytearray(), {}
                i += 2
            elif tag == 0x63:
                self.band_text(rec[i + 1])
                i += 2
            elif tag == 0x50:
                self.backlight = bool(rec[i + 1])
                i += 2
            else:
                self.err(f"bad record 0x{tag:02X}")
                return
        self.covered.update(self.pending)   # a band's cut that no later band redrew
        self.pending = {}
        for o, r0, n, _ in self.band_texts:
            u = self.texts[o]
            self.err(f"band never sent text '{u[4]}' at {u[0]},{u[1]} (rows {r0}-{r0 + n - 1})")
        self.band_texts = []


def band_selftest():
    """The band rule on hand-made records (frame-diff's cases); returns the cases not as expected."""
    def c(b): return [0x10, b]
    def d(*bs): return [v for b in bs for v in (0x11, b)]
    def win(xs, xe, ys, ye): return c(0x2A) + d(xs >> 8, xs & 255, xe >> 8, xe & 255) + c(0x2B) + d(ys >> 8, ys & 255, ye >> 8, ye & 255) + c(0x2C)
    def pix(ps): return [v for p in ps for v in (0x11, p >> 8, 0x11, p & 255)]
    BX, BY, BW, BH, R0, RN = 10, 10, 6, 8, 8, 12   # the print's box, the band's rows
    def text(s): return [v for b in (BX & 255, BX >> 8, BY, BW & 255, BW >> 8, BH, 0, 0, *s.encode(), 0) for v in (0x60, b)]
    def made(ps): return [0x63, BY, 0x63, BH] + [v for p in ps for v in (0x63, p >> 8, 0x63, p & 255)]
    def band(box):   # the band's window: black, but for box at the print's place
        f = [0] * (W * RN)
        for j in range(BH if box else 0):
            f[(BY - R0 + j) * W + BX:(BY - R0 + j) * W + BX + BW] = box[j * BW:(j + 1) * BW]
        return win(0, W - 1, R0, R0 + RN - 1) + pix(f)
    pa = [0xFFFF if (i + j) % 3 == 0 else 0 for j in range(BH) for i in range(BW)]
    pb = [0xFFFF if (i * j) % 4 == 1 else 0 for j in range(BH) for i in range(BW)]
    start, end = c(0x11) + c(0x36) + d(0x60) + c(0x3A) + d(0x05) + [0x62, 0], [0x61, 0]
    direct_a = text("A") + win(BX, BX + BW - 1, BY, BY + BH - 1) + pix(pa) + end
    cases = [("a band that sends a print as drawn", False, text("A") + made(pa) + end + band(pa)),
             ("a band that erases a text", True, text("A") + made(pa) + end + band(None)),
             ("a band that sends other pixels", True, text("A") + made(pa) + end + band(pb)),
             ("a band that sends old pixels after a new print", True, direct_a + text("B") + made(pb) + end + band(pa)),
             ("a narrow window over half a text", True, direct_a + win(BX, BX + 2, BY, BY + BH - 1) + pix([0x1234] * 3 * BH)),
             ("a band that cuts a text, then a fill over all of it", False, direct_a + win(0, W - 1, 0, BY + 1) + pix([0] * W * (BY + 2)) + win(0, W - 1, 0, H - 1) + pix([0] * W * H))]
    bad = []
    for name, must_fail, r in cases:
        p = Panel()
        p.feed(bytes(start + r))
        if bool(p.errors or p.covered) != must_fail:
            bad.append(f"{name}: {'passed' if must_fail else 'failed: ' + '; '.join(p.errors + list(p.covered.values()))[:200]}")
    return bad


def check_startup(p, expected):
    errs, got = [], p.cmds
    if len(got) < len(expected) + 3:
        return ["start-up stream too short"]
    for k, (c, params, delay) in enumerate(expected):
        gc, gp, gd, _ = got[k]
        if c == "reset":
            if gc != 0x01 or gp or gd < 120:
                errs.append(f"start {k}: want software reset 0x01 then >= 120 ms, got 0x{gc:02X} {gd} ms")
        elif (gc, gp) != (c, params) or (delay is not None and gd != delay):
            errs.append(f"start {k}: want 0x{c:02X} {params} {delay} ms, got 0x{gc:02X} {gp} {gd} ms")
    # the fill: its own full-frame window (0x2A 0-319, 0x2B 0-239), then 0x2C and 320x240 black
    k = len(expected)
    full = [[0x2A, [0, 0, (W - 1) >> 8, (W - 1) & 0xFF]], [0x2B, [0, 0, (H - 1) >> 8, (H - 1) & 0xFF]]]
    if [g[:2] for g in got[k:k + 2]] != full or got[k + 2][0] != 0x2C or got[k + 2][3] != W * H:
        errs.append("start-up fill: want 0x2A 0-319, 0x2B 0-239, 0x2C and 76800 pixels")
    return errs


def near(a, b):
    """RGB565 colours within an eighth of full scale on every channel"""
    return (abs((a >> 11) - (b >> 11)) <= 4 and abs(((a >> 5) & 0x3F) - ((b >> 5) & 0x3F)) <= 8
            and abs((a & 0x1F) - (b & 0x1F)) <= 4)


def blend565(fg, bg, a):
    """pmr171_font.c's blend, written again: each channel bg + (fg - bg) * a / 15, rounded."""
    out = 0
    for sh, m in ((11, 31), (5, 63), (0, 31)):
        f, b = (fg >> sh) & m, (bg >> sh) & m
        d = (f - b) * a + 7
        out |= (b + (d // 15 if d >= 0 else -((-d) // 15))) << sh
    return out


def check_boxes(p, manifest):
    errs, f = [], p.frame
    inside = bytearray(W * H)
    for line in manifest.read_text().split("\n"):
        if not line:
            continue
        kind, x, y, w, h, *rest = line.split()
        x, y, w, h = int(x), int(y), int(w), int(h)
        if not (0 <= x and x + w <= W and 0 <= y and y + h <= H):
            errs.append(f"{line}: box outside the frame")
            continue
        px = [f[(y + j) * W + x + i] for j in range(h) for i in range(w)]
        for j in range(h):
            inside[(y + j) * W + x:(y + j) * W + x + w] = b"\1" * w
        cnt = {}
        for v in px:
            cnt[v] = cnt.get(v, 0) + 1
        if kind == "count":
            want = {int(rest[i], 16): int(rest[i + 1]) for i in range(0, len(rest), 2)}
            ok = cnt == want
        else:
            fg, bg = int(rest[0], 16), int(rest[1], 16)
            if kind == "fill":
                ok = cnt == {fg: w * h}
            elif kind == "outline":
                edge = 2 * w + 2 * h - 4
                ring = [f[(y + j) * W + x + i] for j in range(h) for i in range(w) if j in (0, h - 1) or i in (0, w - 1)]
                ok = ring.count(fg) == edge and cnt.get(bg, 0) == w * h - edge
            elif kind == "text":
                ok = set(cnt) == {fg, bg}
            elif kind == "text8":           # anti-aliased: blends of fg and bg, some close to fg
                ok = None not in cnt and cnt.get(bg, 0) > 0 and \
                    sum(n for v, n in cnt.items() if near(v, fg)) >= w * h // 10
            elif kind == "blend":           # our font (pmr171_font.c): only the 16 RGB565 blends of fg and bg, bg and strong ones there
                ok = set(cnt) <= {blend565(fg, bg, a) for a in range(16)} and bg in cnt and \
                    any(blend565(fg, bg, a) in cnt for a in range(11, 16))
            else:
                ok = False
        if not ok:
            top = sorted(cnt.items(), key=lambda kv: -kv[1])[:4]
            errs.append(f"{line}: got {[(hex(k) if k is not None else None, v) for k, v in top]}")
    stray = sum(1 for i in range(W * H) if not inside[i] and f[i] != 0x0000)
    if stray:
        errs.append(f"{stray} pixels outside the boxes are not the black background")
    return errs


def png(path, p):
    rows = bytearray()
    for y in range(H):
        rows.append(0)
        for x in range(W):
            v = p.frame[y * W + x]
            if v is None:
                rows += b"\xff\x00\xff"          # never written: magenta
                continue
            if not p.inverted:
                v ^= 0xFFFF                      # this panel shows true colours with inversion on
            r, g, b = (v >> 11) & 0x1F, (v >> 5) & 0x3F, v & 0x1F
            rows += bytes(((r << 3) | (r >> 2), (g << 2) | (g >> 4), (b << 3) | (b >> 2)))

    def chunk(t, d):
        return struct.pack(">I", len(d)) + t + d + struct.pack(">I", zlib.crc32(t + d))
    path.write_bytes(b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", W, H, 8, 2, 0, 0, 0))
                     + chunk(b"IDAT", zlib.compress(bytes(rows), 9)) + chunk(b"IEND", b""))


def check_areas(p, manifest):
    errs = []
    for line in manifest.read_text().splitlines():
        if line.startswith("lost ") and int(line.split()[1]):
            errs.append(f"text lost: {line.split()[1]} prints refused, cut or past the panel's edge, or key bar items left out")
        if line.startswith("none "):   # colours that must not be in the box (screen-fixes: decoder text over other screens)
            _, x, y, w, h, *cols = line.split()
            x, y, w, h = map(int, (x, y, w, h))
            bad = {int(c, 16) for c in cols}
            n = sum(1 for yy in range(y, y + h) for xx in range(x, x + w) if p.frame[yy * W + xx] in bad)
            if n:
                errs.append(f"none ({x},{y} {w}x{h}): {n} pixels of {' '.join(cols)} where nothing of that colour belongs")
            continue
        if line.startswith("only "):   # every pixel one colour blended on one background (tuner-switch-3: the T, its soft edges)
            _, name, x, y, w, h, fg, bg = line.split()
            x, y, w, h = map(int, (x, y, w, h))
            can = {blend565(int(fg, 16), int(bg, 16), a) for a in range(16)}
            bad = {}
            for yy in range(y, y + h):
                for xx in range(x, x + w):
                    v = p.frame[yy * W + xx]
                    if v not in can:
                        bad[v] = bad.get(v, 0) + 1
            if bad:
                errs.append(f"only {name} ({x},{y} {w}x{h}): {sum(bad.values())} pixels not {fg} on {bg}: "
                            + " ".join(f"{'none' if k is None else format(k, '04X')}x{n}" for k, n in sorted(bad.items(), key=lambda t: -t[1])[:6]))
            continue
        if line.startswith("some "):   # at least this many pixels of one colour (tuner-switch: the strip's T in its state's colour)
            _, name, x, y, w, h, col, least = line.split()
            x, y, w, h, least = map(int, (x, y, w, h, least))
            n = sum(1 for yy in range(y, y + h) for xx in range(x, x + w) if p.frame[yy * W + xx] == int(col, 16))
            p.areas.append(f"{name} {n}/{least}")
            if n < least:
                errs.append(f"some {name} ({x},{y} {w}x{h}): {n} pixels of {col}, want {least} or more")
            continue
        if line.startswith("most "):   # no more than this many lit pixels (settext: an edit, not a filled bar)
            _, name, x, y, w, h, most = line.split()
            x, y, w, h, most = map(int, (x, y, w, h, most))
            lit = sum(1 for yy in range(y, y + h) for xx in range(x, x + w) if p.frame[yy * W + xx] not in (None, 0))
            if lit > most:
                errs.append(f"most {name} ({x},{y} {w}x{h}): {lit} non-black pixels, want {most} or fewer")
            continue
        if not line.startswith("area "):
            continue
        _, name, x, y, w, h, least = line.split()
        x, y, w, h, least = map(int, (x, y, w, h, least))
        if x + w > W or y + h > H:
            errs.append(f"area {name} outside the frame")
            continue
        lit = sum(1 for yy in range(y, y + h) for xx in range(x, x + w) if p.frame[yy * W + xx] not in (None, 0))
        p.areas.append(f"{name} {lit}/{least}")
        if lit < least:
            errs.append(f"area {name} ({x},{y} {w}x{h}): {lit} non-black pixels, want {least} or more")
    return errs


# what each main scene changes against "main": these regions must differ, the rest of
# the listed regions must match
# "volt" is the VFO line's right: the meter reading (S units by default), never the supply.
# The reading follows the signal in the receive filter, in every mode, FM too, as the mockup's
# vfoLine (sLabel of the level): it is skipped where only the simulated signal would change it
# (lsb, fm, strong). screen-diffs: the battery scene's red supply must leave it as main's, so the
# supply is drawn once, in the strip ("svolt"); a second readout there fails the scene. Before rx-sound
# the sim ran SSB on filter path 0 (300 Hz), so no carrier reached the meter in any SSB scene.
DIFFER = {"lsb": {"freq", "mode"}, "battery": {"svolt"}, "batgreen": {"svolt"}, "batyellow": {"svolt"}, "fm": {"freq", "mode"}, "strong": set(), "sqlshut": {"mode"}}   # sqlshut: the sign, on a line too full for the AGC word
SIGNAL = {"lsb": {"volt"}, "fm": {"volt"}, "strong": {"volt"}}   # regions not compared: the signal's level


# tiles 3 and 4 of the apps grid: opened from a mode screen they must match the grid opened from
# the main screen, pixel for pixel (4 Dec 2026, photo: a ticked line through them from WSPR)
GRID_CLEAN = (162, 22, 156, 54)


def check_grid_clean(frames):
    bad = 0
    x, y, w, h = GRID_CLEAN
    for scene in ("wsprapps", "ft8apps", "js8apps"):
        if "apps" not in frames or scene not in frames:
            print(f"{scene}: no frame to compare with the apps scene's")
            bad += 1
            continue
        a, b = frames["apps"], frames[scene]
        diff = sum(1 for j in range(y, y + h) for i in range(x, x + w) if a[j * W + i] != b[j * W + i])
        if diff:
            print(f"{scene}: tiles 3 and 4 differ from the apps scene's in {diff} pixels (drawn over the grid)")
            bad += 1
    return bad


APPS_TILE_H = 58   # TILE_H in pmr171_uiapps_glue.c: three rows of tiles under the strip, then two help lines


def check_apps_grid(frames):
    """The Apps grid's four fixes (ui-fixes, 7 Dec 2026) on the apps scene's frame: tiles 3 and 4 clean (no line
    across their side margins, where UHSDR's old S-meter drew), every tile numbered (10 to 12 too), the help on
    two lines with neither at the panel's edge, and the selected tile's label bold (more paired pixels across
    its strokes than any other tile's thin label)."""
    if "apps" not in frames:
        print("apps grid: no apps frame")
        return 1
    f, th, bad = frames["apps"], APPS_TILE_H, []
    px = lambda x, y: f[y * W + x]

    def odd(x0, y0, w, h, bg):
        return [(x, y) for y in range(y0, y0 + h) for x in range(x0, x0 + w) if px(x, y) != bg]

    def tile(i):
        x, y = (i % 4) * 80, 16 + (i // 4) * th
        return x, y, px(x + 2, y + 2)

    for i in (2, 3):
        x, y, bg = tile(i)
        n = len(odd(x + 2, y + 2, 4, th - 4, bg)) + len(odd(x + 74, y + 2, 4, th - 4, bg))
        if n:
            bad.append(f"tile {i + 1}: {n} pixels in its side margins not the tile's colour (drawn over)")
    for i in range(12):
        x, y, bg = tile(i)
        if len(odd(x + 5, y + 3, 20, 15, bg)) < 20:
            bad.append(f"tile {i + 1}: no number")
    top = 16 + 3 * th
    sbg = px(W - 1, top)
    l1, l2 = odd(4, top + 1, W - 8, 16, sbg), odd(4, top + 17, W - 8, 16, sbg)
    if len(l1) < 100 or len(l2) < 100:
        bad.append(f"help: {len(l1)} and {len(l2)} pixels on its two lines, want 100 or more on each")
    if max((x for x, _ in l1 + l2), default=0) >= W - 5:
        bad.append("help: a line runs to the panel's edge (cut)")

    def paired(i):
        x, y, bg = tile(i)
        ink = set(odd(x + 2, y + 40, 76, 16, bg))
        return sum((a + 1, b) in ink for a, b in ink) / max(len(ink), 1)

    sel, rest = paired(0), max(paired(i) for i in range(1, 12))
    if sel < rest + 0.05:
        bad.append(f"selected label: {sel:.2f} of its pixels paired, the thin labels' {rest:.2f}: not bold")
    print(f"apps grid: help {len(l1)}+{len(l2)} px, label pairs {sel:.2f} against {rest:.2f}: "
          + ("ok" if not bad else "FAIL") + "".join("\n  " + b for b in bad))
    return len(bad)


def check_differ(shown):
    """Compares each main scene's settings regions with the main scene's."""
    if "main" not in shown:
        return 0
    base, regions = shown["main"]
    bad = 0
    for scene, want in DIFFER.items():
        if scene not in shown:
            continue
        frame = shown[scene][0]
        got = {n for n, (x, y, w, h) in regions.items() if n not in SIGNAL.get(scene, set())
               and any(base[yy * W + xx] != frame[yy * W + xx] for yy in range(y, y + h) for xx in range(x, x + w))}
        ok = got == want
        bad += not ok
        print(f"{scene} against main: differs in {', '.join(sorted(got)) or 'nothing'}, "
              f"want {', '.join(sorted(want))}: {'ok' if ok else 'FAIL'}")
    return bad


# update-confirm: the update question's page after a second of the loop, the same as drawn (all but
# its seconds line); after its 30 s, what was under it back as with no question (the main view's
# top third; the SET page between its strip and bottom line)
FU_SAME = (("fulink", "fulinkref", (0, 0, 320, 205), "drawn over the update question"),
           ("fuapps", "fuappsref", (0, 0, 320, 205), "drawn over the update question"),
           ("fulinkout", "fumain", (0, 0, 320, 80), "the linked view not as with no question after the time-out"),
           ("fuappsout", "furow", (0, 16, 320, 184), "the SET page not back whole after the time-out"),
           ("sulink", "sulinkref", (0, 0, 320, 205), "drawn over the serial update question"),
           ("sulinkstock", "sulinkstockref", (0, 0, 320, 205), "drawn over the question for the stock firmware"),
           ("sulinkout", "fumain", (0, 0, 320, 80), "the linked view not as with no question after the serial time-out"),
           ("txback", "rxback", (0, 0, 320, 80), "the top rows after a key-up not as with none"))   # tx-readout


def check_about_scroll(frames):
    """about-scroll: the picked value three characters along against its start: the value area of the picked
    row (y 195-215) differs, and nothing else on the panel does (the other rows, the key line)."""
    a, b = frames.get("aboutpick"), frames.get("aboutscroll")
    if a is None or b is None:
        return 0
    row = lambda k: 195 <= k // W < 216
    inside = sum(1 for k in range(W * H) if row(k) and 120 <= k % W < 316 and a[k] != b[k])
    outside = sum(1 for k in range(W * H) if not row(k) and a[k] != b[k])
    ok = inside > 0 and outside == 0
    print(f"aboutscroll against aboutpick: {inside} pixels differ in the picked row's value, {outside} elsewhere, want some and none: {'ok' if ok else 'FAIL'}")
    # the pick's highlight: the picked row's empty left edge is not the colour of an unpicked row's (the area counts above take any non-black pixel, background too)
    hi = all(f[200 * W + 2] is not None and f[200 * W + 2] != f[100 * W + 2] and f[200 * W + 2] != f[60 * W + 2] for f in (a, b))
    print(f"the picked row's highlight differs from the unpicked rows' background: {'ok' if hi else 'FAIL'}")
    return not ok or not hi


# chan-draw-2: over each kind of page a trip's line (al<page>1) and "TX is on" (3) change its own rows alone, and after
# a key the page is as with none (2 against 0). Held notes: red over the main view's scope, then gone
AL_PAGES = {"panel": (224, 240), "linked": (224, 240), "fu": (208, 240), "list": (214, 240), "set": (224, 240), "ft8": (208, 224)}
AL_NOTE = {"alheld": 5, "alheldgone": 0, "alself": 100, "almain1": 100, "almain2": 0, "almain3": 0}   # the red pixels a scene ends with, at least; 0: none


def check_alerts(frames):
    bad = 0
    def rows(a, b):
        return [y for y in range(H) if frames[a][y * W:(y + 1) * W] != frames[b][y * W:(y + 1) * W]]
    for p, (y0, y1) in AL_PAGES.items():
        n = [f"al{p}{k}" for k in range(4)]
        if any(x not in frames for x in n[:3]):
            continue
        for x in [x for x in (n[1], n[3]) if x in frames]:   # the list closes at a key-up
            r = rows(x, n[0])
            if x == "alft83":        # a mode's screen shows its own TX in the strip while keyed
                if not [y for y in r if y < 16]:
                    print("alft83: no TX in the strip")
                    bad += 1
                r = [y for y in r if y >= 16]
            if not [y for y in r if y0 <= y < y1] or [y for y in r if not y0 <= y < y1]:
                print(f"{x}: rows {r[:3]}..{r[-3:]} differ from the page alone, want some of {y0} to {y1 - 1} and no others")
                bad += 1
        r = rows(n[2], n[0])
        if r:
            print(f"{n[2]}: {len(r)} rows from {r[0]} not as with no trip")
            bad += 1
    if "alfulist" in frames and "alfulistref" in frames and rows("alfulist", "alfulistref"):
        print("alfulist: the list is not back whole after the question")
        bad += 1
    for x, want in AL_NOTE.items():
        if x in frames:
            red = sum(1 for v in frames[x][80 * W:224 * W] if v == 0xF9C7)   # ui_lcd_hy28.h's Red
            if red < want or (not want and red):
                print(f"{x}: {red} red pixels over the scope, want {'the note' if want else 'none'}")
                bad += 1
    return bad


def check_fu(frames):
    bad = 0
    for a, b, (x, y, w, h), what in FU_SAME:
        if a not in frames or b not in frames:
            print(f"{a}: no frame to compare with the {b} scene's")
            bad += 1
            continue
        fa, fb = frames[a], frames[b]
        diff = sum(1 for j in range(y, y + h) for i in range(x, x + w) if fa[j * W + i] != fb[j * W + i])
        if diff:
            print(f"{a}: {diff} pixels differ from the {b} scene's ({what})")
            bad += 1
    return bad


def run_scene(job):
    """One scene: the sim, its record read back and checked, the PNG. Returns (scene, lines to print, 1 when it
    failed, its frame or None, its covered texts, its (frame, regions) for check_differ or None)."""
    scene, expected, msg = job
    rec, man = OUT / f"{scene}.rec", OUT / f"{scene}.man"
    sim = [str(OUT / "sim")] if scene in SCENES else ["qemu-arm-static", msg]
    try:   # a scene that hangs (a draw loop that never ends) fails, never stops the check
        r = subprocess.run([*sim, scene, str(rec), str(man)], capture_output=True, text=True,
                           stdin=subprocess.DEVNULL, timeout=120)
    except subprocess.TimeoutExpired:
        return scene, [f"{scene}: sim failed: no end in 120 s (a hang)"], 1, None, [], None
    if r.returncode:
        return scene, [f"{scene}: sim failed: {r.stderr.strip()[:200]}"], 1, None, [], None
    p = Panel()
    p.feed(rec.read_bytes())
    errs = p.errors + (list(p.covered.values()) if COVERED_FAILS else []) + check_startup(p, expected) + (check_boxes(p, man) if scene in SCENES else check_areas(p, man))
    if not (p.on and not p.sleep and p.inverted and p.backlight):
        errs.append(f"end state: on {p.on} asleep {p.sleep} inverted {p.inverted} backlight {p.backlight}")
    png(OUT / f"{scene}.png", p)
    boxes = sum(1 for _ in man.read_text().splitlines())
    lines = [f"{scene}: {len(p.cmds)} commands, {boxes} boxes, {'ok' if not errs else 'FAIL'}"
             f" -> build/panelsim/{scene}.png"]
    covered = list(p.covered.values()) if p.covered and not COVERED_FAILS else []
    if errs:
        lines.append(f"  {p.nerr - len(p.errors) + len(errs)} errors, the first {min(len(errs), 5)}:")
    lines += ["  " + e for e in errs[:5]]
    sh = None
    if p.areas:
        lines.append("  areas lit/wanted: " + ", ".join(p.areas))
        sh = (p.frame, {l.split()[1]: tuple(map(int, l.split()[2:6]))
                        for l in man.read_text().splitlines() if l.startswith("region ")})
    return scene, lines, int(bool(errs)), p.frame, covered, sh


def scene_results(jobs, worker=None):
    """run_scene (or worker) on each job in a pool of at most 4, results in the jobs' order. A worker that dies (killed,
    out of memory) fails its scene and the ones not yet done, at once: never a wait for ever (Aram's review of
    ff5d6372: multiprocessing.Pool.imap hangs there). Tested by tools/panelsim/test_pool.py."""
    with concurrent.futures.ProcessPoolExecutor(min(4, os.cpu_count() or 1), mp_context=multiprocessing.get_context("fork")) as ex:
        futs = [ex.submit(worker or run_scene, j) for j in jobs]
        for j, f in zip(jobs, futs):
            try:
                yield f.result()
            except Exception as e:   # BrokenProcessPool after a worker died, or an error in the worker itself
                yield j[0], [f"{j[0]}: sim failed: its worker ended ({type(e).__name__}: {str(e)[:120]})"], 1, None, [], None


# the USB keyboard's run (main/kbd.c), its shorter form, in two parts side by side: every key on seven pages in CW and FT8 against
# the front keys, then the keyboard's own faults on the main view and 1,500 random keys, TX lock on and off. All of it, by hand:
# main-kbd/sim_main.elf usbkbd presses=20000 /dev/null (many minutes)
KBD_RUNS = ("quick=1,edges=0,presses=0", "rows=0,epage=0,presses=1500")


def check_kbd():
    """after mainbuild.build(): how many of the run's two parts fail"""
    ok, warn, msg = mainbuild.build_kbd()
    if not ok or warn:
        print("usbkbd build failed: " + msg[:600] + "".join("\n  " + w for w in warn[:10]))
        return len(KBD_RUNS)
    runs = [subprocess.Popen(["qemu-arm-static", msg, "usbkbd", what, "/dev/null"], stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
                             text=True, stdin=subprocess.DEVNULL) for what in KBD_RUNS]
    bad = 0
    for run, what in zip(runs, KBD_RUNS):
        try:
            said = run.communicate(timeout=300)[0]
        except subprocess.TimeoutExpired:
            run.kill()
            said = run.communicate()[0] + f"usbkbd: FAIL: {what} not done in 300 s\n"
        good = run.returncode == 0 and said.rstrip().endswith(" checks, 0 failed")
        print(said.rstrip())
        bad += not good
    return bad


def main():
    OUT.mkdir(parents=True, exist_ok=True)
    warnings = build()
    expected = doc_startup()
    failed, shown, frames = 0, {}, {}
    bad = band_selftest()
    print(f"band rule: {6 - len(bad)} of 6 hand-made cases as expected" + "".join("\n  " + b for b in bad))
    ok, fork_w, own_w, msg = mainbuild.build()
    fork_w = [w for w in fork_w if not any(f in w and m in w for f, m in KNOWN_FORK_WARNINGS)]
    if not ok or fork_w:
        print("main build failed: " + msg[:600] + "".join("\n  " + w for w in fork_w[:10]))
        failed += len(MAIN_SCENES)
    rok, rfork_w, _, rmsg = mainbuild.build(relays=True) if ok and not fork_w else (False, [], [], "the main build failed")
    rfork_w = [w for w in rfork_w if not any(f in w and m in w for f, m in KNOWN_FORK_WARNINGS)]
    if not rok or rfork_w:
        print("relays build failed: " + rmsg[:600] + "".join("\n  " + w for w in rfork_w[:10]))
        failed += len(RELAY_SCENES)
    scenes = SCENES + (MAIN_SCENES if ok and not fork_w else ())
    relays = RELAY_SCENES if rok and not rfork_w else ()   # relays-on-2: these run the relays elf
    # the scenes run in a pool of at most 4 (the machine is shared; mcq-speed-4, 17 Dec 2026: one by one took about
    # 20 min of the merge check), their lines printed in the scenes' order, as before
    for scene, lines, bad1, frame, covered, sh in scene_results([(sc, expected, msg) for sc in scenes] + [(sc, expected, rmsg) for sc in relays]):
        for line in lines:
            print(line)
        if frame is not None:
            frames[scene] = frame
        covers.update(covered)
        if sh is not None:
            shown[scene] = sh
        failed += bad1
    failed += check_kbd() if ok and not fork_w else len(KBD_RUNS)
    failed += check_differ(shown)
    failed += check_grid_clean(frames)
    failed += check_apps_grid(frames)
    failed += check_fu(frames)
    failed += check_alerts(frames)
    failed += check_about_scroll(frames)
    n = len(SCENES) + len(MAIN_SCENES) + len(RELAY_SCENES) + len(KBD_RUNS)
    if covers:
        print(f"text later covered (listed, not failing): {len(covers)} distinct")
        for c in sorted(covers)[:40]:
            print("  " + c)
    print(f"panelsim: host build {warnings} warnings, main build {len(fork_w)} new fork warnings and "
          f"{len(own_w)} in panelsim's own files, start-up {len(expected) + 1} commands from the doc, "
          f"{n - failed}/{n} scenes pass")
    return 1 if failed or bad else 0


if __name__ == "__main__":
    sys.exit(main())
