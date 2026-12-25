#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""FT8, FT4 and WSPR: the radio's decoders against WSJT-X's (jt9 -8, jt9 -5, wsprd), on the same seeded audio.

  weak.py --work DIR ft8|ft4|wspr [--quick] [--cond NAME ...] [--with NAME ...] [--image IMAGE] [--jobs 2]
  weak.py --work DIR --show [ft8|ft4|wspr]

DIR is outside any git work tree. Each cell (a condition at one SNR) is made, decoded by all, counted into
DIR/results.jsonl and its audio deleted; a cell already there is not run again, so a stopped table carries on.
--with adds columns (VARIANTS below). The wx-* ones that switch parts of WSJT-X off need an image whose jt9 is built
with those switches (the README says which)."""
import argparse
import concurrent.futures
import json
import math
import os
import re
import shutil
import subprocess
import sys
import threading
import uuid

HERE = os.path.dirname(os.path.abspath(__file__))
FW = os.path.join(os.path.dirname(os.path.dirname(HERE)), 'firmware')
LIB = os.path.join(FW, 'third_party', 'ft8_lib')
PERIOD = {'ft8': 15.0, 'ft4': 7.5, 'wspr': 120.0}
RUN = ['nice', '-n', '15']
# name: (the SNRs, slots a cell, frames a slot, weak_gen's extra words)
FADE, FADE2 = ['spread=0.5', 'delay=1'], ['spread=1', 'delay=2']
CONDS = {
    'ft8': {'steady': (range(-24, -15), 12, 16, []),
            'fade': (range(-23, -10, 2), 10, 16, FADE),
            'fade2': (range(-23, -10, 2), 10, 16, FADE2),
            'ppm100': ([-20, -18], 12, 16, ['ppm=100']),
            'near30': (range(-23, -12, 2), 12, 6, ['near=30']),
            'crowd20': ([10], 10, 20, ['lo=-24']),
            'crowd40': ([10], 10, 40, ['lo=-24']),
            'noise': ([0], 120, 0, [])},
    'ft4': {'steady': (range(-20, -11), 15, 13, []),
            'fade': (range(-19, -4, 2), 12, 13, FADE),
            'fade2': (range(-19, -4, 2), 12, 13, FADE2),
            'ppm100': ([-17, -14], 15, 13, ['ppm=100']),
            'near30': (range(-19, -8, 2), 15, 5, ['near=30']),
            'crowd20': ([10], 15, 20, ['lo=-20']),
            'noise': ([0], 240, 0, [])},
    'wspr': {'steady': (range(-34, -26), 20, 8, []),
             'fade': (range(-32, -21, 2), 15, 8, FADE),
             'fade2': (range(-32, -17, 2), 15, 8, FADE2),
             'ppm100': ([-31, -29], 20, 8, ['ppm=100']),
             'drift2': ([-31, -29], 20, 8, ['drift=4']),
             'near30': (range(-32, -21, 2), 20, 4, ['near=30']),
             'crowd30': ([0], 8, 30, ['lo=-31']),
             'noise': ([0], 15, 0, [])}}
JT = {'ft8': 'jt9 -8 -d %d', 'ft4': 'jt9 -5 -d %d'}
WS = {1: 'wsprd -qB', 2: 'wsprd -C 500 -o 4', 3: 'wsprd -C 500 -o 4 -d', 4: 'wsprd -C 10000 -o 5 -d',
      5: 'wsprd -C 500 -d', 6: 'wsprd -C 500 -d -B', 7: 'wsprd -C 500 -d -B -q'}
# a column: (modes, ours' slice time in ms or None, WSJT-X's depth, its switches)
VARIANTS = {
    'ours': ('ft8 ft4 wspr', 0, 0, ''),
    'ours-8.5ms': ('ft8 ft4', 8.5, 0, ''),
    'ours-4ms': ('ft8 ft4', 4.0, 0, ''),
    'wx-d3': ('ft8 ft4 wspr', None, 3, ''),
    'wx-d1': ('ft8 ft4 wspr', None, 1, ''),
    'wx-deepest': ('wspr', None, 4, ''),
    'wx-d3-known': ('wspr', None, 3, 'KNOWN=1'),                # each call decoded before, as a beacon heard all day
    'wx-deepest-known': ('wspr', None, 4, 'KNOWN=1'),
    'wx-noosd': ('wspr', None, 5, ''),
    'wx-noosd-1sym': ('wspr', None, 6, ''),
    'wx-noosd-1sym-1try': ('wspr', None, 7, ''),
    'wx-d3-noap': ('ft8 ft4', None, 3, 'WX_NOAP=1'),
    'wx-1pass': ('ft8 ft4', None, 3, 'WX_NOAP=1 WX_PASSES=1 WX_NOSUB=1'),
    'wx-1pass-bp': ('ft8 ft4', None, 3, 'WX_NOAP=1 WX_PASSES=1 WX_NOSUB=1 WX_NOOSD=1'),
    'wx-1pass-bp-1sym': ('ft8 ft4', None, 3, 'WX_NOAP=1 WX_PASSES=1 WX_NOSUB=1 WX_NOOSD=1 WX_NPASS=1'),
}


def build(work):
    """our generator and decoder, from the working tree; True when either came out different (old cells of ours no longer hold)"""
    src = ['arena/arena.c', 'ft8/fx_engine.c', 'ft8/fx_dec.c', 'ft8/fx_code.c', 'ft8/fx_tx.c', 'ft8/fx_ring.c', 'sbflip/sbflip.c', 'wspr/wspr_enc.c', 'wspr/wspr_rx.c']
    lib = ['ft8/%s.c' % n for n in 'constants crc encode message text'.split()] + ['fft/kiss_fft.c', 'fft/kiss_fftr.c']
    for p in ('gen', 'ours'):
        subprocess.run(['cc', '-std=gnu11', '-O2', '-w', *('-I' + os.path.join(FW, d) for d in 'arena ft8 wspr sbflip include'.split()), '-I' + LIB,
                        os.path.join(HERE, 'weak_%s.c' % p), *(os.path.join(FW, s) for s in src), *(os.path.join(LIB, s) for s in lib),
                        '-lm', '-o', os.path.join(work, p)], check=True)


MINE, OVER = set(), threading.Event()


def checking():
    """a merge check runs on this computer: nothing heavy beside it"""
    return subprocess.run(['pgrep', '-f', '[t]ools/merge-check.sh'], stdout=subprocess.DEVNULL).returncode == 0


def keeper():
    """holds our containers still while a merge check runs"""
    held = set()
    while not OVER.wait(5):
        if checking():
            for n in MINE - held:
                if not subprocess.run(['podman', 'pause', n], capture_output=True).returncode:
                    held.add(n)
        elif held:
            for n in held:
                subprocess.run(['podman', 'unpause', n], capture_output=True)
            held = set()


def slot_of(mode, hhmmss):
    s = int(hhmmss[:2]) * 3600 + int(hhmmss[2:4]) * 60 + int(hhmmss[4:6] or 0)
    return round(s / PERIOD[mode])


def parse_ours(text):
    d = []
    for line in text.splitlines():
        f = line.split('\t')
        d.append((int(f[0]), f[4], float(f[3])))
    return d


def parse_wx(mode, text):
    d = []
    for line in text.splitlines():
        if mode == 'wspr':
            f = line.split()
            if len(f) == 8 and re.fullmatch(r'\d{4}', f[0]):
                d.append((slot_of(mode, f[0]), ' '.join(f[5:]), float(f[1])))
            continue
        m = re.match(r'(\d{6})\s+(-?\d+)\s+(-?[\d.]+)\s+(\d+) [~+]  (.{1,37})', line)
        if m:
            d.append((slot_of(mode, m.group(1)), m.group(5).strip(), float(m.group(2))))
    return d


def cell(a, mode, cond, snr, names):
    slots, sigs, extra = CONDS[mode][cond][1:]
    while checking() and not OVER.wait(10):
        pass
    if a.quick:
        slots = max(4, slots // 5)
    d = os.path.join(a.work, '%s-%s%+d' % (mode, cond, snr))
    shutil.rmtree(d, ignore_errors=True)
    os.makedirs(d)
    # each cell has its own seed, the same on every run
    seed = 1000 * (abs(snr) + 1) + 10 * list(CONDS[mode]).index(cond) + list(CONDS).index(mode)
    subprocess.run(RUN + [os.path.join(a.work, 'gen'), mode, d, str(slots), str(sigs), str(snr), str(seed), *extra], check=True)
    want, sent = set(), set()
    snrs = {}
    with open(os.path.join(d, 'truth.txt')) as f:
        for line in f:
            s, _, _, z, kind, text = line.rstrip('\n').split('\t')
            sent.add((int(s), text))
            snrs[(int(s), text)] = float(z)
            if kind == 'W':
                want.add((int(s), text))
    wavs = sorted(n for n in os.listdir(d) if n.endswith('.wav'))
    out = []
    for name in names:
        _, slice_ms, depth, sw = VARIANTS[name]
        if slice_ms is not None:
            r = subprocess.run(RUN + [os.path.join(a.work, 'ours'), mode, str(slice_ms)] + [os.path.join(d, w) for w in wavs],
                               capture_output=True, text=True, check=True)
            got, note = parse_ours(r.stdout), r.stderr.strip()
        else:
            cmd = WS[depth] if mode == 'wspr' else JT[mode] % depth
            one = 'for f in /w/*.wav; do %s $f; done' % cmd if mode == 'wspr' else '%s /w/*.wav' % cmd
            box = 'weak-' + uuid.uuid4().hex[:12]
            MINE.add(box)
            r = subprocess.run(RUN + ['podman', 'run', '--rm', '--name', box, '--network', 'none', '-v', d + ':/w:ro', a.image, 'sh', '-c',
                                      'mkdir /tmp/r && cd /tmp/r && export OMP_NUM_THREADS=1 %s; [ -z "$KNOWN" ] || cp /w/hashtable.txt .; %s' % (sw, one)],
                               capture_output=True, text=True, stdin=subprocess.DEVNULL)
            MINE.discard(box)
            if r.returncode:
                raise SystemExit('%s: %s' % (name, r.stderr[-400:]))
            got, note = parse_wx(mode, r.stdout), ''
        with open(os.path.join(d, name + '.txt'), 'w') as f:
            f.write(r.stdout)
        keys = {(s, t) for s, t, _ in got}
        err = [z - snrs[(s, t)] for s, t, z in got if (s, t) in want]
        rec = {'mode': mode, 'cond': cond, 'snr': snr, 'name': name, 'hit': len(keys & want), 'of': len(want), 'false': len(keys - sent),
               'slots': slots, 'err': round(sum(err) / len(err), 1) if err else None, 'note': note, 'quick': a.quick}
        out.append(rec)
    for w in wavs:
        os.remove(os.path.join(d, w))
    return out


def fit(points):
    """the SNR of 50 % and its standard error, by a logistic curve through (SNR, hits, frames)"""
    if len(points) < 3 or not any(0.1 < h / n < 0.9 for _, h, n in points):
        return None
    best = {}
    lo, hi = min(p[0] for p in points) - 4, max(p[0] for p in points) + 6
    for i in range(int((hi - lo) * 50)):
        m = lo + i / 50
        for k in (0.2, 0.25, 0.3, 0.35, 0.4, 0.5, 0.6, 0.8, 1.0, 1.25, 1.5, 2.0, 2.5, 3.0):
            v = 0.0
            for s, h, n in points:
                p = min(max(1 / (1 + math.exp(-max(-60, min(60, (s - m) / k)))), 1e-3), 1 - 1e-3)
                v += h * math.log(p) + (n - h) * math.log(1 - p)
            best[m] = max(best.get(m, -1e99), v)
    m = max(best, key=best.get)
    near = [x for x in best if best[x] > best[m] - 0.5]
    return m, (max(near) - min(near)) / 2


def show(a, modes):
    recs = {}
    with open(os.path.join(a.work, 'results.jsonl')) as f:
        for line in f:
            r = json.loads(line)
            recs[(r['mode'], r['cond'], r['name'], r['snr'])] = r
    for mode in modes:
        for cond in CONDS[mode]:
            rows = [n for n in VARIANTS if any(k[:3] == (mode, cond, n) for k in recs)]
            if not rows:
                continue
            snrs = sorted({k[3] for k in recs if k[:2] == (mode, cond)})
            print('\n%s %s (of %s; +n false)' % (mode, cond, '/'.join(sorted({str(r['of']) for k, r in recs.items() if k[:2] == (mode, cond)}))))
            print('%-18s %s   50%% at' % ('dB in 2500 Hz', ' '.join('%6d' % s for s in snrs)))
            for n in rows:
                rs = [recs.get((mode, cond, n, s)) for s in snrs]
                p = fit([(r['snr'], r['hit'], r['of']) for r in rs if r and r['of']])
                print('%-18s %s   %s' % (n, ' '.join('%6s' % ('-' if not r else '%d%s' % (r['hit'], '+%d' % r['false'] if r['false'] else '')) for r in rs),
                                         '%.1f (%.2f)' % p if p else ''))


def main():
    p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    p.add_argument('mode', nargs='?', choices=list(CONDS))
    p.add_argument('--work', required=True)
    p.add_argument('--image', default='localhost/decoder-refs')
    p.add_argument('--cond', nargs='+')
    p.add_argument('--with', nargs='+', dest='more', default=['ours', 'wx-d3'])
    p.add_argument('--snr', type=int, nargs='+')
    p.add_argument('--quick', action='store_true')
    p.add_argument('--show', action='store_true')
    p.add_argument('--jobs', type=int, default=2)
    a = p.parse_args()
    a.work = os.path.abspath(a.work)
    os.makedirs(a.work, exist_ok=True)
    if a.quick:
        a.work = os.path.join(a.work, 'quick')
        os.makedirs(a.work, exist_ok=True)
    if not a.show:
        if not a.mode:
            p.error('which mode?')
        build(a.work)
        res = os.path.join(a.work, 'results.jsonl')
        have = set()
        if os.path.exists(res):
            with open(res) as f:
                have = {(r['mode'], r['cond'], r['snr'], r['name']) for r in map(json.loads, f)}
        jobs = []
        for cond in a.cond or CONDS[a.mode]:
            snrs = list(CONDS[a.mode][cond][0])
            for s in [x for x in a.snr or snrs if x in snrs]:
                names = [n for n in a.more if a.mode in VARIANTS[n][0].split() and (a.mode, cond, s, n) not in have]
                if a.quick and s != snrs[len(snrs) // 2]:
                    continue
                if names:
                    jobs.append((cond, s, names))
        jobs.sort(key=lambda j: abs(j[1] - sorted(CONDS[a.mode][j[0]][0])[len(CONDS[a.mode][j[0]][0]) // 2]))   # the middles first
        threading.Thread(target=keeper, daemon=True).start()
        with concurrent.futures.ThreadPoolExecutor(min(2, a.jobs)) as ex, open(res, 'a') as f:
            for c in concurrent.futures.as_completed([ex.submit(cell, a, a.mode, *j) for j in jobs]):
                for r in c.result():
                    f.write(json.dumps(r) + '\n')
                f.flush()
    show(a, [a.mode] if a.mode else list(CONDS))


if __name__ == '__main__':
    sys.exit(main())
