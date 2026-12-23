#!/usr/bin/env python3
"""Generates JS8's air-format tables from the JS8Call submodule into the
build folder: the LDPC (174,87) generator and parity-check lists and the
Costas arrays (JS8.cpp, JS8.hpp), the alphabets, the directed commands, the
Huffman code, the group calls, the CQ and HB texts (varicode.cpp) and the
JSC dictionary (jsc_map.cpp). Nothing it writes is committed.
Usage: gen_tables.py JS8CALL_DIR OUT.c [--keep FILE | --words N]
  --keep   the words the radio keeps, as js8_pick.py --write wrote them (radio_words.txt)
  --words  the first N of JS8Call's list, to measure. With neither, all of it. The grids go by rule every time."""
import heapq
import re
import sys

STR = r'"((?:[^"\\]|\\.)*)"'


def unesc(s):
    return s.encode('latin-1', 'backslashreplace').decode('unicode_escape')


def block(text, start, end='};'):
    i = text.index(start)
    j = text.index(end, i)
    return text[i:j]


def cstr(s):
    out = []
    for ch in s:
        o = ord(ch)
        if ch in '"\\':
            out.append('\\' + ch)
        elif 32 <= o < 127:
            out.append(ch)
        else:
            out.append('\\%03o' % o)
    return '"' + ''.join(out) + '"'


# ---- grids: 17,868 of the 17,869 are one run in index order, 100 squares to a field, the fields in A to Z order.
# 32 accented characters sit inside the run, in the places of BO60 to BO91
G0 = 10144                     # AO00
GFIELDS = ('AO AP BB BK BL BO BP BQ CB CM CN CO CP CQ DB DK DL DM DN DO DP DQ EB EJ EK EL EM EN EO EP EQ FB FC FD FE FF FG '
           'FH FI FJ FK FL FM FN FO FP FQ GF GG GH GI GJ GN GO GP GQ HB HD HH HI HP HQ IB IJ IK IL IM IN IO IP JB JF JG JH '
           'JI JJ JK JL JM JN JO JP JQ KB KC KF KG KH KI KJ KK KL KM KN KO KP KQ LB LC LG LH LI LJ LK LL LM LN LO LP LQ MB '
           'MC ME MJ MK ML MM MN MO MP MQ NB NC NJ NK NL NM NN NO NP NQ OB OC OF OG OI OJ OK OL OM ON OO OP OQ PB PC PF PG '
           'PH PI PJ PK PL PM PN PO PP PQ QB QC QE QF QG QH QI QM QN QO QP QQ RB RE RF RG RH RJ RK RO RP').split()
G1 = G0 + 100 * len(GFIELDS)   # one past RP99
GHOLE = range(10704, 10736)
GRID = re.compile(r'^[A-R]{2}[0-9]{2}$')


def grid_word(i):
    """the grid at index i, or None"""
    if not G0 <= i < G1 or i in GHOLE:
        return None
    return '%s%02d' % (GFIELDS[(i - G0) // 100], (i - G0) % 100)


def grid_index(w):
    """the index of grid w, or None: w isn't one word of the list by this rule"""
    if not GRID.match(w) or w[:2] not in GFIELDS:
        return None
    i = G0 + 100 * GFIELDS.index(w[:2]) + int(w[2:])
    return None if i in GHOLE else i


# ---- the words, packed (js8_tables.h) ----
JSC_STEP = 30   # words to a group; JS8_JSC_STEP in js8_tables.h
JSC_LMAX = 15   # the longest Huffman code
JSC_SYMS = 28   # symbols to a table: A to Z, the word's end and the escape
END, ESC = 0, 1
# which Huffman table a letter is in, by the one before it: letters that are followed by much the same ones share a
# table (found by joining the 28 tables, the cheapest pair each time). A word's start and what isn't A to Z go with AIOU
JSC_AFTERS = ('AIOU', 'E', 'N', 'DGSXY', 'BCFHJKLMPQRTVWZ')
JSC_CTX = len(JSC_AFTERS)
JSC_AFTER = {chr(c): next((k for k, s in enumerate(JSC_AFTERS) if chr(c) in s), 0) for c in range(256)} | {'': 0}


def front(items, step=JSC_STEP):
    """(index, word) in byte order as (shared, tail): the letters a word shares with the one before it, 15 at most and
    None for a group's first, and the rest of it"""
    parts = []
    for k, (_, w) in enumerate(items):
        if k % step == 0:
            parts.append((None, w))
            continue
        p, n = items[k - 1][1], 0
        while n < min(15, len(p), len(w)) and p[n] == w[n]:
            n += 1
        parts.append((n, w[n:]))
    return parts


def huff_widths(n):
    """the length of each symbol's Huffman code, from a dict of counts"""
    h = [(v, i, [k]) for i, (k, v) in enumerate(sorted(n.items()))]
    heapq.heapify(h)
    out = dict.fromkeys(n, 0)
    tie = len(h)
    while len(h) > 1:
        a, b = heapq.heappop(h), heapq.heappop(h)
        for k in a[2] + b[2]:
            out[k] += 1
        heapq.heappush(h, (a[0] + b[0], tie, a[2] + b[2]))
        tie += 1
    return out


def canonical(width):
    """symbol to code, shortest first, and among equals the lower symbol"""
    code, out, last = 0, {}, 0
    for s in sorted(width, key=lambda s: (width[s], s)):
        code <<= width[s] - last
        last = width[s]
        out[s] = format(code, '0%db' % last)
        code += 1
    return out


def coded(items):
    """(index, word) in byte order as groups of (table, symbol, bits after it): table JSC_CTX for a count of shared
    letters, else the letter's by the one before it; symbol END, ESC and 8 bits, or the letter"""
    out = []
    for k, ((shared, tail), (_, w)) in enumerate(zip(front(items), items)):
        if k % JSC_STEP == 0:
            out.append([])
        else:
            out[-1].append((JSC_CTX, shared, ''))
        at = len(w) - len(tail)
        for ch in tail:
            t = JSC_AFTER[w[at - 1] if at else '']
            out[-1].append((t, ord(ch), '') if 'A' <= ch <= 'Z' else (t, ESC, format(ch.encode('latin-1')[0], '08b')))
            at += 1
        out[-1].append((JSC_AFTER[w[-1]], END, ''))
    return out


def tables(groups):
    """each table's code lengths. Two symbols are in every table whatever the words, so no code is empty"""
    n = [{END: 1, ESC: 1} for _ in range(JSC_CTX)] + [{0: 1, 1: 1}]
    for g in groups:
        for t, s, _ in g:
            n[t][s] = n[t].get(s, 0) + 1
    width = [huff_widths(x) for x in n]
    assert max(max(w.values()) for w in width) <= JSC_LMAX, 'a Huffman code over %d bits' % JSC_LMAX
    return width


def by_text(items):
    return sorted(items, key=lambda x: x[1].encode('latin-1'))


def pack(items):
    """the kept (index, word) pairs as js8_msg.c reads them: a dict of the arrays"""
    items = by_text(items)
    assert all(a[1] != b[1] for a, b in zip(items, items[1:])), 'a word twice'
    groups = coded(items)
    code = [canonical(w) for w in tables(groups)]
    blob, ck = bytearray(), []
    for g in groups:
        ck.append(len(blob))
        bits = ''.join(code[t][s] + more for t, s, more in g)
        bits += '0' * (-len(bits) % 8)
        blob += int(bits, 2).to_bytes(len(bits) // 8, 'big')
    lim, cum, sym = [], [], []
    for c in code:
        a, m = [0] * (JSC_LMAX + 1), [0] * (JSC_LMAX + 1)
        for n in range(1, JSC_LMAX + 1):
            a[n], m[n] = a[n - 1], m[n - 1]
            for b in c.values():
                if len(b) == n:
                    a[n] = (int(b, 2) + 1) << (JSC_LMAX - n)
                    m[n] += 1
        lim.append(a)
        cum.append(m)
        sym.append(list(c) + [0] * (JSC_SYMS - len(c)))
    hb = max(1, max(i for i, _ in items).bit_length() - 8)
    hi = ''.join(format(i >> 8, '0%db' % hb) for i, _ in items)
    hi += '0' * (-len(hi) % 8)
    seg = [next(k for k, v in enumerate(ck) if v >= s << 16) for s in range(1, (ck[-1] >> 16) + 1)]
    return dict(n=len(items), blob=bytes(blob) + PAD, ck=[v & 0xFFFF for v in ck], seg=seg, lo=bytes(i & 255 for i, _ in items),
                hi=int(hi, 2).to_bytes(len(hi) // 8, 'big') + PAD, hbits=hb, lim=lim, cum=cum, sym=sym, maxlen=max(len(w) for _, w in items))


TAB_BYTES = (JSC_CTX + 1) * (3 * (JSC_LMAX + 1) + JSC_SYMS) + 27   # js8_jsc_lim, _cum and _sym, and js8_jsc_ctx


def packed_size(p):
    """bytes of flash for the word list: every array in it, not js8_jsc_ok nor the grid fields"""
    return len(p['blob']) + 2 * len(p['ck']) + 4 * len(p['seg']) + len(p['lo']) + len(p['hi']) + TAB_BYTES


def size_of(items):
    """packed_size of (index, word) pairs, without packing them"""
    groups = coded(by_text(items))
    width = tables(groups)
    blob = sum((sum(width[t][s] + len(more) for t, s, more in g) + 7) // 8 for g in groups)
    last = blob - (sum(width[t][s] + len(more) for t, s, more in groups[-1]) + 7) // 8
    ib = max(9, max(i for i, _ in items).bit_length())
    return blob + 2 * len(groups) + 4 * (last >> 16) + len(items) + (len(items) * (ib - 8) + 7) // 8 + 2 * len(PAD) + TAB_BYTES


def read_keep(path):
    """the kept words' indices in JS8Call's list, from a file of steps (js8_pick.py --write)"""
    out, i = set(), -1
    for x in open(path, encoding='utf-8'):
        if not x.startswith('#'):
            for d in x.split():
                i += int(d)
                out.add(i)
    return out


PAD = bytes(3)   # after packed data: jsc_win() in js8_msg.c reads 4 bytes at a time


def main():
    src, out = sys.argv[1], sys.argv[2]
    keep = None
    if '--words' in sys.argv:
        keep = range(int(sys.argv[sys.argv.index('--words') + 1]))
    if '--keep' in sys.argv:
        keep = read_keep(sys.argv[sys.argv.index('--keep') + 1])
    js8 = open(src + '/JS8.cpp', encoding='utf-8').read()
    hpp = open(src + '/JS8.hpp', encoding='utf-8').read()
    var = open(src + '/varicode.cpp', encoding='utf-8').read()

    rows = re.findall(r'"([0-9a-f]{22})"', block(js8, 'std::array<std::string_view, Rows> Data'))
    assert len(rows) == 87, len(rows)
    mn = [tuple(map(int, t)) for t in re.findall(r'\{\s*(\d+),\s*(\d+),\s*(\d+)\}', block(js8, 'Mn =', '}};'))]
    assert len(mn) == 174, len(mn)
    nm = []
    for cnt, rest in re.findall(r'\{(\d+),\s*\{([^}]*)\}\}', block(js8, 'Nm =', '}};')):
        v = [int(x) for x in rest.split(',')]
        nm.append((int(cnt), v + [0] * (7 - len(v))))
    assert len(nm) == 87, len(nm)
    cos = [list(map(int, t.split(','))) for t in re.findall(r'std::array\{([0-9, ]+)\}', hpp)]
    assert len(cos) >= 6 and all(len(c) == 7 for c in cos[:6]), cos
    a64 = re.search(r'alphabet = ' + STR, js8).group(1)
    assert len(a64) == 64
    an = unesc(re.search(r'QString alphanumeric = \{' + STR, var).group(1))

    cmds = [(unesc(k), int(v)) for k, v in re.findall(r'\{\s*' + STR + r'\s*,\s*(-?\d+)\s*\}', block(var, 'directed_cmds = {'))]
    # a QMap: a repeated key keeps its last value, and a value's name is its first key in byte order
    cmds = sorted(dict(cmds).items(), key=lambda kv: kv[0].encode('latin-1'))

    def intset(name):
        return set(int(x) for x in re.search(name + r' = \{([^}]*)\}', var).group(1).split(','))
    auto, buf, snr = intset('autoreply_cmds'), intset('buffered_cmds'), intset('snr_cmds')
    huff = [(unesc(k), v) for k, v in re.findall(r'\{\s*' + STR + r'\s*,\s*"([01]+)"\s*\}', block(var, 'hufftable = {'))]
    assert all(len(k) == 1 for k, _ in huff), 'multi-character Huffman keys'
    bases = [(unesc(k), int(v)) for k, v in re.findall(r'\{\s*' + STR + r'\s*,\s*nbasecall\s*\+\s*(\d+)\s*\}', block(var, 'basecalls = {'))]
    cqs = [(int(k), unesc(v)) for k, v in re.findall(r'\{\s*(\d+)\s*,\s*' + STR + r'\s*\}', block(var, 'QMap<quint32, QString> cqs = {'))]
    hbs = [(int(k), unesc(v)) for k, v in re.findall(r'\{\s*(\d+)\s*,\s*' + STR + r'\s*\}', block(var, 'QMap<quint32, QString> hbs = {'))]

    jm = open(src + '/jsc_map.cpp', encoding='utf-8').read()
    ent = [(unesc(s), int(i)) for s, _, i in re.findall(STR + r'\s*(?:/\*.*?\*/)?\s*,\s*(\d+)\s*,\s*(\d+)\s*\}', jm[jm.index('map['):])]
    assert len(ent) == 262144, len(ent)  # the word index is the place in map[]; the third field isn't used
    ent = [s for s, _ in ent]
    for i, w in enumerate(ent):   # the rule, against every entry: a changed list stops the build
        assert grid_word(i) == (w if GRID.match(w) and w != 'RR73' else None), (i, w)
    items = [(i, ent[i]) for i in (range(len(ent)) if keep is None else sorted(keep)) if grid_word(i) is None]

    o = ['/* generated by tools/js8/gen_tables.py from firmware/third_party/js8call: do not edit or commit */',
         '#include "js8_tables.h"']
    o.append('JS8_BANK2 const uint8_t js8_gen[87][11] = {' + ','.join('{' + ','.join('0x%02x' % b for b in bytes.fromhex(r)) + '}' for r in rows) + '};')
    o.append('JS8_BANK2 const uint8_t js8_mn[174][3] = {' + ','.join('{%d,%d,%d}' % t for t in mn) + '};')
    o.append('JS8_BANK2 const uint8_t js8_nm_n[87] = {' + ','.join(str(c) for c, _ in nm) + '};')
    o.append('JS8_BANK2 const uint8_t js8_nm[87][7] = {' + ','.join('{' + ','.join(map(str, v)) + '}' for _, v in nm) + '};')
    o.append('JS8_BANK2 const uint8_t js8_costas[2][3][7] = {' + ','.join('{' + ','.join('{' + ','.join(map(str, c)) + '}' for c in cos[g * 3:g * 3 + 3]) + '}' for g in (0, 1)) + '};')
    o.append('const char js8_a64[] = %s;' % cstr(a64))
    o.append('const char js8_an[] = %s;' % cstr(an))
    o.append('JS8_BANK2 const struct js8_cmd js8_cmds[] = {' + ','.join('{%s,%d,%d}' % (cstr(k), v, (1 if v in auto else 0) | (2 if v in buf else 0) | (4 if v in snr else 0)) for k, v in cmds) + '};')
    o.append('const int js8_ncmds = %d;' % len(cmds))
    o.append('JS8_BANK2 const struct js8_huff js8_huff[] = {' + ','.join("{%s,0x%x,%d}" % (str(ord(k)), int(v, 2), len(v)) for k, v in huff) + '};')
    o.append('const int js8_nhuff = %d;' % len(huff))
    o.append('JS8_BANK2 const struct js8_basecall js8_basecalls[] = {' + ','.join('{%s,%d}' % (cstr(k), v) for k, v in bases) + '};')
    o.append('const int js8_nbasecalls = %d;' % len(bases))
    for name, tab in (('js8_cqs', cqs), ('js8_hbs', hbs)):
        t = dict(tab)
        o.append('const char *const %s[8] = {%s};' % (name, ','.join(cstr(t.get(i, '')) for i in range(8))))
    p = pack(items)

    def arr(name, ctype, v, extra=''):
        v = list(v)
        o.append('JS8_BANK2 const %s %s[%s] = {' % (ctype, name, extra) + ',\n'.join(','.join(map(str, v[k:k + 40])) for k in range(0, len(v), 40)) + '};')
    o.append('_Static_assert(JS8_JSC_STEP == %d && JS8_JSC_LMAX == %d && JS8_JSC_CTX == %d && JS8_JSC_SYMS == %d, "js8_tables.h differs from gen_tables.py");' % (JSC_STEP, JSC_LMAX, JSC_CTX, JSC_SYMS))
    o.append('_Static_assert(JS8_JSC_WMAX >= %d, "js8_jsc_blob: a word longer than JS8_JSC_WMAX");' % p['maxlen'])
    arr('js8_jsc_blob', 'uint8_t', p['blob'])
    arr('js8_jsc_ck', 'uint16_t', p['ck'])
    arr('js8_jsc_seg', 'uint32_t', p['seg'] or [0])
    for name, ctype in (('lim', 'uint16_t'), ('cum', 'uint8_t'), ('sym', 'uint8_t')):
        o.append('JS8_BANK2 const %s js8_jsc_%s[%d][%d] = {%s};' % (ctype, name, JSC_CTX + 1, len(p[name][0]), ',\n'.join('{' + ','.join(map(str, v)) + '}' for v in p[name])))
    arr('js8_jsc_ctx', 'uint8_t', [JSC_AFTER[chr(65 + k)] for k in range(26)] + [JSC_AFTER['']])
    arr('js8_jsc_lo', 'uint8_t', p['lo'])
    arr('js8_jsc_hi', 'uint8_t', p['hi'])
    for name, v in (('nseg', len(p['seg'])), ('hbits', p['hbits']), ('n', p['n']), ('maxlen', p['maxlen'])):
        o.append('const uint32_t js8_jsc_%s = %d;' % (name, v))
    # the characters JS8 has a code for: the list's one-character entries. A set that lost one would refuse a text the
    # Huffman code sends, so every one is kept
    one = {w.encode('latin-1')[0] for i, w in items if len(w) == 1}
    assert one == {w.encode('latin-1')[0] for w in ent if len(w) == 1} and all(ord(k) in one for k, _ in huff)
    arr('js8_jsc_ok', 'uint8_t', [sum(1 << b for b in range(8) if 8 * k + b in one) for k in range(32)])
    o.append('_Static_assert(JS8_GRID0 == %d && JS8_GRID_HOLE == %d && JS8_GRID_HOLES == %d, "js8_tables.h differs from gen_tables.py");' % (G0, GHOLE.start, len(GHOLE)))
    arr('js8_grid_f', 'uint32_t', [sum(1 << b for b in range(18) if chr(65 + a) + chr(65 + b) in GFIELDS) for a in range(18)])
    open(out, 'w', encoding='latin-1').write('\n'.join(o) + '\n')
    print('js8 tables: %d commands, %d Huffman codes, %d group calls, %d words (%d bytes packed) and %d grids by rule' % (len(cmds), len(huff), len(bases), p['n'], packed_size(p), G1 - G0 - len(GHOLE)))


if __name__ == '__main__':
    main()
