#!/usr/bin/env python3
"""The picture modes: hellfax.py hell|wefax [--quick]   (inside the container: see README.md)
hell: the same matcher reads both rasters: with the text's place known, each character's 0.4 s is compared with the font's 36
letters and figures, and the best one counts when it is the one sent. wefax: the picture received against the one sent, both
averaged to 603 pixels a line and laid over each other: the correlation, where a line starts, and the slant."""
import argparse, glob, json, os, struct, subprocess, sys, time, zlib
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import numpy as np
import sig, fld
O = "/w/bin/ours"; AL = "ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789"
def run(args, base): return subprocess.run([O] + args, stdin=open(base + ".12000.f32"), capture_output=True, check=True)
def corr(a, b):
    a = a - a.mean(); b = b - b.mean(); d = np.sqrt((a * a).sum() * (b * b).sum()); return float((a * b).sum() / d) if d > 0 else 0.0

# ---- Hell: rasters as one stream of ink at 980 a second
R = 980; CH = 392                                            # 0.4 s a character
def glyphs(t): return np.concatenate([[int(v) >> k & 1 for k in range(14)] for v in subprocess.run([O, "hellpix", t], capture_output=True, text=True, check=True).stdout.split()]).astype(float)
def stream(px, rate): t = np.arange(int(len(px) * R / rate)) * rate / R; return px[np.minimum(t.astype(int), len(px) - 1)]
SMOOTH = np.hanning(9) / np.hanning(9).sum()
def read(px, rate, txt, font):
    s = np.convolve(stream(px, rate), SMOOTH, "same"); ref = np.convolve(stream(glyphs(txt), 245.0), SMOOTH, "same"); s = np.pad(s, (CH, len(ref)))
    c = sig.ss.correlate(s - s.mean(), ref - ref.mean(), mode="valid"); o = int(np.argmax(c)); right = n = 0
    for k, ch in enumerate(txt):
        if ch == " ": continue
        n += 1; best = max(((corr(s[o + k * CH + d:o + (k + 1) * CH + d], font[g]), g) for g in AL for d in (-8, 0, 8)))
        right += best[1] == ch
    return right / n
def fl_hell(home):
    f = max((p for p in glob.glob(home + "/ctl/draw.*")), key=lambda p: (len(open(p, "rb").read()) > 0) * int(p.split("x")[-1]))
    w, h = map(int, f.split("draw.")[1].split("x")); v = np.fromfile(f, np.uint8).reshape(h, w); L = 20; rhs = 2 * L + 1
    n = 0
    while n * rhs < h: n += 1
    n -= 1; cols = np.concatenate([v[r * rhs:r * rhs + 2 * L][::-1] for r in range(n)], axis=1)       # bottom pixel first, columns in time
    use = np.flatnonzero((cols != 255).any(0)); cols = cols[:, use[0]:use[-1] + 1]
    same = [np.mean([np.array_equal(cols[:, i], cols[:, i + 1]) for i in range(p, cols.shape[1] - 1, 2)]) for p in (0, 1)]
    return 255.0 - cols[L:, int(np.argmax(same))::2].T.reshape(-1)
def hell(a):
    font = {g: np.convolve(stream(glyphs(g), 245.0), SMOOTH, "same")[:CH] for g in AL}; base = "/w/run/hell"; os.environ["FEED_DRAW"] = "1"
    F = fld.Fldigi("/w/run/hell-0", 7440, {"FELDHELL": 1}); log = open("/w/out/hell.jsonl", "a"); r = F.r
    conds = {"steady": {}, "fading": {"fade": 1}, "20 Hz off": {"off": 20}, "neighbour": {"nb": 1}, "100 ppm": {"ppm": 100}}
    for cn, c in list(conds.items())[:1 if a.quick or a.half else None]:
        for snr in ([30, -6] if a.quick else [30, 3, 0, -2, -4, -6, -8, -10, -12]):
            got = {"ours": [], "shipped": [], "sql off": []}
            for seed in range(1 if a.quick else 3 if a.half else 6):
                txt = sig.text(50, 200 + seed)[:52].strip()
                x = np.frombuffer(subprocess.run([O, "txhell", txt], capture_output=True, check=True).stdout, np.float32) * 2.0
                if c.get("off"): x = sig.shift(x, c["off"])
                if c.get("ppm"): x = sig.clock(x, c["ppm"])
                if c.get("fade"): x = sig.fade(x, 40 + seed)
                if c.get("nb"):
                    y = np.frombuffer(subprocess.run([O, "txhell", sig.text(60, 300 + seed)], capture_output=True, check=True).stdout, np.float32) * 2.0
                    x = x + 10 ** 1.5 * np.resize(sig.shift(y, 400), len(x))
                sig.write(base, sig.audio(x, 0.5, snr, 7000 + 10 * seed + snr, lead=1.0, tail=1.0), 8000)
                got["ours"].append(read(np.frombuffer(run(["hell"], base).stdout, np.uint8).astype(float), 245.0, txt, font))
                for k in ("shipped", "sql off"):
                    for f in glob.glob("/w/run/hell-0/ctl/draw.*"): os.unlink(f)
                    F.mode("FELDHELL", 1000); r.main.set_squelch(k == "shipped"); F.rx(base); time.sleep(0.6)
                    try: got[k].append(read(fl_hell("/w/run/hell-0"), 350.0, txt, font))
                    except (ValueError, IndexError): got[k].append(0.0)
            for k, v in got.items(): log.write(json.dumps(dict(cond=cn, snr=snr, who=k, right=round(float(np.mean(v)), 4))) + "\n")
            log.flush(); print("hell %s %+d dB: %s" % (cn, snr, "  ".join("%s %.3f" % (k, np.mean(v)) for k, v in got.items())), flush=True)
    F.close()

# ---- WeFax
W = 1809
def png_write(p, g):
    raw = b"".join(b"\0" + r.tobytes() for r in np.repeat(g[:, :, None], 3, 2)); ch = lambda t, d: struct.pack(">I", len(d)) + t + d + struct.pack(">I", zlib.crc32(t + d))
    open(p, "wb").write(b"\x89PNG\r\n\x1a\n" + ch(b"IHDR", struct.pack(">IIBBBBB", g.shape[1], g.shape[0], 8, 2, 0, 0, 0)) + ch(b"IDAT", zlib.compress(raw)) + ch(b"IEND", b""))
def png_read(p):
    d = open(p, "rb").read(); k = 8; z = b""
    while k < len(d):
        n, t = struct.unpack(">I4s", d[k:k + 8])
        if t == b"IHDR": w, h, bit, col = struct.unpack(">IIBB", d[k + 8:k + 18])
        if t == b"IDAT": z += d[k + 8:k + 8 + n]
        k += 12 + n
    z = zlib.decompress(z); b = {0: 1, 2: 3, 4: 2, 6: 4}[col]; n = w * b; out = np.zeros((h, n), np.uint8); up = bytearray(n)
    for y in range(h):
        f = z[y * (n + 1)]; c = bytearray(z[y * (n + 1) + 1:(y + 1) * (n + 1)])
        if f == 1:
            for i in range(b, n): c[i] = (c[i] + c[i - b]) & 255
        elif f == 2: c = bytearray(((np.frombuffer(bytes(c), np.uint8).astype(int) + np.frombuffer(bytes(up), np.uint8)) & 255).astype(np.uint8).tobytes())
        elif f == 3:
            for i in range(n): c[i] = (c[i] + (((c[i - b] if i >= b else 0) + up[i]) >> 1)) & 255
        elif f == 4:
            for i in range(n):
                l, u, q = (c[i - b] if i >= b else 0), up[i], (up[i - b] if i >= b else 0); e = l + u - q
                m = min((abs(e - l), 0, l), (abs(e - u), 1, u), (abs(e - q), 2, q)); c[i] = (c[i] + m[2]) & 255
        out[y] = np.frombuffer(bytes(c), np.uint8); up = c
    return out[:, ::b]
def chart(rows, seed=3):
    r = np.random.default_rng(seed); y, x = np.mgrid[0:rows, 0:W]; g = np.full((rows, W), 255, np.uint8)
    f = sum(np.cos(2 * np.pi * (x * r.uniform(.3, 1.6) / W + y * r.uniform(.3, 1.6) / 700) + r.uniform(0, 6)) for _ in range(6))
    for lv in np.arange(-4, 4, .6): g[np.abs(f - lv) < .022] = 0                    # isobars
    for k in range(40):                                                              # labels, 4 pixels a font pixel
        t = "".join(r.choice(list(AL), 5)); q = np.array([int(v) for v in subprocess.run([O, "hellpix", t], capture_output=True, text=True).stdout.split()])
        b = np.repeat(np.repeat(np.array([[c >> (13 - 2 * j) & 1 for c in q] for j in range(7)]), 3, 0), 4, 1); yy, xx = r.integers(rows - 30), r.integers(60, W - 200)
        g[yy:yy + 21, xx:xx + b.shape[1]] = np.where(b, 0, 255)
    g[:, :1809 // 20] = 0; g[rows // 2:rows // 2 + 30, 300:1500] = np.linspace(0, 255, 1200).astype(np.uint8); return g
def fit(got, sent):
    """correlation, line start (pixels of 1809), slant over the picture (the same), lines"""
    if got is None or len(got) < 50: return 0.0, 0, 0, 0 if got is None else len(got)
    red = lambda g: 255.0 - g[:, :g.shape[1] // 3 * 3].reshape(len(g), -1, 3).mean(2)
    a, b = red(got.astype(float)), red(sent.astype(float)); n = min(a.shape[1], b.shape[1]); a, b = a[:, :n], b[:, :n]
    def at(a, b):
        H = len(a) + len(b); c = np.fft.irfft2(np.fft.rfft2(a - a.mean(), (H, n)) * np.conj(np.fft.rfft2(b - b.mean(), (H, n))), (H, n))
        r, x = np.unravel_index(np.argmax(c), c.shape); r = r - H if r > len(a) else r; x = x - n if x > n // 2 else x; return int(r), int(x)
    r, x = at(a, b); a = np.roll(a, -x, 1); i0, i1 = max(0, r), min(len(a), len(b) + r)
    p, q = a[i0:i1], b[i0 - r:i1 - r]; t = len(p) // 3; s = (at(p[-t:], q[-t:])[1] - at(p[:t], q[:t])[1]) if t > 20 else 0
    return corr(p, q) * (len(p) / len(b)), 3 * x, 3 * s, len(got)
def wefax(a):
    rows = 150 if a.quick else 400; S = chart(rows); png_write("/w/run/chart.png", S); base = "/w/run/wefax"; home = "/w/run/wefax-0"; log = open("/w/out/wefax.jsonl", "a")
    F = fld.Fldigi(home, 7450); tx = "/w/run/tx-wefax-%d.npy" % rows
    if not os.path.exists(tx):
        F.mode("WEFAX576", 1900); e = F.r.wefax.send_file("/w/run/chart.png", 900); print("send:", repr(e)); t0 = time.time()
        while F.r.main.get_trx_status() != "tx" and time.time() - t0 < 90: time.sleep(0.1)
        while F.r.main.get_trx_status() != "rx": time.sleep(0.5)
        time.sleep(1)
        f = glob.glob(home + "/ctl/tx.*.f32")[0]; rate = int(f.split(".")[-2]); x = np.fromfile(f, np.float32); q = np.flatnonzero(np.abs(x) > 1e-3); x = x[q[0]:q[-1] + 1]
        g = np.gcd(rate, 12000); np.save(tx, sig.ss.resample_poly(x, 12000 // g, rate // g))
    x0 = np.load(tx); p = float(np.mean(x0 ** 2)); print("fax: %.0f s sent, %d lines" % (len(x0) / 12000, rows))
    cs = [("clean", 40, {}), ("steady", 10, {}), ("steady", 5, {}), ("steady", 0, {}), ("steady", -3, {}), ("fading", 15, {"fade": 1}), ("fading", 5, {"fade": 1}),
          ("20 Hz off", 20, {"off": 20}), ("50 ppm", 20, {"ppm": 50}), ("100 ppm", 20, {"ppm": 100}), ("neighbour", 20, {"nb": 1})]
    for cn, snr, c in cs[:2] if a.quick else cs:
        x = x0
        if c.get("off"): x = sig.shift(x, c["off"])
        if c.get("ppm"): x = sig.clock(x, c["ppm"])
        if c.get("fade"): x = sig.fade(x, 5)
        if c.get("nb"): x = x + 10 ** 1.5 * np.sqrt(2 * p) * np.cos(2 * np.pi * 2500 * np.arange(len(x)) / 12000)      # a carrier 200 Hz above white
        sig.write(base, sig.audio(x, p, snr, 900 + snr), 11025); o = run(["wefax", "120", str(W)], base); res = {}
        res["ours"] = fit(np.frombuffer(o.stdout, np.uint8).reshape(-1, W) if o.stdout else None, S) + (o.stderr.decode().strip(),)
        old = set(glob.glob(home + "/**/wefax*.png", recursive=True)); F.mode("WEFAX576", 1900); F.rx(base); time.sleep(2)
        new = sorted(set(glob.glob(home + "/**/wefax*.png", recursive=True)) - old, key=os.path.getmtime)
        res["shipped"] = max((fit(png_read(f), S) for f in new), default=(0.0, 0, 0, 0)) + ("%d picture(s) saved" % len(new),)
        for k, v in res.items():
            log.write(json.dumps(dict(cond=cn, snr=snr, who=k, corr=round(v[0], 4), start=v[1], slant=v[2], lines=v[3], note=v[4])) + "\n")
            print("fax %s %+d dB %s: correlation %.3f, line start %d px, slant %d px, %d lines, %s" % ((cn, snr, k) + v), flush=True)
        log.flush()
    F.close()
ap = argparse.ArgumentParser(); ap.add_argument("mode", choices=["hell", "wefax"]); ap.add_argument("--quick", action="store_true"); ap.add_argument("--half", action="store_true", help="hell: steady only, 3 texts an SNR"); A = ap.parse_args()
os.makedirs("/w/out", exist_ok=True); globals()[A.mode](A)
