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
MAIN_SCENES = ("main", "lsb", "lsbtr", "battery", "fm", "strong", "split", "spec", "wf", "l25", "l12", "startup", "startfail",
               "apps", "set", "links", "vswr", "vswr2m", "vswrdone", "vswrlive", "linked", "text", "ft8", "js8", "js8tx", "js8auto", "js8sel", "wspr", "wsprfull", "modes", "modesdigi", "digipage", "digimain", "fdv", "fdvns", "fdvtx", "keys", "keysentry", "keysmake")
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
        "drivers/ui/lcd/ui_lcd_hy28_fonts.c", "drivers/pmr171/pmr171_font.c", "drivers/pmr171/pmr171_font_tables.c")]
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
        if xs <= u[0] and u[0] + u[2] - 1 <= xe and ys <= u[1] and u[1] + u[3] - 1 <= ye:
            u[6] = False
            return
        old = self.frame[k]
        band = xs == 0 and xe == W - 1 and self.cur < 0
        if band:
            rows = self.band_rows.setdefault(o, set())
            rows.update(range(max(ys, u[1]), min(ye, u[1] + u[3] - 1) + 1))
            if len(rows) >= u[3]:   # bands have now redrawn every row of its box
                u[6] = False
                self.pending.pop(o, None)
                return
        if old == u[5] or old == pix or o in self.covered or o in self.pending:
            return
        by = f"the text '{self.texts[self.cur][4]}'" if self.cur >= 0 else f"a draw in x {xs}-{xe} y {ys}-{ye}, colour 0x{pix:04X}"
        (self.pending if band else self.covered)[o] = f"text '{u[4]}' at {u[0]},{u[1]} ({u[2]}x{u[3]}) covered in part at {k % W},{k // W} by {by}"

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
                i += 2
            elif tag == 0x50:
                self.backlight = bool(rec[i + 1])
                i += 2
            else:
                self.err(f"bad record 0x{tag:02X}")
                return
        self.covered.update(self.pending)   # a band's cut that no later band redrew
        self.pending = {}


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
# "volt" is the VFO line's right: the meter reading (S units by default), the supply on a warning.
# The reading follows the signal in the receive filter, in every mode, FM too, as the mockup's
# vfoLine (sLabel of the level): it is skipped where only the simulated signal would change it
# (lsb, fm, strong), and only the battery scene's supply warning must change it. Before rx-sound
# the sim ran SSB on filter path 0 (300 Hz), so no carrier reached the meter in any SSB scene.
DIFFER = {"lsb": {"freq", "mode"}, "battery": {"volt"}, "fm": {"freq", "mode"}, "strong": set()}
SIGNAL = {"lsb": {"volt"}, "fm": {"volt"}, "strong": {"volt"}}   # regions not compared: the signal's level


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


def main():
    OUT.mkdir(parents=True, exist_ok=True)
    warnings = build()
    expected = doc_startup()
    failed, shown = 0, {}
    ok, fork_w, own_w, msg = mainbuild.build()
    fork_w = [w for w in fork_w if not any(f in w and m in w for f, m in KNOWN_FORK_WARNINGS)]
    if not ok or fork_w:
        print("main build failed: " + msg[:600] + "".join("\n  " + w for w in fork_w[:10]))
        failed += len(MAIN_SCENES)
    for scene in SCENES + (MAIN_SCENES if ok and not fork_w else ()):
        rec, man = OUT / f"{scene}.rec", OUT / f"{scene}.man"
        sim = [str(OUT / "sim")] if scene in SCENES else ["qemu-arm-static", msg]
        try:   # a scene that hangs (a draw loop that never ends) fails, never stops the check
            r = subprocess.run([*sim, scene, str(rec), str(man)], capture_output=True, text=True,
                               stdin=subprocess.DEVNULL, timeout=120)
        except subprocess.TimeoutExpired:
            print(f"{scene}: sim failed: no end in 120 s (a hang)")
            failed += 1
            continue
        if r.returncode:
            print(f"{scene}: sim failed: {r.stderr.strip()[:200]}")
            failed += 1
            continue
        p = Panel()
        p.feed(rec.read_bytes())
        errs = p.errors + (list(p.covered.values()) if COVERED_FAILS else []) + check_startup(p, expected) + (check_boxes(p, man) if scene in SCENES else check_areas(p, man))
        if not (p.on and not p.sleep and p.inverted and p.backlight):
            errs.append(f"end state: on {p.on} asleep {p.sleep} inverted {p.inverted} backlight {p.backlight}")
        png(OUT / f"{scene}.png", p)
        boxes = sum(1 for _ in man.read_text().splitlines())
        print(f"{scene}: {len(p.cmds)} commands, {boxes} boxes, {'ok' if not errs else 'FAIL'}"
              f" -> build/panelsim/{scene}.png")
        if p.covered and not COVERED_FAILS:
            covers.update(p.covered.values())
        if errs:
            print(f"  {p.nerr - len(p.errors) + len(errs)} errors, the first {min(len(errs), 5)}:")
        for e in errs[:5]:
            print("  " + e)
        if p.areas:
            print("  areas lit/wanted: " + ", ".join(p.areas))
            shown[scene] = (p.frame, {l.split()[1]: tuple(map(int, l.split()[2:6]))
                                      for l in man.read_text().splitlines() if l.startswith("region ")})
        failed += bool(errs)
    failed += check_differ(shown)
    n = len(SCENES) + len(MAIN_SCENES)
    if covers:
        print(f"text later covered (listed, not failing): {len(covers)} distinct")
        for c in sorted(covers)[:40]:
            print("  " + c)
    print(f"panelsim: host build {warnings} warnings, main build {len(fork_w)} new fork warnings and "
          f"{len(own_w)} in panelsim's own files, start-up {len(expected) + 1} commands from the doc, "
          f"{n - failed}/{n} scenes pass")
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
