#!/usr/bin/env python3
"""Which words of JS8Call's list the radio keeps: ranks them, counts the "?" a kept set shows on made-up messages
(firmware/test/data/js8_ham_lines.txt and js8_corpus.txt), and the flash it takes in three packings. It reads the
frames JS8Call's full list sends (the *_full.txt beside each), so it compiles nothing.
Usage (from the repository root): js8_pick.py [--counts FILE] [--sizes 10800,12000,...] [--fit BYTES,BYTES,...]
                                            [--sets FILE,FILE] [--write FILE BYTES]
  --counts  words and weights, one pair a line, counted together with own_words.txt (COUNTED is their share);
            word_weights.txt beside this file if it's there, none if not
  --fit     also the most words of the ranking that fit in that many bytes of flash
  --sets    also other kept sets, in files as --write makes them
  --write   only writes those words' indices, as the radio's build reads them: radio_words.txt
The words are this project's own: own_words.txt, by subject with weights, and the forms made from them here. JS8Call's
own order fills what is left. Reports: docs/reports/js8-words-2.md, docs/reports/js8-words-step1.md."""
import os
import re
import sys
import zlib

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import gen_tables  # noqa: E402
import js8_words  # noqa: E402
from gen_tables import G0, G1, GHOLE, GRID, grid_index, grid_word  # noqa: E402, F401

ROOT = os.path.dirname(os.path.dirname(HERE))
JS8 = ROOT + '/firmware/third_party/js8call'
DATA = ROOT + '/firmware/test/data'
OWN = HERE + '/own_words.txt'
COUNTS = HERE + '/word_weights.txt'
FULL = 262144
S, C = 7, 9                    # JSC's stop and continue digits (js8_msg.c)
A64 = '0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz-+'

# ---- the list and JS8Call's encoder and decoder ----
def load():
    jm = open(JS8 + '/jsc_map.cpp', encoding='utf-8').read()
    w = [gen_tables.unesc(s) for s in re.findall(gen_tables.STR + r'\s*(?:/\*.*?\*/)?\s*,\s*\d+\s*,\s*\d+\s*\}', jm[jm.index('map['):])]
    assert len(w) == FULL, len(w)
    return w


def huffman():
    var = open(JS8 + '/varicode.cpp', encoding='utf-8').read()
    return {v: gen_tables.unesc(k) for k, v in re.findall(r'\{\s*' + gen_tables.STR + r'\s*,\s*"([01]+)"\s*\}', gen_tables.block(var, 'hufftable = {'))}


def cut(word, index, longest=26):
    """the indices JS8Call's encoder sends one word as: the longest entry each time"""
    out, p = [], 0
    while p < len(word):
        for n in range(min(longest, len(word) - p), 0, -1):
            i = index.get(word[p:p + n])
            if i is not None:
                break
        else:
            return None
        out.append(i)
        p += n
    return out


def frame_pieces(text, words, huff):
    """a Normal data frame's pieces, (index or -1, separator, text), from its 12 characters"""
    b = ''.join(format(A64.index(c), '06b') for c in text)
    assert b[0] == '1', 'not a data frame'
    jsc, b = b[1] == '1', b[2:b.rindex('0')]
    out, p = [], 0
    if not jsc:
        t = ''
        while p < len(b):
            for n in range(1, len(b) - p + 1):
                if b[p:p + n] in huff:
                    t += huff[b[p:p + n]]
                    p += n
                    break
            else:
                break
        return [(-1, 0, t)]
    base = [0]
    for k in range(7):
        base.append(base[-1] + S * C ** k)
    j = k = 0
    while p + 4 <= len(b):
        v = int(b[p:p + 4], 2)
        p += 4
        if v >= S:
            j, k = j * C + v - S, k + 1
            continue
        sep = p < len(b) and b[p] == '1'
        p += 1
        i = j * S + v + base[k]
        out.append((i, int(sep), words[i]))
        j = k = 0
    return out


CORPORA = ('js8_ham_lines', 'js8_corpus')


def corpus(words, name='js8_corpus'):
    lines = [x.rstrip('\n') for x in open('%s/%s.txt' % (DATA, name), encoding='latin-1') if x.strip()]
    huff = huffman()
    sent = []
    for x in open('%s/%s_full.txt' % (DATA, name), encoding='latin-1'):
        sent.append([p for f in x.rstrip('\n').split('\t')[2:] for p in frame_pieces(f.split(':', 1)[1], words, huff)])
    assert len(lines) == len(sent)
    return lines, sent


def lost_words(pcs, keep):
    """a sent line's words, each with its pieces the set doesn't hold"""
    out, cur, q = [], '', 0
    for i, sep, t in pcs:
        q += i >= 0 and i not in keep
        for c in t + (' ' if sep else ''):
            if c != ' ':
                cur += c
            elif cur:
                out.append((cur, q))
                cur, q = '', 0
    return out + ([(cur, q)] if cur else [])


ORDER = ['callsign', 'grid', 'number', 'mixed', 'abbreviation', 'name', 'word', 'unlisted']


def score(lines, sent, kind_of, keep):
    ql = qw = marks = n = 0
    bad, tot = {}, {}
    for ln, pcs in zip(lines, sent):
        got = lost_words(pcs, keep)
        own = ln.split()
        assert len(own) == len(got), (ln, got)
        marks += sum(q for _, q in got)
        ql += any(q for _, q in got)
        for k, (o, (_, q)) in enumerate(zip(own, got)):
            kd = kind_of(o, k)
            tot[kd] = tot.get(kd, 0) + 1
            n += 1
            if q:
                qw += 1
                bad[kd] = bad.get(kd, 0) + 1
    return ql, qw, n, marks, bad, tot


# ---- the flash a kept set takes ----
def code_bits(ch):
    return 5 if 'A' <= ch <= 'Z' else 13


def size_prefix(kept):
    """#352's packing: words in index order, 8 to a group from a byte's start, and a sorted array of their ranks"""
    pos, groups = 0, []
    for k in range(0, len(kept), 8):
        groups.append(pos)
        pos += (sum(sum(map(code_bits, w)) + 5 for w in kept[k:k + 8]) + 7) // 8
    return pos + 3 + 2 * len(groups) + 4 * (groups[-1] >> 16) + (len(kept) * (len(kept) - 1).bit_length() + 7) // 8 + 3


def size_sorted(items, step=16, huff=False):
    """words in byte order, step to a group; all but a group's first drop the letters shared with the word before (a
    4-bit count). Beside each word its own index in the full list, so any set of words can be kept and there's no index
    map: a received index is found by reading that array through. huff: as the radio has it, gen_tables.pack().
    items: (index, word)"""
    if huff:
        return gen_tables.size_of(items)
    items = gen_tables.by_text(items)
    parts = gen_tables.front(items, step)
    pos = groups = 0
    for k in range(0, len(parts), step):
        pos += (sum(4 * (shared is not None) + sum(map(code_bits, t)) + 5 for shared, t in parts[k:k + step]) + 7) // 8
        groups += 1
    ib = max(i for i, _ in items).bit_length()
    return pos + 3 + 2 * groups + 4 * (pos >> 16) + (len(items) * ib + 7) // 8 + 3


HEAD = """# The words of JS8Call's list the radio keeps, by their index there: each number is the step from the one before, the
# first from -1. Made by js8_pick.py --write; the build reads it with gen_tables.py --keep. The grids aren't here: they
# go by rule. Chosen by own_words.txt, written for this project, then by the order of JS8Call's own list
# (GPL-3.0-or-later, as these index numbers are).
"""


def write_keep(path, keep):
    steps = [b - a for a, b in zip([-1] + sorted(keep), sorted(keep))]
    with open(path, 'w', encoding='utf-8') as fh:
        fh.write(HEAD)
        for k in range(0, len(steps), 40):
            fh.write(' '.join(map(str, steps[k:k + 40])) + '\n')


def size_mapped(kept):
    """#352's packing of a set that isn't a run of indices: with the smallest index map worked out here, Elias-Fano's 2 +
    log2(range / words) bits a word, its search table not counted. kept: (index, word) in index order"""
    n = len(kept)
    return size_prefix([w for _, w in kept]) + (n * (2 + max(0, (kept[-1][0] // n).bit_length() - 1)) + 7) // 8


# ---- ranking ----
CALLS = ['K', 'N', 'W', 'KB', 'KC', 'KD', 'KE', 'KF', 'KG', 'KI', 'KJ', 'KK', 'KM', 'KN', 'KO', 'AA', 'AB', 'AC', 'AD', 'AE', 'AF', 'AI',
         'VE', 'VA', 'G', 'M', 'DL', 'F', 'I', 'EA', 'SP', 'OK', 'PA', 'ON', 'JA', 'VK', 'ZL', 'PY', 'LU']
# our words, callsigns, JS8Call's own order (1 / (place + 50)), which fills what is left
MIX = (0.68, 0.25, 0.07)
COUNTED = 0.5                  # of our words' share, what a file of counts takes


# ---- our own words: own_words.txt, and their forms by rule ----
VOWEL = 'AEIOU'
VES = {'KNIFE', 'SHELF', 'LEAF', 'LOAF', 'HALF', 'WOLF', 'CALF', 'LIFE', 'WIFE', 'THIEF', 'SCARF', 'HOOF'}
# a form's weight beside the word's: plural; -s, -ed, -ing, one who does; -er, -est, -ly; the other spelling
PLURAL, THIRD, PAST, GOING, DOER, MORE, MOST, LY, OTHER = 0.5, 0.35, 0.6, 0.6, 0.12, 0.2, 0.15, 0.2, 0.8


def syllables(w):
    return len(re.findall('[AEIOUY]+', w[:-1] if w.endswith('E') else w)) or 1


def doubles(w):
    """stop, stopped: one syllable that ends in one vowel and one consonant"""
    return syllables(w) == 1 and re.search('[^AEIOU][AEIOU][^AEIOUWXY]$', w) is not None


def with_s(w):
    if re.search('(S|X|Z|CH|SH)$', w):
        return [w + 'ES']
    if re.search('[^AEIOU]Y$', w):
        return [w[:-1] + 'IES']
    if re.search('[^AEIOU]O$', w):
        return [w + 'ES', w + 'S']
    return [w + 'S']


def with_e(w, end, how):
    """w with -ed, -er or -est; how: '*' doubles the last letter, '~' goes both ways, '' by doubles()"""
    if w.endswith('E'):
        return [w + end[1:]]
    if re.search('[^AEIOU]Y$', w):
        return [w[:-1] + 'I' + end]
    return ([w + w[-1] + end] if how or doubles(w) else []) + ([w + end] if how == '~' or not (how or doubles(w)) else [])


def with_ing(w, how):
    if w.endswith('IE'):
        return [w[:-2] + 'YING']
    if re.search('[^EOY]E$', w):
        return [w[:-1] + 'ING']
    return ([w + w[-1] + 'ING'] if how or doubles(w) else []) + ([w + 'ING'] if how == '~' or not (how or doubles(w)) else [])


def with_ly(w):
    if re.search('[^AEIOU]LE$', w):
        return [w[:-1] + 'Y']
    if w.endswith('IC'):
        return [w + 'ALLY']
    if w.endswith('LL'):
        return [w + 'Y']
    if re.search('[^AEIOU]Y$', w):
        return [w[:-1] + 'ILY']
    return [w + 'LY']


def forms(w, kind, how=''):
    """a word's usual forms, (form, its weight beside the word's)"""
    out = [(w, 1.0)]
    if kind == 'n':
        many = [w[:-3] + 'MEN'] if w.endswith('MAN') and w != 'HUMAN' else [re.sub('FE?$', 'VES', w)] if w in VES else with_s(w)
        out += [(x, PLURAL) for x in many]
    elif kind == 'v':
        out += [(x, THIRD) for x in with_s(w)] + [(x, PAST) for x in with_e(w, 'ED', how)]
        out += [(x, GOING) for x in with_ing(w, how)] + [(x, DOER) for x in with_e(w, 'ER', how)]
    elif kind == 'a':
        if syllables(w) <= 2:
            out += [(x, MORE) for x in with_e(w, 'ER', how)] + [(x, MOST) for x in with_e(w, 'EST', how)]
        out += [(x, LY) for x in with_ly(w)]
    for x, v in list(out):
        y = re.sub('OUR(S|ED|ING|ER|ERS|FUL|ITE|ITES|HOOD|HOODS|)$', r'OR\1', x) if len(w) > 4 and w[-3:] == 'OUR' and w not in ('FOUR', 'HOUR', 'YOUR', 'FLOUR', 'DEVOUR', 'DETOUR') else x
        y = re.sub('([IY])Z(E|ES|ED|ER|ING)$', r'\1S\2', y) if kind == 'v' and len(w) > 5 and re.search('[IY]ZE$', w) else y
        if y != x:
            out.append((y, OTHER * v))
    return out


def own_words(have, path=OWN):
    """own_words.txt as {word: weight}: each word at its highest, and of the forms only those JS8Call's list has"""
    out, weight, kind = {}, 0.0, 'w'
    for x in open(path, encoding='utf-8'):
        x = x.strip()
        m = re.match(r'\[(.*) ([0-9.]+) ([wnva])\]$', x)
        if m:
            weight, kind = float(m.group(2)), m.group(3)
        elif x and x[0] != '#':
            assert weight and x[0] != '[', x
            for w in x.upper().split():
                how = w[-1] if w[-1] in '*~' else ''
                for f, v in forms(w.rstrip('*~'), kind, how):
                    if v == 1.0 or f in have:
                        out[f] = max(out.get(f, 0.0), v * weight)
    return out


US_X = 0.55                    # the share of callsigns that aren't the US's, which gives none with X after the digit


def call_words():
    """a callsign for every three letters after the digit; nobody gives a Q code's"""
    az = 'ABCDEFGHIJKLMNOPQRSTUVWXYZ'
    return [(CALLS[k % len(CALLS)] + str(k * 7 % 10) + s, US_X if s[0] == 'X' else 1.0) for k, s in enumerate(a + b + c for a in az for b in az for c in az)
            if s[0] != 'Q' and s != 'SOS']


def read_pairs(path):
    """a word and its weight a line; what follows on the line, and a line without both, is ignored"""
    out = []
    for x in open(path, encoding='latin-1'):
        f = x.split()
        if len(f) >= 2:
            out.append((f[0].upper(), float(f[1])))
    return out


def cuts(pairs, index):
    """(word, weight) pairs as (the indices JS8Call sends the word as, its share of them all)"""
    tot = sum(v for _, v in pairs)
    return [(frozenset(cut(w, index) or ()), v / tot) for w, v in pairs]


def weigh(groups):
    """each index's weight, the share of all words that need it, over (share, cuts)"""
    w = {}
    for share, cs in groups:
        for c, v in cs:
            for i in c:
                w[i] = w.get(i, 0.0) + share * v
    return w


def own_order(plain):
    v = [1 / (k + 50) for k in range(len(plain))]
    tot = sum(v)
    return [(frozenset([i]), x / tot) for i, x in zip(plain, v)]


def lost_share(cs, keep):
    return sum(v for c, v in cs if not c <= keep)


def digits(i):
    """the bits index i goes on the air as (js8_msg.c, jsc_word): 5, and 4 for each digit before"""
    n, x = 5, i // S
    while x:
        x = (x - 1) // C
        n += 4
    return n


def send_bits(lines, index, keep):
    """bits the corpus's words take when the sender holds only this set"""
    own = {w: i for w, i in index.items() if i in keep}
    return sum(digits(i) for ln in lines for w in ln.upper().split() for i in cut(w, own))


def fit(order, words, room, huff):
    """the most entries of a ranking the sorted packing holds in room bytes"""
    lo, hi = 1000, len(order)
    while hi - lo > 20:
        mid = (lo + hi) // 2
        if size_sorted([(i, words[i]) for i in order[:mid]], huff=huff) <= room:
            lo = mid
        else:
            hi = mid
    return lo // 100 * 100


def always(words):
    """kept whatever the ranking: the first 256 (letters, digits, signs, JS8's own words), and every entry of today's
    10,800 that isn't plain letters, the 32 accented characters among the grids too, so no text the radio can send today
    is refused"""
    return [i for i, w in enumerate(words) if i < 256 or (i < G0 or i in GHOLE) and not re.match(r'^[A-Z]+$', w)]


def ranked(words, weight):
    """indices, best first: weight for each bit it takes, 18 of index and about 5 and 1.5 a letter packed"""
    al = always(words)
    s = set(al)
    rest = [i for i in weight if i not in s and grid_word(i) is None]
    rest.sort(key=lambda i: (-weight[i] / (23 + 1.5 * len(words[i])), i))
    return al + rest


def ranking(words, index, mine, counted, calls):
    """every index that carries weight, best first: our words, a file of counts beside them if there is one, callsigns,
    and JS8Call's own order"""
    plain = [i for i in range(FULL) if grid_word(i) is None]
    c = COUNTED if counted else 0.0
    groups = [(MIX[0] * (1 - c), cuts(list(mine.items()), index)), (MIX[1], calls), (MIX[2], own_order(plain))]
    if counted:
        groups.append((MIX[0] * c, cuts(counted, index)))
    return ranked(words, weigh(groups))


def pct(a, b):
    return '%.1f%%' % (100.0 * a / b) if b else '-'


def main():
    def arg(name):
        return sys.argv[sys.argv.index(name) + 1] if name in sys.argv else None
    words = load()
    index = {w: i for i, w in enumerate(words)}
    sizes = [int(x) for x in (arg('--sizes') or '10800,12000,15000,20000,30000,40000').split(',')]
    counts = arg('--counts') or (COUNTS if os.path.exists(COUNTS) else None)
    texts = [(name,) + corpus(words, name) for name in CORPORA]
    texts = [(name, lines, sent, js8_words.kinds(lines, index)) for name, lines, sent in texts]
    grids = {i for i in range(G0, G1) if grid_word(i)}
    bad = [i for i, w in enumerate(words) if GRID.match(w) and w != 'RR73' and (grid_word(i) != w or grid_index(w) != i)]
    print('grids: %d in the list, %d by the rule, %d wrong, and RR73 at %d' % (sum(1 for w in words if GRID.match(w)), len(grids), len(bad), index['RR73']))
    mine = own_words(index)
    print('own words: %d with their forms, %d of them whole in the list; counts: %s' % (len(mine), sum(w in index for w in mine), counts or 'none'))
    calls = cuts(call_words(), index)
    plain = [i for i in range(FULL) if grid_word(i) is None]
    rows = [('list order', n, set(range(n)), False) for n in sizes]
    rows += [('list order + grid rule', n, set(plain[:n]) | grids, False) for n in sizes]
    rk = ranking(words, index, mine, read_pairs(counts) if counts else [], calls)
    print('ranked: %d entries carry weight' % len(rk))
    if arg('--write'):
        n = fit(rk, words, int(sys.argv[sys.argv.index('--write') + 2]), True)
        write_keep(arg('--write'), rk[:n])
        print('%d words written' % n)
        return
    more = []
    for room in (int(x) for x in (arg('--fit') or '').split(',') if x):
        more += [(room, h, fit(rk, words, room, h)) for h in (False, True)]
    for room, h, n in more:
        print('fits in %d bytes, %s: %d words' % (room, 'Huffman' if h else '5-bit', n))
    rows += [('ranked + grid rule', n, set(rk[:n]) | grids, True) for n in sorted(set(sizes + [m[2] for m in more]))]
    for f in (arg('--sets') or '').split(','):
        if f:
            keep = gen_tables.read_keep(f)
            rows.append((os.path.basename(f) + ' + grid rule', len(keep), keep | grids, True))
    rows.append(('all', FULL, set(range(FULL)), True))
    print('| set | words | #352 packing (ranked: and a map) | sorted | sorted, Huffman | all grids ? | calls |')
    every = cuts([(a + b + '%02d' % n, 1) for a in 'ABCDEFGHIJKLMNOPQR' for b in 'ABCDEFGHIJKLMNOPQR' for n in range(100)], index)
    for name, n, keep, any_set in rows:
        held = sorted(keep if name == 'list order' else keep - grids)
        it = [(i, words[i]) for i in held]
        # in list order the index is a place in a few runs, so a rank does; the sorted packing then takes ranks too
        ranks = it if any_set else [(k, w) for k, (_, w) in enumerate(it)]
        print('| %s | %d | %s | %d | %d | %s | %s |' % (
            name, n, size_mapped(it) if any_set else size_prefix([w for _, w in it]), size_sorted(ranks), size_sorted(ranks, huff=True),
            pct(lost_share(every, keep), 1), pct(lost_share(calls, keep), 1)), flush=True)
    for title, lines, sent, kind_of in texts:
        print('\n%s: %d lines\n| set | words | lines ? | words ? | marks | most in a line | %s | send bits |' % (title, len(lines), ' | '.join(ORDER)))
        for name, n, keep, _ in rows:
            ql, qw, nw, marks, b, t = score(lines, sent, kind_of, keep)
            most = max(sum(q for _, q in lost_words(p, keep)) for p in sent)
            print('| %s | %d | %d, %s | %d of %d, %s | %d | %d | %s | %d |' % (
                name, n, ql, pct(ql, len(lines)), qw, nw, pct(qw, nw), marks, most,
                ' | '.join(pct(b.get(k, 0), t.get(k, 0)) for k in ORDER), send_bits(lines, index, keep)), flush=True)
    text = [w for i, w in enumerate(words) if i not in grids]
    raw = '\n'.join(text).encode('latin-1')
    z = zlib.compressobj(9, zlib.DEFLATED, 31)
    print('app: every word but the grids, one a line in list order: %d bytes, gzip %d' % (len(raw), len(z.compress(raw) + z.flush())))
    print('stick: %d records of 32 bytes, %d bytes; as text and 3-byte offsets, %d bytes; %d words of 4 letters' % (
        FULL, 32 * FULL, sum(map(len, words)) + 3 * FULL, sum(len(w) == 4 for w in text)))


if __name__ == '__main__':
    main()
