# SPDX-License-Identifier: GPL-3.0-or-later
"""SSTV: pictures started and their error against SNR. Ours and QSSTV (as it ships, and its DX setting with slant correction)."""
import glob, os, shutil, signal as sig, subprocess, sys, time
from concurrent.futures import ProcessPoolExecutor
import numpy as np
from scipy import ndimage
import chan

FS = 48000
W = '/w/sstv'
MODES = [('Martin M1', 320, 256), ('Scottie S1', 320, 256), ('Robot 36', 320, 240), ('PD120', 640, 496)]
PROGS = ['ours', 'QSSTV', 'QSSTV DX']
SET = {'QSSTV': (1, 'false'), 'QSSTV DX': (3, 'true')}
LEVELS = [-3, 0, 3, 6, 9, 12, 15, 20, 30]


def cw(x, l, r):
    t = np.arange(len(x)) * (2 * np.pi * 2500 / FS)
    return chan.noise(x + np.sin(t).astype(np.float32) * np.float32(np.sqrt(2 * chan.power(x)) * 10 ** 1.5), FS, l, r, chan.power(x))


CONDS = {
    'steady': (LEVELS, lambda x, l, r: chan.noise(x, FS, l, r)),
    'fading 0.5 Hz, 1 ms': ([6, 12, 20, 30], lambda x, l, r: chan.noise(chan.watterson(x, FS, 0.5, 1, r), FS, l, r, chan.power(x))),
    'clock 100 ppm': ([20], lambda x, l, r: chan.noise(chan.clock(x, 100), FS, l, r)),
    'tuned 50 Hz off': ([20], lambda x, l, r: chan.noise(chan.shift(x, FS, 50), FS, l, r)),
    'carrier at 2500 Hz, +30 dB': ([20], cw),
}


def picture(k, w, h):
    """a made-up picture: smooth colours, edges, bars and fine text-like marks; another one for each k"""
    r = np.random.default_rng([5, k])
    y, x = np.mgrid[0:h, 0:w].astype(np.float64); x /= w; y /= h
    im = np.stack([128 + 90 * np.sin(2 * np.pi * (a * x + b * y) + c) for a, b, c in r.uniform(-1.5, 1.5, (3, 3))], 2)
    for _ in range(7):
        cx, cy, q = r.uniform(0.1, 0.9), r.uniform(0.1, 0.9), r.uniform(0.05, 0.2)
        m = (np.hypot(x - cx, y - cy) < q) if r.integers(2) else ((abs(x - cx) < q) & (abs(y - cy) < q / 2))
        im[m] = r.uniform(0, 255, 3)
    b = slice(int(h * 0.85), int(h * 0.95))
    im[b] = np.where((x[b] * 16).astype(int)[..., None] % 2 > 0, 230, 30)
    m = np.kron(r.integers(0, 2, (h // 40 + 1, w // 4 + 1)), np.ones((8, 4)))
    m = np.pad(m, ((h // 20, 0), (0, 0)))[:h, :w]; m = np.pad(m, ((0, h - m.shape[0]), (0, w - m.shape[1])))
    im[m > 0] = 255
    return np.clip(ndimage.gaussian_filter(im, (0.5, 0.5, 0)), 0, 255).astype(np.uint8)


def ppm(path, im):
    open(path, 'wb').write(b'P6\n%d %d\n255\n' % (im.shape[1], im.shape[0]) + im.tobytes())


def load(path):
    d = open(path, 'rb').read()
    p = d.split(b'\n', 3); w, h = map(int, p[1].split())
    return np.frombuffer(p[3], np.uint8).reshape(h, w, 3)


def psnr(a, b):
    """over the best sideways shift to 6 pixels, so a constant offset isn't counted as noise"""
    if a.shape != b.shape:
        return 0.0
    a = a.astype(np.float32); b = b.astype(np.float32); m = 8
    e = min(np.mean((np.roll(a, s, 1)[:, m:-m] - b[:, m:-m]) ** 2) for s in range(-6, 7))
    return 10 * np.log10(255 ** 2 / max(e, 1e-3))


def qsstv(raw, prog, out):
    """QSSTV itself, reading the audio through ALSA's file device as fast as it can take it"""
    home = out + '/home'; cfg = home + '/.config/ON4QZ'
    for d in (cfg, out + '/rx'):
        os.makedirs(d)
    for d in ('rx_drm', 'tx_sstv', 'tx_drm', 'tx_stock', 'templates', 'audio'):
        os.makedirs(home + '/qsstv/' + d)
    s, slant = SET[prog]
    open(cfg + '/qsstv_9.0.conf', 'w').write('[SOUND]\nalsaSelected=true\npulseSelected=false\ninputAudioDevice=ref\noutputAudioDevice=null\n'
        '[DIRECTORIES]\nrxSSTVImagesPath=%s/rx\n[RX]\nautoSave=true\nsensitivity=%d\nautoSlantAdjust=%s\ndefaultImageFormat=ppm\n[OPERATOR]\ncallsign=N0CALL\n' % (out, s, slant))
    open(home + '/.asoundrc', 'w').write('pcm.ref { type file slave.pcm "null" file "/dev/null" infile "%s" format "raw" }\n' % raw)
    env = dict(os.environ, HOME=home, QT_QPA_PLATFORM='offscreen', XDG_RUNTIME_DIR=home)
    p = subprocess.Popen(['qsstv'], env=env, stdout=open(out + '/log', 'w'), stderr=subprocess.STDOUT, cwd=home)
    size = os.path.getsize(raw); t0 = time.time(); done = None
    while p.poll() is None and time.time() - t0 < 900:
        pos = 0
        for f in glob.glob('/proc/%d/fd/*' % p.pid):
            try:
                if os.readlink(f) == raw:
                    pos = int(open(f.replace('/fd/', '/fdinfo/')).readline().split()[1])
            except OSError:
                pass
        if pos >= size:
            done = done or time.time()
            if time.time() - done > 4:
                break
        time.sleep(0.5)
    if done is None:
        print('QSSTV stopped early: pos %d of %d after %.0f s, code %s' % (pos, size, time.time() - t0, p.poll()), flush=True)
    if 'keep' in sys.argv:
        print(prog, 'read %d s of sound in %.0f s' % (size / 2 / FS, (done or time.time()) - t0), flush=True)
    p.kill(); p.wait()
    return [load(f) for f in sorted(glob.glob(out + '/rx/*.ppm'))]


def cell(a):
    cond, level, mode, n = a
    name, w, h = MODES[mode]
    tag = '%s/%d_%d_%d' % (W, list(CONDS).index(cond), level + 50, mode)
    shutil.rmtree(tag, ignore_errors=True); os.makedirs(tag)
    pics = [picture(10 * mode + k, w, h) for k in range(n)]
    x = [np.zeros(FS * 3, np.float32)]
    for k, im in enumerate(pics):
        ppm('%s/%d.ppm' % (tag, k), im)
        x.append(np.frombuffer(chan.run(['/w/tx', str(mode), '%s/%d.ppm' % (tag, k)]), '<i2').astype(np.float32) / 32768)
        x.append(np.zeros(FS * 12, np.float32))
    y = CONDS[cond][1](np.concatenate(x), level, np.random.default_rng([list(CONDS).index(cond), level + 50, mode]))
    raw = tag + '/a.raw'
    chan.s16(y).tofile(raw)
    res = {}
    for p in PROGS:
        out = '%s/%s' % (tag, p.replace(' ', '_')); os.makedirs(out)
        if p == 'ours':
            chan.run('/w/rx sstv %d %s < %s' % (FS, out, raw), shell=True)
            got = [load(f) for f in sorted(glob.glob(out + '/*.ppm'))]
        else:
            got = qsstv(raw, p, out)
        q = np.array([[psnr(g, im) for im in pics] for g in got]).reshape(len(got), n)
        best = [0.0] * n; left = set(range(len(got)))
        for k in range(n):                      # each sent picture takes the received one most like it
            if left:
                g = max(left, key=lambda i: q[i, k])
                best[k] = q[g, k]
                if q[g, k] >= 8:
                    left.discard(g)
        res[p] = (best, len(got))
    os.remove(raw)
    if 'keep' not in sys.argv:
        shutil.rmtree(tag)
    return cond, level, mode, res


def main():
    quick = 'quick' in sys.argv; n = 1 if quick else 3
    os.makedirs(W, exist_ok=True)
    jobs = [(c, l, m, n) for c in CONDS for l in CONDS[c][0] for m in range(4)]
    if quick:
        jobs = [('steady', l, m, n) for l in (6, 20) for m in (0, 2)]
    print('| condition | SNR | mode | ' + ' | '.join('%s: pictures, PSNR dB' % p for p in PROGS) + ' |', flush=True)
    with ProcessPoolExecutor(2) as ex:
        for c, l, m, res in ex.map(cell, jobs):
            print('| %s | %d | %s | %s |' % (c, l, MODES[m][0], ' | '.join('%d of %d (%d saved), %.1f' % (sum(b >= 10 for b in res[p][0]), n, res[p][1],
                  np.mean(res[p][0])) for p in PROGS)), flush=True)


main()
