#!/usr/bin/env python3
"""How often the radio's JS8 word list shows "?", measured on firmware/test/data/js8_corpus.txt (or --lines NAME there).
Builds firmware/test/test_js8_words.c once for each cap ("radio": the words the radio keeps, radio_words.txt; a
number: the first so many of JS8Call's list; the grids by rule in each), sends the corpus with each, decodes what the full list (JS8Call's 262,144 words) sent with each cap, and prints the tables.
Usage (from the repository root, through tools/capped.sh): js8_words.py WORKDIR [--golden] [--caps radio,10800,...] [--lines js8_ham_lines]
--golden also writes the lines' _full.txt beside them, the frames JS8Call's list sends (the test decodes them)."""
import os
import re
import statistics
import subprocess
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import gen_tables  # noqa: E402

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
FW = ROOT + '/firmware'
NAME = sys.argv[sys.argv.index('--lines') + 1] if '--lines' in sys.argv else 'js8_corpus'
CORPUS = FW + '/test/data/%s.txt' % NAME
FULL = 262144
KEEP = ROOT + '/tools/js8/radio_words.txt'
EXCL = {'World', 'Celsius', 'Christmas', 'Thanksgiving', 'Tuesday', 'Thursdays', 'Saturday', 'December', 'June', 'General',
        'Advanced', 'Normal', 'Fast', 'Slow', 'Turbo', 'Six', 'Hello', 'English', 'Happy', 'Merry', 'New', 'Year', 'Es', 'Hi', 'Hihi'}
CALL = re.compile(r'^(?:[A-Z0-9]{1,3}/)?[A-Z0-9]{1,2}[0-9][A-Z]{1,4}(?:/[A-Z0-9]{1,4})?$')
GRID = re.compile(r'^[A-R]{2}[0-9]{2}(?:[A-X]{2})?$')
NUM = re.compile(r'^[-+]?[0-9][0-9.,]*$')


def run(cmd, **kw):
    return subprocess.run(cmd, check=True, capture_output=True, text=True, encoding='latin-1', **kw).stdout


def build(work, cap):
    name = 'full' if cap is None else str(cap)
    tab, exe = '%s/t_%s.c' % (work, name), '%s/p_%s' % (work, name)
    made = run(['python3', '-I', ROOT + '/tools/js8/gen_tables.py', FW + '/third_party/js8call', tab] +
               ([] if cap is None else ['--keep', KEEP] if cap == 'radio' else ['--words', str(cap)]))
    run(['cc', '-std=c11', '-O2', '-Wall', '-Wextra', '-Werror', '-I' + FW + '/arena', '-I' + FW + '/js8'] +
        [FW + '/test/test_js8_words.c', tab, '-o', exe, '-lm'])
    return exe, int(re.search(r'\((\d+) bytes packed\)', made).group(1))


def held(cap):
    """the indices a build gives a text for"""
    if cap is None:
        return range(FULL)
    keep = gen_tables.read_keep(KEEP) if cap == 'radio' else set(range(cap))
    return keep | {i for i in range(gen_tables.G0, gen_tables.G1) if gen_tables.grid_word(i)}


def parse_send(text):
    rows = []
    for ln in text.split('\n')[1:]:
        if not ln:
            continue
        f = ln.split('\t')
        if f[0] == '-1':
            rows.append(None)
            continue
        nf, bits = int(f[0]), int(f[1])
        frames = f[2:2 + nf]
        pcs = []
        for p in f[2 + nf:]:
            i, s, t = p.split('|', 2)
            pcs.append((int(i), int(s), t))
        rows.append((nf, bits, frames, pcs))
    return rows


def tokens(pcs, have):
    """the tokens of a sent message, each with the number of its pieces not in have"""
    toks, cur, q = [], '', 0
    for idx, sep, t in pcs:
        capped = 0 <= idx and idx not in have
        for c in t:
            if c == ' ':
                if cur:
                    toks.append((cur, q)); cur, q = '', 0
            else:
                cur += c
        q += capped
        if sep or idx < 0 and False:
            if cur:
                toks.append((cur, q)); cur, q = '', 0
    if cur:
        toks.append((cur, q))
    return toks


def expected(pcs, have):
    return ''.join(('?' if 0 <= i and i not in have else t) + (' ' if s else '') for i, s, t in pcs)


def kinds(lines, dic):
    first_cap = {}
    for ln in lines:
        for k, w in enumerate(ln.split()):
            s = w.strip('.,!?;:')
            if k and s[:1].isupper() and not s.isupper() and s not in EXCL:
                first_cap[s.upper()] = 1

    def kind(o, k):
        s = o.strip('.,!?;:')
        u = s.upper()
        if GRID.match(u) and s.isupper():
            return 'grid'
        if CALL.match(u) and s.isupper() and any(c.isdigit() for c in u) and any(c.isalpha() for c in u):
            return 'callsign'
        if NUM.match(s):
            return 'number'
        if any(c.isdigit() for c in s):
            return 'mixed'
        if s.isupper() and len(s) >= 2:
            return 'abbreviation'
        if s[:1].isupper() and s not in EXCL and (k or u in first_cap):
            return 'name'
        return 'word' if u in dic else 'unlisted'
    return kind


def pct(a, b):
    return '%.1f%%' % (100.0 * a / b) if b else '-'


def main():
    work = sys.argv[1]
    os.makedirs(work, exist_ok=True)
    caps = ['radio', 10800]
    if '--caps' in sys.argv:
        caps = [x if x == 'radio' else int(x) for x in sys.argv[sys.argv.index('--caps') + 1].split(',')]
    lines = [x.rstrip('\n') for x in open(CORPUS, encoding='latin-1') if x.strip()]
    jm = open(FW + '/third_party/js8call/jsc_map.cpp', encoding='latin-1').read()
    dic = set(re.findall(r'"((?:[^"\\]|\\.)*)"\s*(?:/\*.*?\*/)?\s*,\s*\d+\s*,\s*\d+\s*\}', jm[jm.index('map['):]))
    kind = kinds(lines, dic)
    exe, flash = build(work, None)
    full = parse_send(run([exe, 'send', CORPUS]))
    assert len(full) == len(lines) and all(full), 'a corpus line is not sendable'
    ffile = work + '/full_frames.txt'
    with open(ffile, 'w', encoding='latin-1') as fh:
        for r in full:
            fh.write('%d\t%d\t%s\n' % (r[0], r[1], '\t'.join(r[2])))
    if '--golden' in sys.argv:
        with open(FW + '/test/data/%s_full.txt' % NAME, 'w', encoding='latin-1') as fh:
            fh.write(open(ffile, encoding='latin-1').read())
    ftot = (sum(r[0] for r in full), sum(r[1] for r in full))
    toks_all = [tokens(r[3], held(None)) for r in full]
    kinds_all = []
    for ln, tk in zip(lines, toks_all):
        ow = ln.split()
        assert len(ow) == len(tk), (ln, tk)
        kinds_all.append([kind(o, k) for k, o in enumerate(ow)])
    ntok = sum(len(t) for t in toks_all)
    kc = {}
    for ks in kinds_all:
        for k in ks:
            kc[k] = kc.get(k, 0) + 1
    order = ['callsign', 'grid', 'number', 'mixed', 'abbreviation', 'name', 'word', 'unlisted']
    print('corpus: %d lines, %d words, JS8Call full list sends %d frames, %d bits' % (len(lines), ntok, ftot[0], ftot[1]))
    print('words by kind: ' + ', '.join('%s %d' % (k, kc.get(k, 0)) for k in order))
    rcv, snd = [], []
    for cap in caps:
        exe, flash = build(work, cap)
        have = held(cap)
        dec = run([exe, 'recv', ffile]).split('\n')[:len(lines)]
        sent = parse_send(run([exe, 'send', CORPUS]))
        ql = qpieces = qtok = pins = 0
        bykind = {}
        for i, (ln, r) in enumerate(zip(lines, full)):
            assert dec[i] == expected(r[3], have), (cap, ln, dec[i], expected(r[3], have))
            q = dec[i].count('?') - ln.count('?')
            if q > 0:
                ql += 1; pins += q
            for (t, qq), k in zip(toks_all[i] and tokens(r[3], have), kinds_all[i]):
                if qq:
                    qtok += 1; bykind[k] = bykind.get(k, 0) + 1
                    qpieces += qq
        ex_f = [s[0] - r[0] for s, r in zip(sent, full)]
        ex_b = [s[1] - r[1] for s, r in zip(sent, full)]
        rcv.append((cap, flash, ql, qtok, qpieces, bykind))
        snd.append((cap, ex_f, ex_b, sum(s[0] for s in sent), sum(s[1] for s in sent)))
        if cap == 'radio':
            print('pins: radio frames %d bits %d, JS8Call frames %d bits %d, decode lines %d "?" %d' %
                  (sum(s[0] for s in sent), sum(s[1] for s in sent), ftot[0], ftot[1], ql, pins))
    print('\nReceive: JS8Call sends, the radio shows "?"  (lines | words | by kind: words of that kind shown as "?")')
    print('| cap | flash, the list and its index | lines with ? | words ? | ' + ' | '.join(order) + ' |')
    for cap, flash, ql, qtok, qp, bk in rcv:
        print('| %s | %d | %s | %s | ' % (cap, flash, pct(ql, len(lines)), pct(qtok, ntok)) +
              ' | '.join('%s of %d' % (pct(bk.get(k, 0), kc.get(k, 0)), kc.get(k, 0)) for k in order) + ' |')
    print('\nSend: the radio at its cap vs JS8Call (extra over the full list, per line)')
    print('| cap | frames/bits total | extra frames: lines with, median, worst | extra bits: median, mean, worst |')
    print('| full | %d / %d | - | - |' % ftot)
    for cap, ef, eb, tf, tb in snd:
        print('| %s | %d / %d | %s, %d, %d | %d, %.1f, %d |' % (cap, tf, tb, pct(sum(1 for x in ef if x > 0), len(ef)),
              statistics.median(ef), max(ef), statistics.median(eb), statistics.mean(eb), max(eb)))


if __name__ == '__main__':
    main()
