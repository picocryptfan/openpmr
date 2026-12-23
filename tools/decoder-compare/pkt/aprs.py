# SPDX-License-Identifier: GPL-3.0-or-later
"""APRS, 1200 baud: frames right against SNR. Ours, Dire Wolf's atest (as it ships, and deeper) and multimon-ng on the same audio."""
import os, re, sys
from concurrent.futures import ProcessPoolExecutor
import numpy as np
import chan

FS = 48000
W = '/w/aprs'
OURS = '/w/rx'
PROGS = ['ours', 'dw', 'dw A+', 'dw deep', 'multimon']
ATEST = {'dw': [], 'dw A+': ['-P', 'A+'], 'dw deep': ['-P', 'AD+', '-F', '1']}
# name: (levels, the audio at a level)
CONDS = {
    'level tones': (range(4, 12), lambda x, l, r: chan.noise(x, FS, l, r)),
    'high tone 6 dB down': (range(8, 17), lambda x, l, r: chan.noise(chan.tilt(x, FS, -6), FS, l, r)),
    'high tone 6 dB up': (range(8, 17), lambda x, l, r: chan.noise(chan.tilt(x, FS, 6), FS, l, r)),
    'level, clock 100 ppm': (range(4, 12), lambda x, l, r: chan.noise(chan.clock(x, 100), FS, l, r)),
    'FM, pre-emphasis (CNR)': (range(2, 13), lambda x, l, r: chan.fm(x, FS, l, r)),
    'FM, none (CNR)': (range(2, 13), lambda x, l, r: chan.fm(x, FS, l, r, preemph=False)),
    'FM, fading 8 Hz (CNR)': (range(8, 33, 4), lambda x, l, r: chan.fm(x, FS, l, r, doppler=8.0)),
}


def frames(n, seed):
    """APRS-like frames, each with its own number"""
    r = np.random.default_rng(seed)
    out = []
    for k in range(n):
        src = '%s%d%s-%d' % (r.choice(['VE1', 'N0', 'K7', 'W4']), 0, ''.join(r.choice(list('ABCDEFGH'), 2)), r.integers(1, 15))
        src = src.replace('10', '1').replace('00', '0').replace('70', '7').replace('40', '4')
        path = r.choice(['', ',WIDE1-1', ',WIDE1-1,WIDE2-1', ',WIDE2-2'])
        kind = r.integers(4)
        body = ['!4438.%02dN/06334.%02dW>' % tuple(r.integers(0, 100, 2)), '>', ':VE1ABC-9 :', 'T#%03d,%d,%d,1,2,3,0000' % tuple(r.integers(1, 255, 3))][kind]
        txt = ''.join(r.choice(list('abcdefghij klmnop qrstu 0123456789/='), r.integers(0, 60)))
        out.append('%s>APRS%s:%s%s #%04d' % (src, path, body, txt, k + 1))
    return out


def lines(name, wav):
    if name == 'ours':
        return chan.run('sox %s -t raw -e signed -b 16 -L - | %s aprs %d' % (wav, OURS, FS), shell=True).decode('latin1').splitlines()
    if name == 'multimon':
        t = chan.run('sox %s -t raw -e signed -b 16 -L -r 22050 - | multimon-ng -q -t raw -a AFSK1200 -A -' % wav, shell=True).decode('latin1')
        return [l[6:] for l in t.splitlines() if l.startswith('APRS: ')]
    t = chan.run(['atest'] + ATEST[name] + [wav]).decode('latin1')
    t = re.sub(r'\x1b\[[0-9;]*m', '', t)
    return [m.group(1) for l in t.splitlines() if (m := re.match(r'\[\d[^\]]*\] (.*>.*)', l))]


def cell(a):
    cond, level, part, per = a
    seed = [list(CONDS).index(cond), level + 100, part]
    base = '%s/%d_%d_%d' % (W, seed[0], level, part)
    want = set(frames(per, 1000 + part))
    x, fs = chan.read_wav('%s/clean_%d.wav' % (W, part))
    assert fs == FS
    chan.write_wav(base + '.wav', CONDS[cond][1](x, level, np.random.default_rng(seed)), FS)
    got = {}
    for p in PROGS:
        l = [re.sub(r'(<0x0a>|\.)$', '', s).rstrip() for s in lines(p, base + '.wav')]    # the line's end is in the frame
        got[p] = (len(want & set(l)), sum(1 for s in l if s not in want), len(l) - len(set(l)))
    os.remove(base + '.wav')
    return cond, level, got


def noise_only(a):
    kind, k = a
    r = np.random.default_rng([77, k]); f = '%s/noise_%s_%d.wav' % (W, kind, k)
    x = r.standard_normal(FS * 300, dtype=np.float32)
    if kind == 'FM hiss':
        x = chan.fm(np.zeros(FS * 300) + 1e-9, FS, -60, r)
    chan.write_wav(f, x, FS)
    got = {p: len(lines(p, f)) for p in PROGS}
    os.remove(f)
    return kind, got


def main():
    quick = 'quick' in sys.argv
    if quick:
        PROGS.remove('dw deep')
    parts, per = (1, 60) if quick else (4, 50)
    only = sys.argv[2] if len(sys.argv) > 2 else 'level tones'      # quick [condition]
    os.makedirs(W, exist_ok=True)
    for k in range(parts):
        t = '%s/frames_%d.txt' % (W, k)
        open(t, 'w').write('\n'.join(frames(per, 1000 + k)) + '\n')
        chan.run(['gen_packets', '-r', str(FS), '-o', '%s/clean_%d.wav' % (W, k), t])
    conds = [c for c in CONDS if only in c] if quick else list(CONDS)
    jobs = [(c, l, k, per) for c in conds for l in CONDS[c][0] for k in range(parts)]
    n = parts * per
    tot = {}
    with ProcessPoolExecutor(2) as ex:
        for c, l, got in ex.map(cell, jobs):
            for p in PROGS:
                t = tot.setdefault((c, l, p), [0, 0, 0])
                for i in range(3):
                    t[i] += got[p][i]
        quiet = {} if quick else {k: {p: 0 for p in PROGS} for k in ('white', 'FM hiss')}
        for kind, got in ex.map(noise_only, [(k, i) for k in quiet for i in range(6)]):
            for p in PROGS:
                quiet[kind][p] += got[p]
    print('APRS 1200 baud, %d frames a level, SNR in 2500 Hz (CNR in 10 kHz where marked)' % n)
    for c in conds:
        lv = list(CONDS[c][0])
        print('| %s | %s | half |' % (c, ' | '.join('%d' % l for l in lv)))
        for p in PROGS:
            g = [tot[c, l, p][0] for l in lv]
            print('| %s | %s | %s |' % (p, ' | '.join(map(str, g)), chan.show(chan.half(lv, g, n))))
    print('wrong frames in all: ' + ', '.join('%s %d' % (p, sum(v[1] for k, v in tot.items() if k[2] == p)) for p in PROGS))
    print('same frame twice: ' + ', '.join('%s %d' % (p, sum(v[2] for k, v in tot.items() if k[2] == p)) for p in PROGS))
    for k, v in quiet.items():
        print('30 minutes of %s, frames out: %s' % (k, ', '.join('%s %d' % i for i in v.items())))


main()
