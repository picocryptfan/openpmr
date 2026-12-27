#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""The radio's own senders read by the usual PC programs: check.py rtty|shifts|psk|hell|freedv|sstv ... [clean]
(inside the container: run.sh). Each line printed: what was sent, the condition, what each program read. SNR in 2500 Hz against
the signal's mean power while it is on; both sides get 200 to 3000 Hz, as an SSB receiver passes it."""
import glob, os, shutil, subprocess, sys, time, wave
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import numpy as np
from scipy import signal as ss
import fld
W = "/w"; B = W + "/bin/"; FS = 12000
MSG = "CQ CQ DE VE9XXX VE9XXX 599 14 (OK) - NAME SAM/QTH HALIFAX, WX 5 C. HW? BK: 73 RIG 10 W; ANT 1/2 WAVE "
CLEAN = "clean" in sys.argv
SSB = ss.firwin(601, [200, 3000], pass_zero=False, fs=FS)

def run(*a, **k): return subprocess.run(list(a), capture_output=True, check=True, **k).stdout
def send(*a):
    run(B + "send", W + "/run/tx.wav", *a)
    with wave.open(W + "/run/tx.wav") as w: x = np.frombuffer(w.readframes(w.getnframes()), "<i2") / 32768.0
    return ss.resample_poly(x, 1, 4)
def air(x, off=0, snr=None, seed=1, lead=1.5, tail=2.5):
    """x at 12 kHz as a receiver hears it: off Hz of mistuning, noise, 200 to 3000 Hz, 0.1 rms"""
    on = np.convolve(np.abs(x), np.ones(240) / 240, "same") > 0.02 * np.abs(x).max(); p = np.mean(x[on] ** 2)
    if off:
        n = 1 << int(np.ceil(np.log2(len(x)))); x = np.real(ss.hilbert(x, n)[:len(x)] * np.exp(2j * np.pi * off * np.arange(len(x)) / FS))
    x = np.concatenate([np.zeros(int(lead * FS)), x, np.zeros(int(tail * FS))])
    s = np.sqrt(p / 10 ** ((60 if snr is None else snr) / 10) / 2500 * FS / 2)
    y = ss.oaconvolve(x + s * np.random.default_rng(seed).standard_normal(len(x)), SSB, mode="same")
    return (y * 0.1 / np.sqrt(np.mean(y ** 2))).astype(np.float32)
def score(ref, out):
    open(W + "/run/ref", "w").write(ref); open(W + "/run/out", "wb").write(out)
    n, d, _ = map(int, run(B + "read", "score", W + "/run/ref", W + "/run/out").split()); return "%5.1f %%" % (100 * max(0.0, 1 - d / n))
def ours(y, *a): return run(B + "read", *a, input=y.tobytes())
def say(*a):
    s = " | ".join(str(k) for k in a); print(s, flush=True); open(W + "/out/results.txt", "a").write(s + "\n")
def show(b): return b.decode("latin-1").replace("\r", "").replace("\n", "~").strip()

def fldigi(F, mode, hz, y, rev=False, sql=True):
    F.mode(mode, hz); F.r.main.set_reverse(rev); F.r.main.set_squelch(sql)
    b = W + "/run/fl"; ss.resample_poly(y, 2, 3).astype(np.float32).tofile(b + ".8000.f32"); return F.rx(b)
def text_mode(F, name, what, txt, args, fl, hz, levels, own, rev=False):
    """one text sender through every condition"""
    x = send(*args); conds = [("clean", 0, None, 0)]
    if not CLEAN: conds += [("20 Hz off", 20, None, 0), ("100 Hz off", 100, None, 0), ("100 Hz off, tuned", 100, None, 100)] + [("%d dB" % l, 0, l, 0) for l in levels]
    for n, off, snr, tune in conds:
        r = {"ours": [], "fldigi": [], "open": []}; shown = ""
        for seed in range(1 if snr is None else 3):
            y = air(x, off, snr, seed + 1)
            o = ours(air(x, off - tune, snr, seed + 1), *own); a = fldigi(F, fl, hz + tune, y, rev); b = fldigi(F, fl, hz + tune, y, rev, False)
            for k, t in (("ours", o), ("fldigi", a), ("open", b)): r[k].append(float(score(txt, t).split()[0]))
            shown = shown or "ours [%s] fldigi [%s] open [%s]" % (show(o), show(a), show(b))
        say(name, what, n, *("%s %.1f %%" % (k, np.mean(v)) for k, v in r.items()), shown if n == "clean" else "")

def rtty():
    F = fld.Fldigi(W + "/run/h-rtty", 7500); txt = (MSG + "THE QUICK BROWN FOX JUMPS OVER THE LAZY DOG 0123456789 !\"#$&'():;?,./- ") * 2
    lv = [0, -4, -6, -8, -10]
    text_mode(F, "RTTY 170/45", "USB", txt, ["rtty", "170", "45", "1.5", "usb", txt], "RTTY", 1000, lv, ["rtty", "170", "45", "usb"])
    text_mode(F, "RTTY 170/45", "LSB, reverse on", txt, ["rtty", "170", "45", "1.5", "lsb", txt], "RTTY", 1000, lv, ["rtty", "170", "45", "lsb"], True)
    x = air(send("rtty", "170", "45", "1.5", "lsb", txt)); say("RTTY 170/45", "LSB read as USB (must fail)", "clean", "ours " + score(txt, ours(x, "rtty", "170", "45", "usb")), "fldigi " + score(txt, fldigi(F, "RTTY", 1000, x)))
    F.close()
def shifts():
    p = 7510; idx = {85: 1, 170: 3, 200: 5, 425: 8, 450: 10, 850: 9}
    for sh in idx:
        for bd in ("45", "50"):
            F = fld.Fldigi("%s/run/h-%d-%s" % (W, sh, bd), p, {"RTTYSHIFT": idx[sh], "RTTYCUSTOMSHIFT": 450, "RTTYBAUD": 2 if bd == "50" else 1}); p += 1
            for stop in (("1", "1.5", "2") if sh == 170 else ("1.5",)):
                for sb in ("usb", "lsb"):
                    y = air(send("rtty", str(sh), bd, stop, sb, MSG)); o = ours(y, "rtty", str(sh), bd, sb); f = fldigi(F, "RTTY", 915 + sh // 2, y, sb == "lsb")
                    say("RTTY %d/%s" % (sh, bd), "%s stop bits, %s" % (stop, sb), "clean", "ours " + score(MSG, o), "fldigi " + score(MSG, f))
            F.close()
def psk():
    F = fld.Fldigi(W + "/run/h-psk", 7540); txt = MSG.lower() + "".join(map(chr, range(33, 127))) + " the quick brown fox jumps over the lazy dog 599 73 "
    for b, lv in (("31", [-6, -8, -10, -12, -14]), ("63", [-3, -5, -7, -9, -11]), ("125", [0, -2, -4, -6, -8])):
        text_mode(F, "PSK" + b, "", txt * (int(b) // 31), ["psk", b, txt * (int(b) // 31)], "BPSK" + b, 500, lv, ["psk", b])
    F.close()

def screen(home):
    d = open(home + "/Xvfb_screen0", "rb").read(); h = np.frombuffer(d[:100], ">u4"); wide, high, line, col = int(h[4]), int(h[5]), int(h[12]), int(h[19])
    return np.frombuffer(d, np.uint8, high * line, int(h[0]) + 12 * col).reshape(high, line)[:, :wide * 4].reshape(high, wide, 4)[:, :, 2::-1]
def ppm(p, im): open(p, "wb").write(b"P6\n%d %d\n255\n" % (im.shape[1], im.shape[0]) + np.ascontiguousarray(im).tobytes())
def hell():
    os.environ["FEED_DRAW"] = "1"; F = fld.Fldigi(W + "/run/h-hell", 7550, {"FELDHELL": 1}); txt = "CQ DE VE9XXX 599 QTH LONDON 0123 THE QUICK BROWN FOX"
    x = send("hell", txt)
    for n, off, snr in [("clean", 0, None)] + ([] if CLEAN else [("20 Hz off", 20, None), ("100 Hz off", 100, None), ("0 dB", 0, 0), ("-6 dB", 0, -6), ("-10 dB", 0, -10)]):
        y = air(x, off, snr); o = np.frombuffer(ours(y, "hell"), np.uint8).reshape(-1, 14)
        o = 255 - np.kron(o.T[::-1], np.ones((3, 3), np.uint8)); k = max(1, o.shape[1] // 1200 + 1); o = np.vstack([np.pad(o[:, i * 1200:(i + 1) * 1200], ((4, 4), (0, max(0, 1200 - o[:, i * 1200:(i + 1) * 1200].shape[1]))), constant_values=200) for i in range(k)])
        ppm("%s/out/hell-ours-%s.ppm" % (W, n.replace(" ", "-")), np.repeat(o[:, :, None], 3, 2).astype(np.uint8))
        fldigi(F, "FELDHELL", 1000, y); time.sleep(1.5); ppm("%s/out/hell-fldigi-%s.ppm" % (W, n.replace(" ", "-")), screen(F.home)); say("Hell", n, "pictures in out/")
    F.close()

def bands(x):
    f, t, s = ss.stft(x.astype(float), 8000, nperseg=320, noverlap=160); e = np.log10(np.abs(s) ** 2 + 1.0)
    return np.stack([e[(f >= a) & (f < b)].mean(0) for a, b in ((200, 600), (600, 1200), (1200, 2000), (2000, 3200))])
def alike(a, b):
    """how alike two pieces of speech sound to a vocoder's grain: the best correlation of their levels in four bands, any delay"""
    A, C = bands(a), bands(b); best = 0.0
    for d in range(-150, 150):
        P, Q = A[:, max(0, -d):], C[:, max(0, d):]; q = min(P.shape[1], Q.shape[1])
        if q > 250: best = max(best, np.mean([np.corrcoef(P[k, :q], Q[k, :q])[0, 1] for k in range(4)]))
    return best
def freedv():
    sp = np.fromfile(W + "/speech.raw", "<i2")
    for m, lv in (("1600", [6, 4, 2, 0]), ("700D", [2, 0, -2, -4])):
        i16 = lambda y: (ss.resample_poly(y, 2, 3) * 32767 * 0.5 / 0.5).astype("<i2")
        def deb(y, *a):
            i16(y).tofile(W + "/run/f.raw"); p = subprocess.run([B + "freedv_rx", m, W + "/run/f.raw", W + "/run/f.out"] + list(a), capture_output=True, text=True); return p.stderr, np.fromfile(W + "/run/f.out", "<i2")
        def stock(src, *a):
            src.tofile(W + "/run/s.raw"); run(B + "freedv_tx", m, W + "/run/s.raw", W + "/run/s.out", *a); return ss.resample_poly(np.fromfile(W + "/run/s.out", "<i2") / 32768.0, 3, 2)
        x = air(send("fdv", m, W + "/speech.raw")); e, d = deb(x); _, dd = deb(air(stock(sp))); o = np.frombuffer(run(B + "read", "fdv", m, input=i16(x).tobytes()), "<i2")
        say("FreeDV " + m, "speech", "clean", "like what was said: ours %.2f" % alike(sp, o), "freedv_rx %.2f" % alike(sp, d), "freedv_tx to freedv_rx %.2f" % alike(sp, dd), "letters beside it [%s]" % " ".join(e.split())[-160:])
        own = send("fdvtest", m, "60"); st = stock(np.zeros(8000 * 60, "<i2"), "--testframes"); k = 1 / 0.5
        for n, off, snr in [("clean", 0, None)] + ([] if CLEAN else [("20 Hz off", 20, None), ("100 Hz off", 100, None)] + [("%d dB" % l, 0, l) for l in lv]):
            y = air(own, off, snr); z = air(st, off, snr); g = run(B + "read", "fdvtest", m, input=i16(y).tobytes()).split()
            say("FreeDV " + m, "test frames", n, "ours %.2f %% of %s bits wrong, in step %s of %s" % (100 * int(g[1]) / max(1, int(g[0])), g[0].decode(), g[3].decode(), g[2].decode()),
                "freedv_rx: " + " ".join(deb(y, "--testframes")[0].split())[-150:], "freedv_tx to freedv_rx: " + " ".join(deb(z, "--testframes")[0].split())[-150:])

MODES = [("Martin M1", 320, 256), ("Scottie S1", 320, 256), ("Robot 36", 320, 240), ("PD120", 640, 496)]
def picture(k, w, h):
    from scipy import ndimage
    r = np.random.default_rng([5, k]); y, x = np.mgrid[0:h, 0:w].astype(np.float64); x /= w; y /= h
    im = np.stack([128 + 90 * np.sin(2 * np.pi * (a * x + b * y) + c) for a, b, c in r.uniform(-1.5, 1.5, (3, 3))], 2)
    for _ in range(7):
        cx, cy, q = r.uniform(0.1, 0.9), r.uniform(0.1, 0.9), r.uniform(0.05, 0.2); im[np.hypot(x - cx, y - cy) < q] = r.uniform(0, 255, 3)
    b = slice(int(h * 0.85), int(h * 0.95)); im[b] = np.where((x[b] * 16).astype(int)[..., None] % 2 > 0, 230, 30)
    for i, c in enumerate(((255, 0, 0), (0, 255, 0), (0, 0, 255), (255, 255, 0), (0, 255, 255), (255, 0, 255), (255, 255, 255), (0, 0, 0))): im[:h // 10, i * w // 8:(i + 1) * w // 8] = c
    return np.clip(ndimage.gaussian_filter(im, (0.5, 0.5, 0)), 0, 255).astype(np.uint8)
def load(p): d = open(p, "rb").read().split(b"\n", 3); w, h = map(int, d[1].split()); return np.frombuffer(d[3], np.uint8, w * h * 3).reshape(h, w, 3)
def psnr(a, b):
    if a.shape != b.shape: return 0.0
    a = a.astype(np.float32); b = b.astype(np.float32); return 10 * np.log10(255 ** 2 / max(1e-3, min(np.mean((np.roll(a, s, 1)[:, 8:-8] - b[:, 8:-8]) ** 2) for s in range(-6, 7))))
def qsstv(raw, sens, slant):
    """QSSTV itself, reading the sound through ALSA's file device as fast as it can take it"""
    out = W + "/run/qsstv"; home = out + "/home"; cfg = home + "/.config/ON4QZ"; shutil.rmtree(out, ignore_errors=True); os.makedirs(cfg); os.makedirs(out + "/rx")
    for d in ("rx_drm", "tx_sstv", "tx_drm", "tx_stock", "templates", "audio"): os.makedirs(home + "/qsstv/" + d)
    open(cfg + "/qsstv_9.0.conf", "w").write("[SOUND]\nalsaSelected=true\npulseSelected=false\ninputAudioDevice=ref\noutputAudioDevice=null\n[DIRECTORIES]\nrxSSTVImagesPath=%s/rx\n"
        "[RX]\nautoSave=true\nsensitivity=%d\nautoSlantAdjust=%s\ndefaultImageFormat=ppm\n[OPERATOR]\ncallsign=N0CALL\n" % (out, sens, slant))
    open(home + "/.asoundrc", "w").write('pcm.ref { type file slave.pcm "null" file "/dev/null" infile "%s" format "raw" }\n' % raw)
    p = subprocess.Popen(["qsstv"], env=dict(os.environ, HOME=home, QT_QPA_PLATFORM="offscreen", XDG_RUNTIME_DIR=home), stdout=open(out + "/log", "w"), stderr=subprocess.STDOUT, cwd=home)
    size = os.path.getsize(raw); t0 = time.time(); done = None
    while p.poll() is None and time.time() - t0 < 300:
        pos = 0
        for f in glob.glob("/proc/%d/fd/*" % p.pid):
            try:
                if os.readlink(f) == raw: pos = int(open(f.replace("/fd/", "/fdinfo/")).readline().split()[1])
            except OSError: pass
        if pos >= size:
            done = done or time.time()
            if time.time() - done > 4: break
        time.sleep(0.5)
    p.kill(); p.wait()
    if done is None: say("QSSTV stopped early")
    return [load(f) for f in sorted(glob.glob(out + "/rx/*.ppm"))]
def sstv():
    for k, (name, w, h) in enumerate(MODES):
        im = picture(k, w, h); src = W + "/run/src.ppm"; ppm(src, im); ppm("%s/out/sstv-%d-sent.ppm" % (W, k), im); x = send("sstv", str(k), src)
        for n, off, snr in [("clean", 0, None)] + ([] if CLEAN else [("20 Hz off", 20, None), ("100 Hz off", 100, None), ("15 dB", 0, 15), ("8 dB", 0, 8), ("3 dB", 0, 3)]):
            y = air(x, off, snr, lead=3, tail=12); raw = W + "/run/a.raw"; (ss.resample_poly(y, 4, 1) * 32767 * 0.25 / 0.1 * 0.7).clip(-32767, 32767).astype("<i2").tofile(raw)
            p = W + "/run/ours.ppm"; os.path.exists(p) and os.unlink(p); rows = int(ours(y, "sstv", p)); got = {"ours": [load(p)] if rows else [], "QSSTV": qsstv(raw, 1, "false") if snr is None else [], "QSSTV DX, slant": qsstv(raw, 3, "true")}
            for q, g in got.items():
                if g and n in ("clean", "100 Hz off"): ppm("%s/out/sstv-%d-%s-%s.ppm" % (W, k, q.split(",")[0].replace(" ", ""), n.split()[0]), max(g, key=lambda a: psnr(a, im)))
            say(name, n, *("%s: %d picture, %.1f dB" % (q, len(g), max([psnr(a, im) for a in g], default=0)) for q, g in got.items()))

os.makedirs(W + "/out", exist_ok=True); os.makedirs(W + "/run", exist_ok=True)
for a in sys.argv[1:]:
    if a != "clean": {"rtty": rtty, "shifts": shifts, "psk": psk, "hell": hell, "freedv": freedv, "sstv": sstv}[a]()
