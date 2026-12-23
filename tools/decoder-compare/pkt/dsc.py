# SPDX-License-Identifier: GPL-3.0-or-later
"""DSC calls right against SNR. HF (100 baud) against gmdss-dsc, VHF channel 70 (1200 baud) against vhf-dsc-decoder and
intercept-rx: small open programs, since the usual ones run on Windows only. Their sources are in /w/dsc-src (README)."""
import contextlib, io, json, os, re, sys
from concurrent.futures import ProcessPoolExecutor
import numpy as np
import chan

FS = 48000
W = '/w/dsc'
SRC = '/w/dsc-src'
PROGS = {'hf': ['ours', 'gmdss-dsc'], 'vhf': ['ours', 'vhf-dsc-decoder', 'intercept-rx']}


def cw(x, l, r):
    """a carrier 200 Hz above the upper tone, 30 dB over the call"""
    t = np.arange(len(x)) * (2 * np.pi * 1985 / FS)
    return chan.noise(x + np.sin(t).astype(np.float32) * np.float32(np.sqrt(2 * chan.power(x)) * 10 ** 1.5), FS, l, r, chan.power(x))


CONDS = {
    'hf': {
        'steady': (range(-13, 0), lambda x, l, r: chan.noise(x, FS, l, r)),
        'fading 1 Hz, 2 ms': (range(-8, 17, 3), lambda x, l, r: chan.noise(chan.watterson(x, FS, 1, 2, r), FS, l, r, chan.power(x))),
        'clock 100 ppm': (range(-10, -2), lambda x, l, r: chan.noise(chan.clock(x, 100), FS, l, r)),
        'tuned 20 Hz off': (range(-10, 1), lambda x, l, r: chan.noise(chan.shift(x, FS, 20), FS, l, r)),
        'carrier 200 Hz away, +30 dB': (range(-10, 11, 5), cw)},
    'vhf': {
        'level tones': (range(1, 13), lambda x, l, r: chan.noise(x, FS, l, r)),
        'FM, pre-emphasis (CNR)': (range(0, 13), lambda x, l, r: chan.fm(x, FS, l, r)),
        'FM, fading 8 Hz (CNR)': (range(6, 31, 4), lambda x, l, r: chan.fm(x, FS, l, r, doppler=8.0))},
}


def word(v):
    b = [v >> i & 1 for i in range(7)]
    z = 7 - sum(b)
    return b + [z >> 2 & 1, z >> 1 & 1, z & 1]


def call(frm, to, vhf, rng):
    """an individual test call (M.493: format 120, safety, test), as audio; the dot pattern, phasing, DX and RX copies"""
    pair = lambda s: [int(s[i:i + 2]) for i in range(0, 10, 2)]
    info = [120, 120] + pair(to + '0') + [108] + pair(frm + '0') + [118, 126] + [126] * 6 + [117]
    ecc = 0
    for v in info[1:]:
        ecc ^= v
    c = info + [ecc, 117, 117]
    bits = [i & 1 ^ 1 for i in range(20 if vhf else 200)]
    dx = [125] * 6 + c; rx = list(range(111, 103, -1)) + c
    n = len(c) + 6
    for i in range(n):
        bits += word(dx[i]) + word(rx[i] if i < len(rx) else 117)
    for v in rx[n:]:
        bits += word(117) + word(v)
    baud, y, b = (1200, 1300, 2100) if vhf else (100, 1615, 1785)
    m = int(len(bits) * FS / baud)
    f = np.where(np.array(bits)[np.minimum((np.arange(m) * baud / FS).astype(int), len(bits) - 1)] > 0, y, b)
    x = np.sin(2 * np.pi * np.cumsum(f) / FS + rng.uniform(0, 6.28)).astype(np.float32)
    return x


def ours(raw, vhf):
    t = chan.run('/w/rx %s %d < %s' % ('dscvhf' if vhf else 'dschf', FS, raw), shell=True).decode()
    return [m.groups() if (m := re.search(r'from (\d+) to (\d+)', l)) else (l, '') for l in t.splitlines()]


def digits(d, *names):
    for k in names:
        if d.get(k) is not None:
            return re.sub(r'\D', '', str(d[k]))[:9]
    return ''


def valid(d):
    return all(d.get(k, True) is not False for k in ('ecc_valid', 'is_valid', 'ecc_ok', 'valid', 'complete'))


def theirs(name, base, starts):
    out = []
    if name == 'gmdss-dsc':
        t = chan.run(['python3', '-m', 'gmdss_dsc', 'decode', base + '.wav'], env=dict(os.environ, PYTHONPATH=SRC + '/gmdss-dsc/src')).decode()
        if 'show' in sys.argv:
            print(name, t[:1500], flush=True)
        d = json.loads(t) if t.strip().startswith(('[', '{')) else {}
        out = d if isinstance(d, list) else d.get('calls') or d.get('messages') or [d]
    elif name == 'intercept-rx':
        t = chan.run('python3 -m intercept_rx --mode dsc --rate %d < %s.raw' % (FS, base), shell=True, env=dict(os.environ, PYTHONPATH=SRC + '/intercept-rx')).decode()
        if 'show' in sys.argv:
            print(name, t[:1500], flush=True)
        out = [json.loads(l) for l in t.splitlines() if l.startswith('{')]
    else:                                           # one call a file: each call cut out, as its recorder does
        sys.path.insert(0, SRC + '/vhf-dsc-decoder')
        from dsc_decoder import cli
        x, _ = chan.read_wav(base + '.wav')
        for a, b in starts:
            f = base + '_1.wav'
            chan.write_wav(f, x[a:b], FS)
            o = io.StringIO(); sys.argv, old = ['dsc_decoder', f, '--output', 'json'], sys.argv
            try:
                with contextlib.redirect_stdout(o), contextlib.redirect_stderr(io.StringIO()):
                    cli.main()
            except BaseException as e:
                if 'show' in old and not isinstance(e, SystemExit):
                    print(name, repr(e), flush=True)
            sys.argv = old
            t = o.getvalue()
            if 'show' in sys.argv and a == starts[0][0]:
                print(name, t[:1500], flush=True)
            if '{' in t:
                try:
                    d = json.loads(t[t.index('{'):t.rindex('}') + 1]); out.append(d)
                except ValueError:
                    pass
            os.remove(f)
    return [(digits(d, 'self_id_mmsi', 'source_mmsi', 'source', 'from', 'self_id'),
             digits(d, 'address_mmsi', 'destination_mmsi', 'dest_mmsi', 'destination', 'to', 'address')) for d in out if valid(d)]


def cell(a):
    band, cond, level, part, n = a
    vhf = band == 'vhf'
    r = np.random.default_rng([9, part, vhf]); x = []; want = []; starts = []; pos = 0
    for k in range(n):
        frm, to = '316%06d' % r.integers(0, 10 ** 6), '316%06d' % r.integers(0, 10 ** 6)
        y = call(frm, to, vhf, r); gap = int(FS * r.uniform(0.6, 1.0))
        x += [np.zeros(gap, np.float32), y]; want.append((frm, to))
        starts.append((pos + gap - FS // 4, pos + gap + len(y) + FS // 4)); pos += gap + len(y)
    x.append(np.zeros(FS, np.float32)); x = np.concatenate(x)
    base = '%s/%s%d_%d_%d' % (W, band, list(CONDS[band]).index(cond), level + 50, part)
    y = CONDS[band][cond][1](x, level, np.random.default_rng([list(CONDS[band]).index(cond), level + 50, part, vhf]))
    chan.write_wav(base + '.wav', y, FS); chan.s16(y).tofile(base + '.raw')
    res = {}
    for p in PROGS[band]:
        g = ours(base + '.raw', vhf) if p == 'ours' else theirs(p, base, starts)
        res[p] = (len(set(g) & set(want)), sum(c not in want for c in g))
    os.remove(base + '.wav'); os.remove(base + '.raw')
    return band, cond, level, res


def quiet(a):
    band, k = a
    base = '%s/%squiet%d' % (W, band, k); x = np.random.default_rng([8, k]).standard_normal(FS * 300, dtype=np.float32)
    chan.write_wav(base + '.wav', x, FS); chan.s16(x).tofile(base + '.raw')
    res = {p: len(ours(base + '.raw', band == 'vhf') if p == 'ours' else theirs(p, base, [(i * FS, (i + 3) * FS) for i in range(0, 297, 3)])) for p in PROGS[band]}
    os.remove(base + '.wav'); os.remove(base + '.raw')
    return band, res


def main():
    os.makedirs(W, exist_ok=True)
    q = 'quick' in sys.argv; parts, n = (1, 5) if q else (5, 20)
    conds = {b: list(CONDS[b])[:1] if q else list(CONDS[b]) for b in PROGS}
    jobs = [(b, c, l, k, n) for b in PROGS for c in conds[b] for l in ([0, 12] if q else CONDS[b][c][0]) for k in range(parts)]
    tot = {}; bad = {}
    with ProcessPoolExecutor(2) as ex:
        for b, c, l, res in ex.map(cell, jobs):
            for p, (g, w) in res.items():
                tot[b, c, l, p] = tot.get((b, c, l, p), 0) + g; bad[b, p] = bad.get((b, p), 0) + w
        for b in PROGS:
            for c in conds[b]:
                lv = [0, 12] if q else list(CONDS[b][c][0])
                print('| %s %s | %s | half |' % (b, c, ' | '.join(map(str, lv))))
                for p in PROGS[b]:
                    g = [tot[b, c, l, p] for l in lv]
                    print('| %s | %s | %s |' % (p, ' | '.join(map(str, g)), chan.show(chan.half(lv, g, n * parts))))
        print('%d calls a level, SNR in 2500 Hz (CNR in 10 kHz where marked); wrong calls passed as good: %s' % (n * parts, bad), flush=True)
        if not q:
            s = {}
            for b, res in ex.map(quiet, [(b, k) for b in PROGS for k in range(6)]):
                for p, g in res.items():
                    s[b, p] = s.get((b, p), 0) + g
            print('30 minutes of white noise, calls out: %s' % s)


main()
