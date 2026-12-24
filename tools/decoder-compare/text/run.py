#!/usr/bin/env python3
"""One table: run.py MODE [--quick] [--cond NAME,...] [--noise]   (inside the container: see README.md)
The same audio goes to the radio's decoder (bin/ours) and to the real fldigi, once per setting. For each condition the SNR
walks in steps until every decoder has passed 50 % and 90 %; both points are read off by straight lines between the steps.
Each measured point is a line of /w/out/MODE.jsonl, so a run that stops goes on where it was."""
import argparse, concurrent.futures as cf, json, os, subprocess, sys, time
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import numpy as np
import sig, fld
W = "/w"; S = {"shipped": {}, "sql off": {"sql": 0}}
CWS = dict(S); CWS["sql off, SOM"] = {"sql": 0, "cfg": {"CWUSESOMDECODING": 1}}
STD = {"steady": {}, "fading": {"fade": 1, "step": 2}, "20 Hz off": {"off": 20}, "100 ppm": {"ppm": 100}, "neighbour": {"nb": 1}}
def ol(k, t, b, conds=("steady",)):
    n = "%s-%d/%s" % ("OLIVIA" if k == "olivia" else "Cont", t, {1000: "1K", 2000: "2K"}.get(b, b))
    return dict(fl=n, carrier=1500, ours=[k, str(t), str(b), "1500"], chars=400, start=-12, conds={c: STD[c] for c in conds}, nbhz=b + 200)
M = {
 "cw": dict(fl="CW", carrier=750, ours=["cw"], chars=600, start=0, settings=CWS, conds={
    "steady 20": dict(wpm=20), "machine 12": dict(wpm=12), "machine 30": dict(wpm=30), "hand 10 %": dict(wpm=20, jit=.1),
    "hand 20 %": dict(wpm=20, jit=.2), "hand 10 % and 12-30 WPM": dict(wpm=12, wpm2=30, jit=.1), "fading": dict(wpm=20, fade=1, step=2),
    "20 Hz off": dict(wpm=20, off=20), "neighbour": dict(wpm=20, nb=1)}, nbhz=200),
 "rtty": dict(fl="RTTY", carrier=1000, ours=["rtty"], chars=1500, start=-2, conds=STD, nbhz=370),
 "psk31": dict(fl="BPSK31", carrier=500, ours=["psk"], chars=1500, start=-10, conds=STD, nbhz=200, lower=1),
 "navtex": dict(fl="NAVTEX", carrier=1000, ours=["navtex"], chars=2000, start=-5, conds=STD, nbhz=370),
 "sitorb": dict(fl="SITORB", carrier=1000, ours=["navtex"], chars=2000, start=-5, conds={"steady": {}}, nbhz=370),
 "ol8-250": ol("olivia", 8, 250, STD), "ol16-500": ol("olivia", 16, 500), "ol32-1000": ol("olivia", 32, 1000, STD),
 "ol4-250": ol("olivia", 4, 250), "ol64-2000": ol("olivia", 64, 2000), "co8-250": ol("contestia", 8, 250), "co16-1000": ol("contestia", 16, 1000)}

def clean(name, m, F, txt, cond, seed):
    """The clean signal at 12 kHz and its power: fldigi's own sending, or ours for CW."""
    if name == "cw":
        return sig.cw(txt, cond.get("wpm", 20), cond.get("jit", 0), 0, cond.get("wpm2"), pitch=750, seed=seed), 0.5
    p = "%s/run/tx-%s-%d-%d.npy" % (W, name, len(txt), seed)
    if not os.path.exists(p):
        F.mode(m["fl"], m["carrier"]); rate, f = F.tx(txt); x = np.fromfile(f, np.float32); g = np.gcd(rate, sig.FS)
        a = np.flatnonzero(np.abs(x) > 1e-3); x = x[a[0]:a[-1] + 1]
        np.save(p, sig.ss.resample_poly(x, sig.FS // g, rate // g))
    x = np.load(p); return x, float(np.mean(x[len(x) // 10:-len(x) // 10] ** 2))

def score(ref, out):
    n, d, k = map(int, subprocess.run([W + "/bin/ours", "score", ref, out], capture_output=True, text=True, check=True).stdout.split())
    return max(0.0, 1 - d / n), k
def ours(args, base, out): subprocess.run([W + "/bin/ours"] + args, stdin=open(base + ".12000.f32"), stdout=open(out, "wb"), check=True)
def cross(pts, lv):
    s = sorted(pts); hit = None
    for (a, p), (b, q) in zip(s, s[1:]):
        if b == 30: continue
        if p < lv <= q: hit = a + (lv - p) / (q - p) * (b - a)
    return hit

def main():
    ap = argparse.ArgumentParser(); ap.add_argument("mode", choices=M); ap.add_argument("--quick", action="store_true"); ap.add_argument("--half", action="store_true"); ap.add_argument("--sets")
    ap.add_argument("--cond"); ap.add_argument("--noise", action="store_true"); ap.add_argument("--seed", type=int, default=1)
    ap.add_argument("--ours-only", action="store_true"); ap.add_argument("--port", type=int, default=7400); a = ap.parse_args()
    m = M[a.mode]; os.makedirs(W + "/out", exist_ok=True); os.makedirs(W + "/run", exist_ok=True)
    log = "%s/out/%s%s.jsonl" % (W, a.mode, "-quick" if a.quick else "-half" if a.half else ""); old = {}
    if os.path.exists(log):
        for l in open(log): r = json.loads(l); old[(r["cond"], r["snr"], r["who"], r["seed"])] = r["right"]
    sets = {k: v for k, v in m.get("settings", S).items() if not a.sets or k in a.sets.split(",")}; L = open(log, "a"); F = {}
    if not a.ours_only:
        for i, (k, s) in enumerate(sets.items()):
            F[k] = fld.Fldigi("%s/run/%s-%d" % (W, a.mode, i), a.port + i, s.get("cfg"))
    pool = cf.ThreadPoolExecutor(2)          # two fldigi at work at a time; base = "%s/run/%s" % (W, a.mode)
    rate = {"navtex": 11025, "sitorb": 11025}.get(a.mode, 8000)
    def fl(k, b):
        f = F[k]; f.mode(m["fl"], m["carrier"])
        if sets[k].get("sql") == 0: f.r.main.set_squelch(False)
        return f.rx(b)
    def all_(who):                                      # {name: output path}
        out = {}; j = {}
        if "ours" in who: ours(m["ours"], base, base + ".ours"); out["ours"] = base + ".ours"
        for k in who:
            if k != "ours": j[k] = pool.submit(fl, k, base)
        for k, f in j.items(): p = "%s.%s" % (base, k.replace(" ", "_")); open(p, "wb").write(f.result()); out[k] = p
        return out
    names = ["ours"] + list(F)
    if a.noise:
        s = 180 if a.quick else 1800; sig.write(base, sig.noise(s, 77), rate)
        for k, p in all_(names).items():
            t = open(p, "rb").read(); n = len([c for c in t if c > 32])
            L.write(json.dumps(dict(cond="noise %d s" % s, snr=0, who=k, seed=77, right=n)) + "\n"); print("noise %d s: %s printed %d characters" % (s, k, n))
        L.flush()
    n = m["chars"] // (4 if a.quick else 2 if a.half else 1); txt = sig.text(n, a.seed)
    if m.get("lower"): txt = txt.lower()
    if a.mode in ("navtex", "sitorb"): txt = txt.replace("?", "")
    ref = base + ".ref"; open(ref, "w").write(txt)
    for cn, c in m["conds"].items():
        if a.noise or (a.cond and cn not in a.cond.split(",")) or (a.quick and not a.cond and cn != next(iter(m["conds"]))): continue
        x, p = clean(a.mode, m, F.get("shipped"), txt, c, a.seed)
        if c.get("off"): x = sig.shift(x, c["off"])
        if c.get("ppm"): x = sig.clock(x, c["ppm"])
        if c.get("fade"): x = sig.fade(x, 100 + a.seed)
        if c.get("nb"):                                  # the same mode, other text (its middle turned end for end), 30 dB up
            y = clean(a.mode, m, F.get("shipped"), sig.text(n, a.seed + 50).lower() if m.get("lower") else sig.text(n, a.seed + 50), {k: v for k, v in c.items()}, a.seed + 50)[0]
            y = np.resize(sig.shift(y, m["nbhz"]), len(x)); x = x + 10 ** 1.5 * y
        step = 2 if a.quick or a.half else c.get("step", 1); pts = {k: [] for k in names}; asked = set()
        def at(snr, who):
            who = [k for k in who if snr not in [q[0] for q in pts[k]]]
            for k in list(who):
                if (cn, snr, k, a.seed) in old: pts[k].append((snr, old[(cn, snr, k, a.seed)])); who.remove(k)
            if not who: return
            t0 = time.time(); sig.write(base, sig.audio(x, p, snr, 1000 * a.seed + int(snr)), rate); o = all_(who)
            for k in who:
                r, got = score(ref, o[k]); pts[k].append((snr, r))
                L.write(json.dumps(dict(cond=cn, snr=snr, who=k, seed=a.seed, right=round(r, 4), printed=got, sent=len(txt))) + "\n")
            L.flush(); print("%s %+d dB: %s  (%.0f s)" % (cn, snr, "  ".join("%s %.3f" % (k, pts[k][-1][1]) for k in who), time.time() - t0), flush=True)
        at(30, names); hi = {k: False for k in names}; s = m["start"]; at(s, names); up = s
        while up < 14:                                   # up until each has passed 90 %
            who = [k for k in names if max(q[1] for q in pts[k] if q[0] < 30) < .9]
            if not who: break
            up += step; at(up, who)
        dn = s
        while dn > -26:                                  # down until each has been under 50 %
            who = [k for k in names if min(q[1] for q in pts[k]) >= .5]
            if not who: break
            dn -= step; at(dn, who)
        for k in names:
            f50, f90 = cross(pts[k], .5), cross(pts[k], .9)
            print("== %s | %s | 50 %%: %s | 90 %%: %s | clean %.3f" % (cn, k, *("%+.1f" % v if v is not None else "never" for v in (f50, f90)), dict(pts[k])[30]), flush=True)
    for f in F.values(): f.close()
main()
