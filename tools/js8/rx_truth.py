#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""How many of the JS8 frames in a recording does our decoder find? JS8Call's own decoder (the submodule's) is the
reference; ours runs as the radio runs it, a slice of work every --pass-ms of audio.

  rx_truth.py REC.wav [REC2.wav ...] --work DIR --boost INCLUDE_DIR [--subs NFTS] [--modem COMMIT ...] [--listen DIR]
  rx_truth.py --synth --work DIR --boost INCLUDE_DIR [--subs N] [--snr=-26,-24,-22,-20,-18] [--doppler 0,1]

A recording is 12 kHz mono 16-bit, named rx-YYYYMMDDTHHMMSS.mmmZ.wav for the UTC of its first sample. --control also
plays it backwards, where no frame can be (what "decodes" there is the false rate), and with JS8Call's slots half a
slot off (stations whose clock no decoder allows for): three times JS8Call's work, which is about real time / 10. --modem adds our decoder as it was at
a commit (6fb4a25b: image fc-b4r); the working tree's is always run. --listen: the folder of the listener that ran
beside the recording, for the radio's own counts. Only numbers are printed; the decodes stay in --work, a folder
only you can read (0700, its files 0600) and in no git work tree. Boost is headers only (boost/crc.hpp, multi_index, ccmath)."""
import argparse
import datetime
import hashlib
import json
import os
import re
import subprocess
import sys
from collections import Counter

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(os.path.dirname(HERE))
FW = os.path.join(ROOT, 'firmware')
CALL = os.path.join(FW, 'third_party', 'js8call')
FT8 = os.path.join(FW, 'third_party', 'ft8_lib')
PERIOD = {'N': 15000, 'F': 10000, 'T': 6000, 'S': 30000, 'U': 4000}
BINS = ((-99, -24), (-24, -21), (-21, -18), (-18, -15), (-15, -10), (-10, 99))


def sh(*a, **k):
    return subprocess.run(a, check=True, **k)


def work_tree(path):
    """the git work tree that path (it need not exist yet) is in, links followed; None outside any"""
    d = os.path.realpath(path)
    while True:
        if os.path.lexists(os.path.join(d, '.git')):
            return d
        if d == os.path.dirname(d):
            return None
        d = os.path.dirname(d)


def private(path):
    """a file only the user reads, new or not, opened for writing"""
    f = os.fdopen(os.open(path, os.O_WRONLY | os.O_CREAT | os.O_TRUNC, 0o600), 'w')
    os.fchmod(f.fileno(), 0o600)
    return f


def sum_of(*more):
    """JS8Call's sources and our own files that a build came from: a submodule update changes it, whatever the times say"""
    h = hashlib.sha256()
    for p in [os.path.join(CALL, n) for n in sorted(os.listdir(CALL)) if n.endswith(('.cpp', '.hpp', '.h'))] + list(more):
        with open(p, 'rb') as f:
            h.update(os.path.basename(p).encode() + b'\0' + hashlib.sha256(f.read()).digest())
    return h.hexdigest()


def current(out, s):
    try:
        with open(out + '.sum') as f:
            return os.path.exists(out) and f.read() == s
    except OSError:
        return False


def built(out, s):
    with private(out + '.sum') as f:
        f.write(s)


def build_ref(work, boost):
    out, src = os.path.join(work, 'rx_ref'), os.path.join(HERE, 'rx_ref.cpp')
    s = sum_of(src)
    if current(out, s):
        return out
    moc = '/usr/lib/qt6/moc'
    qt = subprocess.run(['pkg-config', '--cflags', '--libs', 'Qt6Core', 'fftw3f'], check=True, capture_output=True, text=True).stdout.split()
    sh(moc, '-I' + CALL, os.path.join(CALL, 'JS8.cpp'), '-o', os.path.join(work, 'JS8.moc'))
    sh(moc, '-I' + CALL, os.path.join(CALL, 'JS8.hpp'), '-o', os.path.join(work, 'moc_JS8.cpp'))
    sh('g++', '-std=c++20', '-O2', '-fPIC', '-w', '-I' + work, '-I' + CALL, '-isystem', boost, src,
       os.path.join(work, 'moc_JS8.cpp'), '-o', out, *qt)
    built(out, s)
    return out


def build_ours(work, commit=None):
    """our decoder's binary: the working tree's, or js8_modem.c and js8.h as they were at commit"""
    out, js8 = os.path.join(work, 'rx_ours' + ('-' + commit if commit else '')), os.path.join(FW, 'js8')
    if commit:
        js8 = os.path.join(work, 'js8-' + commit)
        os.makedirs(js8, exist_ok=True)
        for f in ('js8_modem.c', 'js8.h'):
            with open(os.path.join(js8, f), 'wb') as o:
                sh('git', '-C', ROOT, 'show', '%s:firmware/js8/%s' % (commit, f), stdout=o)
    tab, gen = os.path.join(work, 'js8_tables.c'), os.path.join(HERE, 'gen_tables.py')
    s = sum_of(gen)
    if not current(tab, s):
        sh(sys.executable, '-I', gen, CALL, tab, stdout=subprocess.DEVNULL)
        built(tab, s)
    sh('cc', '-std=gnu11', '-O2', '-w', '-I' + js8, '-I' + os.path.join(FW, 'js8'), *('-I' + os.path.join(FW, d) for d in ('arena', 'ft8', 'sbflip', 'include')), '-I' + FT8,
       os.path.join(HERE, 'rx_ours.c'), os.path.join(js8, 'js8_modem.c'), tab, os.path.join(FW, 'arena', 'arena.c'),
       os.path.join(FW, 'ft8', 'fx_ring.c'), os.path.join(FW, 'sbflip', 'sbflip.c'), os.path.join(FT8, 'fft', 'kiss_fft.c'),
       os.path.join(FT8, 'fft', 'kiss_fftr.c'), '-lm', '-o', out)
    return out


def frames(cmd, note=None):
    """{(submode, slot, flag bits, text): (SNR, DT ms, Hz)}, the best SNR of a frame decoded twice"""
    r = sh(*map(str, cmd), capture_output=True, text=True)
    if note is not None:
        note.append(r.stderr.strip())
    d = {}
    for line in r.stdout.splitlines():
        s, slot, snr, dt, hz, i3, text = line.split('\t')
        k = (s, int(slot), int(i3), text)
        if k not in d or int(snr) > d[k][0]:
            d[k] = (int(snr), int(dt), float(hz))
    return d


def by_snr(truth, got):
    return ['%d/%d' % (sum(k in got for k in ks), len(ks))
            for lo, hi in BINS for ks in [[k for k, v in truth.items() if lo <= v[0] < hi]]]


def start_ms(path):
    m = re.search(r'rx-(\d{8}T\d{6})\.(\d{3})Z', os.path.basename(path))
    if not m:
        raise SystemExit('%s: the name has no start time' % path)
    t = datetime.datetime.strptime(m.group(1), '%Y%m%dT%H%M%S').replace(tzinfo=datetime.timezone.utc)
    return int(t.timestamp()) * 1000 + int(m.group(2))


def rows(title, table):
    print('%-26s %6s  %s' % (title, 'frames', ' '.join('%9s' % ('<%d' % hi if lo == -99 else '>=%d' % lo) for lo, hi in BINS)))
    for name, n, cells in table:
        print('%-26s %6d  %s' % (name, n, ' '.join('%9s' % c for c in cells)))


def recording(a, wav, ref, ours):
    t0, mins = start_ms(wav) + a.late_ms, (os.path.getsize(wav) - 44) / 24000 / 60
    print('\n%s: %.1f minutes' % (os.path.basename(wav), mins))
    truth, back = {}, {}
    off = {}
    for s in a.subs:
        truth.update(frames([ref, wav, t0, s, 0, 0]))
    for s in a.subs if a.control else '':
        back.update(frames([ref, wav, t0, s, 0, 1]))
        off.update(frames([ref, wav, t0, s, PERIOD[s] // 2, 0]))
    seen = {(k[0], k[2], k[3]) for k in truth}
    off = {k: v for k, v in off.items() if (k[0], k[2], k[3]) not in seen}
    table = [('JS8Call', len(truth), by_snr(truth, truth))]
    keep = {'truth': truth, 'off_clock': off, 'backwards': back}
    for name, exe in ours:
        got, wrong, note = {}, {}, []
        for s in a.subs:
            got.update(frames([exe, wav, t0, s, 0, a.pass_ms], note))
            if a.control:
                wrong.update(frames([exe, wav, t0, s, 1, a.pass_ms]))
        table.append((name, len(got), by_snr(truth, got)))
        keep[name] = got
        both = sorted(got[k][0] - truth[k][0] for k in got if k in truth)
        print('%s: %d frames, %d of JS8Call\'s, SNR %+d dB from its (middle)%s' % (name, len(got), len(both), both[len(both) // 2] if both else 0,
              ', %d backwards' % len(wrong) if a.control else ''))
        print('\n'.join('  %s %s' % x for x in zip(a.subs, note)))
    rows('found, by JS8Call SNR', table)
    print('\nby submode and ten minutes')
    for s in a.subs:
        for name, d in [('JS8Call', truth)] + [(n, keep[n]) for n, _ in ours]:
            c = Counter(int((k[1] * PERIOD[s] - t0) // 600000) for k in d if k[0] == s)
            print('%s %-24s %4d  %s' % (s, name, sum(c.values()), ' '.join('%4d' % c[i] for i in range(int(mins // 10) + 1))))
    if a.control:
        print('JS8Call backwards (false): %d; only half a slot off: %d' % (len(back), len(off)))
    dts = sorted(v[1] for v in truth.values())
    if dts:
        print('DT ms: %d %d %d %d %d (lowest, quarter, middle, three quarters, highest)' % tuple(dts[(len(dts) - 1) * q // 4] for q in range(5)))
    with private(os.path.join(a.work, os.path.basename(wav) + '.json')) as f:
        json.dump({k: [list(x) + list(y) for x, y in v.items()] for k, v in keep.items()}, f)


def synth(a, ref, ours):
    wav = os.path.join(a.work, 'synth.wav')
    for s in a.subs:
        for fd in a.doppler.split(','):
            print('\n%s, %s, frames found of those sent; (false)' % (s, 'steady' if float(fd) == 0 else 'fading, Doppler %s Hz' % fd))
            print('%-26s %s' % ('SNR dB', ' '.join('%9s' % x for x in a.snr.split(','))))
            cells = {}
            for snr in a.snr.split(','):
                sent = frames([ours[0][1], 'gen', wav, s, snr, a.slots, a.signals, a.seed, fd])
                for name, exe in [('JS8Call', ref)] * (not a.no_ref) + ours:
                    got = frames([exe, wav, 0, s, 0, 0] if exe == ref else [exe, wav, 0, s, 0, a.pass_ms])
                    hit = len(set(got) & set(sent))
                    cells.setdefault(name, []).append('%d/%d(%d)' % (hit, len(sent), len(got) - hit))
            for name, c in cells.items():
                print('%-26s %s' % (name, ' '.join('%9s' % x for x in c)))
    os.remove(wav)


def main():
    p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    p.add_argument('wav', nargs='*')
    p.add_argument('--work', required=True)
    p.add_argument('--boost', required=True)
    p.add_argument('--subs', default='NFTS')
    p.add_argument('--modem', action='append', default=[])
    p.add_argument('--pass-ms', type=float, default=8.0, help='audio between two decode slices; 0: no time limit')
    p.add_argument('--late-ms', type=int, default=0, help="added to the name's start time")
    p.add_argument('--listen')
    p.add_argument('--control', action='store_true')
    p.add_argument('--synth', action='store_true')
    p.add_argument('--no-ref', action='store_true')
    p.add_argument('--snr', default='-26,-24,-22,-20,-18')
    p.add_argument('--doppler', default='0,1')
    p.add_argument('--slots', type=int, default=20)
    p.add_argument('--signals', type=int, default=5)
    p.add_argument('--seed', type=int, default=1)
    a = p.parse_args()
    a.work = os.path.abspath(a.work)
    if work_tree(a.work):
        p.error('--work is inside the git work tree %s: what was received stays out of any' % work_tree(a.work))
    os.umask(0o077)                                  # the programs run from here write there too
    os.makedirs(a.work, mode=0o700, exist_ok=True)
    if os.stat(a.work).st_mode & 0o077:
        p.error('others can read --work: chmod 700 %s, or name a new folder' % a.work)
    ref = build_ref(a.work, a.boost)
    ours = [('ours', build_ours(a.work))] + [('ours at ' + c, build_ours(a.work, c)) for c in a.modem]
    if a.synth:
        synth(a, ref, ours)
    for w in a.wav:
        recording(a, w, ref, ours)
    if a.listen:
        with open(os.path.join(a.listen, 'hourly.txt')) as f:
            print('\nthe radio, from the listener:\n' + ''.join(f.readlines()[-2:]).strip())


if __name__ == '__main__':
    main()
