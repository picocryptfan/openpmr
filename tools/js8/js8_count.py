# SPDX-License-Identifier: GPL-3.0-or-later
"""Counts the words of JS8 messages for listen.py and keeps nothing that names anyone.

A message's frames (JS8_LIST) are read with JS8Call's whole word list, from the pinned submodule, and joined as
web/js8.js and the radio (js8_join_add in firmware/js8/js8_msg.c) join them. Each word is then sorted:
- stored as text only when it is one of JS8Call's own list words, or a plain word of FOLLOW (the list has no THE or
  IS: they go in pieces), and nothing below claims it;
- counted by its kind alone otherwise: callsign, grid, name, group, number, letter, spelled (three or more letters,
  digits or phonetic words in a row), mixed (letters with digits), not_in_list, cut (beside a lost frame), unread
  (the radio's "?" where the frames could not be read).
A name is known by its place: up to two words after a callsign, a greeting or NAME that aren't in FOLLOW. So some plain
words there are counted as names; none is stored by mistake.
A word pair is held in memory and stored once three stations have sent it, so one message can't be put together again."""
import json
import os
import re
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import gen_tables  # noqa: E402

SUBMODULE = os.path.join(HERE, '..', '..', 'firmware', 'third_party', 'js8call')
SLOT_MS = (15000, 10000, 6000, 30000)       # Normal, Fast, Turbo, Slow (firmware/js8/js8_modem.c)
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
# after one of these the next words may be somebody's name
GREET = frozenset('''NAME OP HI HIYA HELLO HEY HOWDY DEAR DR MR MRS MS SIR MORNING AFTERNOON EVENING NIGHT GM GA GE GN THANKS TNX
TKS THX TU TY CHEERS REGARDS BYE FB RR ROGER QSL COPY CPY CALLING DE FROM THIS HERE HERES 73 73S 88 WELCOME SORRY'''.split())
# never a name, wherever it stands
FOLLOW = frozenset('''A ABOUT ACK AFTER AGAIN AGN ALL ALSO AM AN AND ANT ANTENNA ANY ANYONE ARE AS AT BACK BAND BAD BE BEEN BEST
BETTER BTU BUT BY BYE CALL CALLING CAN CHECK CHEERS CHECKING CLEAR COLD COPIED COPY COULD CPY CQ CUL CU DAY DE DID DO DOES
DOING DOWN DR DX ENJOY EVENING FB FER FINE FIRST FOR FREQ FROM FT GA GB GE GETTING GL GM GN GO GOING GOOD GOT GREAT GRID GUD
HAD HAS HAVE HEAR HEARD HEARING HELLO HERE HI HIHI HOPE HOW HPE HR HW I IF IN INFO IS IT ITS JUST KNOW LATE LATER LIKE LOOKS
LOUD MANY ME MESSAGE MORE MORNING MSG MUCH MY NAME NEED NET NEW NICE NIGHT NIL NO NOT NOTHING NOW NW OF OFF OK OM ON ONE ONLY
OP OR OUT OVER PLEASE POWER PSE QRM QRN QRP QRT QRV QRX QRZ QSB QSL QSO QSY QTH R RAIN RCVD READ READING RECEIVED REPORT RIG
ROGER RPT RR RST RUNNING RX SEE SEND SENT SIG SIGNAL SK SNOW SNR SO SOLID SOME SORRY STATION STATUS STILL STRONG SUNNY TEMP
TEST TESTING THANK THANKS THAT THE THEN THERE THIS THX TIME TKS TNX TO TODAY TONIGHT TOO TRY TRYING TU TX TY UP UR US USING
VERTICAL VERY WAS WATTS WE WEAK WEATHER WELCOME WELL WHAT WHEN WHERE WILL WIND WIRE WITH WORKING WORKS WOULD WX YES YOU YOUR
YR 73'''.split())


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
        self.open, self.done, self.sub, self.slot, self.age = [None] * JOINS, [], -1, -1, 0

    def add(self, f):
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
                self.open[k] = {'sub': f['sub'], 'slot': f['slot'], 'hz': ln['hz'], 'parts': []}
            elif f['slot'] != (self.open[k]['last'] + 1) % (DAY_MS // SLOT_MS[f['sub']]):
                self.open[k]['parts'].append(CUT)
            o = self.open[k]
            o['last'], o['age'] = f['slot'], self.age
            o['parts'] = parts if parts[:1] == ['head'] else o['parts'] + parts
            if ln['bits'] & LAST:
                self.open[k] = None
                self.done = [o] + self.done[:KEEP_DONE - 1]

    def take(self, m):
        got = [o for o in self.done if (o['sub'], o['slot'], o['hz']) == (m['sub'], m['slot'], m['hz'])]
        self.done = [o for o in self.done if o not in got]
        return got[0]['parts'] if len(got) == 1 else None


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
        """(kind, text): text only for the kind 'word'"""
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
        if core in FOLLOW or core in self.words and re.fullmatch(r"[^\W\d_]+(?:['-][^\W\d_]+)*", core):
            return 'word', core
        return 'not_in_list', None

    def sort(self, toks, after_call):
        """[(kind, text, shown as "?")] of a message; after_call: a callsign stands before its first word"""
        out, names = [], 2 if after_call else 0
        for tok, q in toks:
            kind, text = ('unread', None) if tok is None else self.kind(tok)
            if names and (kind == 'word' and text not in FOLLOW and text not in HAM and text[0] != '@' or kind == 'not_in_list'):
                kind, text, names = 'name', None, names - 1
            elif kind in ('callsign', 'cut', 'unread', 'group') or tok and tok.upper().strip('.,!') in GREET:
                names = 2
            elif text not in ('IS', 'MY', 'THE', 'OM', 'A'):    # "NAME IS BOB"
                names = 0
            out.append((kind, text, q))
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
        self.sorter, self.joiner = Sorter(words), Joiner()
        self.d = {'words': {}, 'pairs': {}, 'by_hour': {}, 'days': {}}
        if os.path.exists(path):
            with open(path, encoding='utf-8') as f:
                self.d.update(json.load(f))
        self.held = {}                      # a pair not stored yet: its stations and its counts, in memory only
        self.total = {}                     # since the start, for the hourly line

    def note(self, key, day, what, n=1, under=None):
        """one count, in its hour, its day and this run's totals"""
        h = self.d['by_hour'].setdefault(key, {})
        if under:
            add(h.setdefault(under, {}), what, n)
            return
        add(h, what, n)
        add(self.d['days'].setdefault(day, {}), what, n)
        add(self.total, what, n)

    def frames(self, key, day, f):
        self.joiner.add(f)
        if f['lines']:
            self.note(key, day, 'frames', len(f['lines']))
        for ln in f['lines']:
            self.note(key, day, str(ln['snr']), under='heard_snr')

    def message(self, key, day, m):
        parts = self.joiner.take(m)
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
            toks = [(None if '?' in t else t, '?' in t) for t in m['text'].split()]
            if len(m['text']) >= TEXT_MAX:
                toks = toks[:-1]
            if toks:
                self.note(key, day, 'messages_by_the_radio_text')
        else:
            toks = tokens(pcs)
        to_group = m['to'].startswith('@')
        got = self.sorter.sort(toks, bool(m['to'] or m['from']) and not to_group)
        prev = None
        for kind, text, q in got:
            if kind == 'mark':
                continue
            self.note(key, day, 'words')
            if q:
                self.note(key, day, 'words_shown_as_?')
            if kind == 'word':
                w = self.d['words'].setdefault(text, {'n': 0, '?': 0, 'by': {}})
                w['n'] += 1
                w['?'] += q
                add(w['by'], key)
            else:
                self.note(key, day, kind, under='kinds')
            name = text or '<%s>' % kind
            if prev and not (prev[0] == '<' and name[0] == '<'):
                self.pair(prev + ' ' + name, key, m['from'])
            prev = name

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

    def save(self):
        tmp = self.path + '.new'
        with open(tmp, 'w', encoding='utf-8') as f:
            json.dump(self.d, f, sort_keys=True, indent=0, ensure_ascii=False)
            f.flush()
            os.fsync(f.fileno())
        os.replace(tmp, self.path)
