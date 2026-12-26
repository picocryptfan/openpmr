# SPDX-License-Identifier: GPL-3.0-or-later
"""Counts the words of JS8 messages for listen.py.

A message's frames (JS8_LIST) are read with JS8Call's whole word list, from the pinned submodule, and joined as
web/js8.js and the radio (js8_join_add in firmware/js8/js8_msg.c) join them. Each word is then sorted:
- 'words': one of JS8Call's own list words, or a plain word of PLAIN (the list has no THE or IS: they go in pieces);
- 'other_words': letters only or not, but on neither list;
- counted by its kind alone otherwise: callsign, grid, group, number, letter, spelled (three or more letters, digits or
  phonetic words in a row), mixed (letters with digits), cut (beside a lost frame), unread (a "?" in the radio's text
  where the frames could not be read: a word it doesn't hold or a real question mark, so not in words_shown_as_?).

A word's record: n times heard, "?" of those shown so by the radio, by band and hour, and 'stations', the stations that
sent it, each once a day (only where the message names its sender). A message the same station sent again that day, or
one relayed (its text has *DE* and the first sender), adds to 'repeat' or 'relay' instead and to nothing else.
A word pair is stored once three stations have sent it, which keeps the file small.
Counts are for one release of the radio, as its word list decides the "?": another release starts a new file."""
import hashlib
import json
import os
import re
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import gen_tables  # noqa: E402

SUBMODULE = os.path.join(HERE, '..', '..', 'firmware', 'third_party', 'js8call')
SLOT_MS = (15000, 10000, 6000, 30000)       # Normal, Fast, Turbo, Slow (firmware/js8/js8_modem.c)
SPEEDS = 'normal', 'fast', 'turbo', 'slow'
DAY_MS = 86400000
A64 = '0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz-+'
FIRST, LAST, DATA = 1, 2, 4                 # a frame's flag bits
HEARTBEAT, CQ, LOST = 1, 2, 4               # JS8_MSG flags
FRAME_CHARS, CODE_S, CODE_C, JOINS, NEAR_HZ, KEEP_DONE, WORDS = 12, 7, 9, 8, 10, 32, 262144
TEXT_MAX, NO_CMD = 159, 255
CMD_SNR = (25, 29)                          # SNR and HEARTBEAT SNR: the report's value is the message's number
PAIR_STATIONS = 3
CUT = '...'

CALL = re.compile(r'(?:[A-Z0-9]{1,4}/)?(?:[A-Z]{1,2}|[0-9][A-Z]{1,2}|[A-Z][0-9])[0-9]{1,4}[A-Z]{1,4}(?:/[A-Z0-9]{1,4})*')
GRID = re.compile(r'[A-R]{2}[0-9]{2}(?:[A-X]{2}(?:[0-9]{2})?)?')
NUMBER = re.compile(r'[-+]?[0-9][0-9.,:/-]*')
UNITS = re.compile(r'[0-9]{1,4}(?:M|CM|KM|FT|W|MW|KW|V|MV|A|MA|AH|MAH|C|F|HZ|KHZ|MHZ|GHZ|DB|DBM|Z|PM|AM)')
HAM = frozenset('RR73 73S 88S 5NN JS8 JS8CALL FT8 FT4 PSK31 PSK63'.split())
PHONETIC = frozenset('''ALPHA ALFA BRAVO CHARLIE DELTA ECHO FOXTROT GOLF HOTEL INDIA JULIET JULIETT KILO LIMA MIKE NOVEMBER
OSCAR PAPA QUEBEC ROMEO SIERRA TANGO UNIFORM VICTOR WHISKEY WHISKY XRAY X-RAY YANKEE ZULU
ZERO ONE TWO THREE FOUR FIVE SIX SEVEN EIGHT NINE NINER'''.split())
# plain words that aren't on JS8Call's list
PLAIN = frozenset('AN AS AT CU FT GO HAS HI HW IF IN IS IT ITS NET NO OK ON RPT RST SEE SO THE TO TOO TY US WE'.split())
RELAYED = '*DE*'                            # JS8Call puts this and the first sender after a message it relays


def load(js8=SUBMODULE):
    """JS8Call's words by number, its letter codes, and its commands' names by number."""
    try:
        jm = open(js8 + '/jsc_map.cpp', encoding='utf-8').read()
        var = open(js8 + '/varicode.cpp', encoding='utf-8').read()
    except FileNotFoundError:
        raise SystemExit('no JS8Call source: git submodule update --init firmware/third_party/js8call')
    words = [gen_tables.unesc(s) for s in re.findall(gen_tables.STR + r'\s*(?:/\*.*?\*/)?\s*,\s*\d+\s*,\s*\d+\s*\}', jm[jm.index('map['):])]
    assert len(words) == WORDS, len(words)
    huff = {b: gen_tables.unesc(k) for k, b in re.findall(r'\{\s*' + gen_tables.STR + r'\s*,\s*"([01]+)"\s*\}', gen_tables.block(var, 'hufftable = {'))}
    cmds = {}
    for k, v in re.findall(r'\{\s*' + gen_tables.STR + r'\s*,\s*(\d+)\s*\}', re.sub(r'(?m)^\s*//.*$', '', gen_tables.block(var, 'directed_cmds = {'))):
        cmds.setdefault(int(v), gen_tables.unesc(k).strip() or 'free text')
    return words, huff, cmds


# --- the frames, as web/js8.js reads them -------------------------------------------------------------------------
def codes(b):
    """word codes to [(the word's number, a space follows)], None when they can't be right (js8_jsc_decode)"""
    out, p, j, k, base, m = [], 0, 0, 0, 0, CODE_S
    while p + 4 <= len(b):
        v = int(b[p:p + 4], 2)
        p += 4
        if v >= CODE_S:
            j, base, m, k = j * CODE_C + v - CODE_S, base + m, m * CODE_C, k + 1
            if k > 7:
                return None
            continue
        i = j * CODE_S + v + base
        if i >= WORDS:
            return None
        out.append((i, b[p:p + 1] == '1'))
        p, j, k, base, m = p + 1, 0, 0, 0, CODE_S
    return out


def frame_parts(text, bits):
    """What a frame adds to its message: word codes, ('huff', bits), 'head' for a heartbeat's, nothing for one of
    callsigns; None when it can't be read (the radio joins no such frame)."""
    at = [A64.find(c) for c in text]
    if len(at) != FRAME_CHARS or -1 in at:
        return None
    b = ''.join(format(v, '06b') for v in at)
    end = b.rfind('0')
    if bits & DATA:
        return codes(b[:max(0, end)])
    if b[0] == '1':
        return codes(b[2:max(2, end)]) if b[1] == '1' else [('huff', b[2:max(2, end)])]
    return ['head'] if b.startswith('000') else []


class Joiner:
    """The frames of each JS8_LIST joined by offset and slot as the radio joins them, so take(JS8_MSG) finds its own."""

    def __init__(self):
        self.clear()

    def clear(self):
        self.open, self.done, self.sub, self.slot, self.age, self.got = [None] * JOINS, [], -1, -1, 0, []

    def add(self, f, at=0):
        if f['sub'] != self.sub:
            self.open, self.sub = [None] * JOINS, f['sub']
        if f['slot'] != self.slot:
            self.slot, self.age = f['slot'], self.age + 1
        for ln in f['lines']:
            parts = frame_parts(ln['text'], ln['bits'])
            if parts is None:
                continue
            k = next((i for i in reversed(range(JOINS)) if self.open[i] and abs(self.open[i]['hz'] - ln['hz']) <= NEAR_HZ), -1)
            if ln['bits'] & FIRST or k < 0:
                if k < 0:
                    k = self.open.index(None) if None in self.open else min(range(JOINS), key=lambda i: self.open[i]['age'])
                self.open[k] = {'sub': f['sub'], 'slot': f['slot'], 'hz': ln['hz'], 'parts': [], 'frames': []}
            elif f['slot'] != (self.open[k]['last'] + 1) % (DAY_MS // SLOT_MS[f['sub']]):
                self.open[k]['parts'].append(CUT)
            o = self.open[k]
            o['last'], o['age'], o['at'] = f['slot'], self.age, at
            o['frames'].append([f['slot'], ln['hz'], ln['snr'], ln['bits'], ln['text']])
            o['parts'] = parts if parts[:1] == ['head'] else o['parts'] + parts
            if ln['bits'] & LAST:
                self.open[k] = None
                self.done = [o] + self.done[:KEEP_DONE - 1]

    def busy(self, at, slots):
        """a message is still coming: its last frame no more than so many slots ago"""
        return any(o and at - o['at'] < slots * SLOT_MS[o['sub']] / 1000 for o in self.open)

    def take(self, m):
        """its parts, None unless one message fits; self.got: what was found for it"""
        got = self.got = [o for o in self.done if (o['sub'], o['slot'], o['hz']) == (m['sub'], m['slot'], m['hz'])]
        self.done = [o for o in self.done if o not in got]
        return got[0]['parts'] if len(got) == 1 else None


class Joiners:
    """A Joiner for each speed, as a radio that hears them all at once sends each speed's slots as lists of their own"""

    def __init__(self):
        self.clear()

    def clear(self):
        self.of, self.got = [Joiner() for _ in SPEEDS], []

    def add(self, f, at=0):
        self.of[f['sub']].add(f, at)

    def busy(self, at, slots):
        return any(j.busy(at, slots) for j in self.of)

    def take(self, m):
        j = self.of[m['sub']]
        parts, self.got = j.take(m), j.got
        return parts


def letters(b, huff):
    out, at = '', 0
    for p in range(1, len(b) + 1):
        c = huff.get(b[at:p])
        if c is not None:
            out, at = out + c, p
    return out


def pieces(parts, m, words, huff):
    """[(text, the radio shows it as "?")], when the parts are what the radio's text says with "?" for the words it
    doesn't hold; None when they aren't, and the radio's text stands (whole() in web/js8.js). The space after a last
    word may be missing in the radio's text."""
    return match(parts, m, m['text'], words, huff) or match(parts, m, m['text'] + ' ', words, huff)


def match(parts, m, heard, words, huff):
    cut, texts = len(heard) >= TEXT_MAX, []
    at = {0: None}                          # each place reached in the radio's text: (the place before, shown "?")
    trail = [at]
    for x in parts:
        if x == CUT:
            if not m['flags'] & LOST:
                return None                 # the radio lost no frame: this program did
            t, forms = CUT, [(CUT, False)]
        elif x == 'head':
            return None                     # heartbeats and CQs hold no words to count
        elif x[0] == 'huff':
            t = letters(x[1], huff)
            forms = [(t, False)]
        else:
            sep = ' ' if x[1] else ''
            t = words[x[0]] + sep
            forms = [(t, False), ('?' + sep, True)]
        nxt = {}
        for p in at:
            for form, q in forms:
                form = re.sub('[\x80-\xff]', '�', form)
                if heard.startswith(form, p):
                    nxt.setdefault(p + len(form), (p, q))
                elif cut and p + len(form) > len(heard) and form.startswith(heard[p:]):
                    nxt.setdefault(len(heard), (p, q))
        if not nxt:
            return None
        texts.append(t)
        trail.append(nxt)
        at = nxt
    if len(heard) not in at:
        return None
    p, shown = len(heard), []
    for step in reversed(trail[1:]):
        p, q = step[p]
        shown.append(q)
    return list(zip(texts, reversed(shown)))


def tokens(pcs):
    """[(word, any of it shown as "?")] from pieces()"""
    out, cur, q = [], '', False
    for text, shown in pcs:
        for i, c in enumerate(text):
            if c.isspace():
                if cur:
                    out.append((cur, q))
                cur, q = '', False
            else:
                cur, q = cur + c, q or shown
    return out + ([(cur, q)] if cur else [])


# --- sorting and counting -----------------------------------------------------------------------------------------
class Sorter:
    def __init__(self, words):
        self.words = frozenset(w.upper() for w in words)

    def kind(self, tok):
        """(kind, text): text only for the kinds 'word' and 'not_in_list'"""
        t = tok.upper()
        if CUT in t:
            return 'cut', None
        if t.startswith('@'):
            return ('word', t) if t in ('@ALLCALL', '@HB') else ('group', None)
        core = t.strip('.,;:!?()[]{}<>"\'*=+-/_#&~|')
        if not core:
            return 'mark', None
        if core in HAM or UNITS.fullmatch(core) and core in self.words:
            return 'word', core
        if NUMBER.fullmatch(core):
            return 'number', None
        if GRID.fullmatch(core):
            return 'grid', None
        parts = re.split(r'[^A-Z0-9/]+', core)
        if any(CALL.fullmatch(x) or CALL.fullmatch(y) for x in parts for y in x.split('/')):
            return 'callsign', None
        if any(c.isdigit() for c in core):
            return 'mixed', None
        if len(core) == 1:
            return ('word', core) if core in 'AI' else ('letter', None)
        # one of JS8Call's own words, and nothing but its letters: an address, a file or a call run together isn't
        if core in PLAIN or core in self.words and re.fullmatch(r"[^\W\d_]+(?:['-][^\W\d_]+)*", core):
            return 'word', core
        return 'not_in_list', core

    def sort(self, toks):
        """[(kind, text, shown as "?")] of a message"""
        out = [(*(('unread', None) if tok is None else self.kind(tok)), q) for tok, q in toks]
        run = []
        for i, (kind, text, q) in enumerate(out + [('end', None, False)]):
            if kind in ('letter', 'number') or text in PHONETIC or i < len(toks) and (toks[i][0] or '').upper().strip('.,') in PHONETIC:
                run.append(i)
                continue
            if len(run) >= 3:
                for r in run:
                    out[r] = ('spelled', None, out[r][2])
            run = []
        return out


def add(d, key, n=1):
    d[key] = d.get(key, 0) + n


class Counts:
    """What is kept, all of it in counts.json: by "band hour", such as "40m 03" (UTC), never by message or date."""

    def __init__(self, path, words, huff, cmds):
        self.path, self.words, self.huff, self.cmds = path, words, huff, cmds
        self.sorter, self.joiner = Sorter(words), Joiners()
        self.clear()
        if os.path.exists(path):
            with open(path, encoding='utf-8') as f:
                self.d.update(json.load(f))
            t = self.d['today']
            self.day, self.heard, self.seen = t['day'], {w: set(v) for w, v in t['heard'].items()}, set(t['seen'])
        self.total = {}                     # since the start, for the hourly line
        self.last = [], None                # the last message's frames, and its whole text when they gave it

    def clear(self):
        self.d = {'release': None, 'words': {}, 'other_words': {}, 'pairs': {}, 'by_hour': {}, 'days': {},
                  'today': {'day': '', 'heard': {}, 'seen': []}}
        self.held = {}                      # a pair not stored yet: its stations and its counts, in memory only
        self.day, self.heard, self.seen = '', {}, set()     # today's stations of each word, and its messages, as hashes

    def radio(self, release):
        """the radio's release; the name the counts of another one were put away under, else None"""
        old, away = self.d['release'], None
        if old not in (None, release):
            stem = '%s-%s' % (os.path.splitext(self.path)[0], re.sub(r'[^\w.+-]', '_', old))
            away = next(p for n in range(1, 10000) for p in [stem + ('' if n == 1 else '-%d' % n) + '.json'] if not os.path.exists(p))
            self.save(away)
            self.clear()
        self.d['release'] = release
        return away

    def note(self, key, day, what, n=1, under=None):
        """one count, in its hour, its day and this run's totals"""
        h = self.d['by_hour'].setdefault(key, {})
        if under:
            add(h.setdefault(under, {}), what, n)
            return
        add(h, what, n)
        add(self.d['days'].setdefault(day, {}), what, n)
        add(self.total, what, n)

    def frames(self, key, day, f, at=0):
        self.joiner.add(f, at)
        if f['lines']:
            self.note(key, day, 'frames', len(f['lines']))
            self.note(key, day, SPEEDS[f['sub']], len(f['lines']), under='heard_speed')
        for ln in f['lines']:
            self.note(key, day, str(ln['snr']), under='heard_snr')

    def message(self, key, day, m):
        parts = self.joiner.take(m)
        self.last = [x for o in self.joiner.got for x in o['frames']], None
        self.note(key, day, 'messages')
        if m['flags'] & (HEARTBEAT | CQ):
            self.note(key, day, 'cq' if m['flags'] & CQ else 'heartbeats')
            return
        if m['flags'] & LOST:
            self.note(key, day, 'messages_with_a_lost_frame')
        if m['cmd'] != NO_CMD:
            self.note(key, day, self.cmds.get(m['cmd'], 'command %d' % m['cmd']), under='commands')
            if m['cmd'] in CMD_SNR:
                self.note(key, day, str(m['num']), under='reports')
        pcs = pieces(parts, m, self.words, self.huff) if parts else None
        if pcs is None:                     # the radio's own text: a "?" there may be a word or a question mark
            text = m['text']
            toks = [(None if '?' in t else t, False) for t in text.split()]
            if len(text) >= TEXT_MAX:
                toks = toks[:-1]
            if toks:
                self.note(key, day, 'messages_by_the_radio_text')
        else:
            text, toks = ''.join(t for t, _ in pcs), tokens(pcs)
            self.last = self.last[0], text
        again = self.again(day, m, text, len(toks))
        if again:
            self.note(key, day, again + 's')
        prev = None
        for kind, text, q in self.sorter.sort(toks):
            if kind == 'mark':
                continue
            table = {'word': self.d['words'], 'not_in_list': self.d['other_words']}.get(kind)
            w = None if table is None else table.setdefault(text, {'n': 0, '?': 0, 'by': {}, 'stations': 0, 'repeat': 0, 'relay': 0})
            if again:
                self.note(key, day, 'words_in_%ss' % again)
                if w:
                    w[again] += 1
                continue
            self.note(key, day, 'words')
            if q:
                self.note(key, day, 'words_shown_as_?')
            if w:
                w['n'] += 1
                w['?'] += q
                add(w['by'], key)
                who = self.heard.setdefault(text, set())
                if m['from'] and m['from'] not in who:
                    who.add(m['from'])
                    w['stations'] += 1
            if kind != 'word':
                self.note(key, day, kind, under='kinds')
            name = text if kind == 'word' else '<%s>' % kind
            if prev and not (prev[0] == '<' and name[0] == '<'):
                self.pair(prev + ' ' + name, key, m['from'])
            prev = name

    def again(self, day, m, text, n):
        """'relay' for a message passed on by another station, 'repeat' for one its station sent already today, else ''"""
        if day != self.day:
            self.day, self.heard, self.seen = day, {}, set()
        if RELAYED in text.upper().split():
            return 'relay'
        if not n or not m['from'] and n < 3:        # two stations may both say TNX 73
            return ''
        one = hashlib.blake2b('|'.join((m['from'], m['to'], str(m['cmd']), ' '.join(text.upper().split()))).encode(), digest_size=8).hexdigest()
        if one in self.seen:
            return 'repeat'
        self.seen.add(one)
        return ''

    def pair(self, p, key, station):
        if p in self.d['pairs']:
            add(self.d['pairs'][p], key)
            return
        who, by = self.held.setdefault(p, (set(), {}))
        who.add(station)
        add(by, key)
        if len(who - {''}) >= PAIR_STATIONS:
            self.d['pairs'][p] = by
            del self.held[p]

    def save(self, path=None):
        self.d['today'] = {'day': self.day, 'heard': {w: sorted(v) for w, v in self.heard.items()}, 'seen': sorted(self.seen)}
        path = path or self.path
        tmp = path + '.new'
        with open(tmp, 'w', encoding='utf-8') as f:
            json.dump(self.d, f, sort_keys=True, indent=0, ensure_ascii=False)
            f.flush()
            os.fsync(f.fileno())
        os.replace(tmp, path)
