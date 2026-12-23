# SPDX-License-Identifier: GPL-3.0-or-later
"""FreeDV 1600 and 700D: bit errors and time in sync on codec2's test frames. The radio's copy of codec2 and Debian's."""
import sys
from concurrent.futures import ProcessPoolExecutor
import numpy as np
import chan

FS = 8000
PROGS = {'ours': '/w/fdv_ours', 'codec2': '/w/fdv_deb'}
CONDS = {
    'steady': ({'1600': range(-2, 13, 2), '700D': range(-6, 7, 2)}, lambda x, l, r: chan.noise(x, FS, l, r)),
    'fading 1 Hz, 2 ms': ({'1600': range(4, 23, 6), '700D': range(0, 13, 4)}, lambda x, l, r: chan.noise(chan.watterson(x, FS, 1, 2, r), FS, l, r, chan.power(x))),
    'clock 100 ppm': ({'1600': [6], '700D': [2]}, lambda x, l, r: chan.noise(chan.clock(x, 100), FS, l, r)),
    'tuned 20 Hz off': ({'1600': [6], '700D': [2]}, lambda x, l, r: chan.noise(chan.shift(x, FS, 20), FS, l, r)),
    'noise alone': ({'1600': [-99], '700D': [-99]}, lambda x, l, r: r.standard_normal(len(x), dtype=np.float32)),
}


def cell(a):
    cond, mode, level, sec = a
    x = np.frombuffer(chan.run(['/w/fdv_deb', 'tx', mode, str(sec)]), '<i2').astype(np.float32) / 32768
    y = CONDS[cond][1](x, level, np.random.default_rng([list(CONDS).index(cond), int(mode[:3]), level + 100]))
    out = []
    for p in PROGS.values():
        t = [float(v) for v in chan.run([p, 'rx', mode], input=chan.s16(y / 2).tobytes()).split()]
        out.append('%s, %s, %.0f %%, %.1f' % ('%.2f %%' % (100 * t[1] / t[0]) if t[0] else '-', '%.2f %%' % (100 * t[3] / t[2]) if t[2] else '-', t[4], t[5]))
    return cond, mode, level, out


def main():
    sec = 60 if 'quick' in sys.argv else 300
    jobs = [(c, m, l, 1800 if c == 'noise alone' and sec > 60 else sec) for c in CONDS for m in ('1600', '700D') for l in CONDS[c][0][m]]
    print('each: raw bit errors, coded bit errors, time in sync, SNR shown (dB). %d s a cell, SNR in 2500 Hz' % sec)
    print('| condition | mode | SNR | %s |' % ' | '.join(PROGS))
    with ProcessPoolExecutor(2) as ex:
        for c, m, l, out in ex.map(cell, jobs):
            print('| %s | %s | %d | %s |' % (c, m, l, ' | '.join(out)), flush=True)


main()
