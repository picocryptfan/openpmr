#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Checks the world's channel lists and builds the three files made from them.

Usage: python3 -I tools/worldchan/gen.py [OUT]   (OUT: a folder to write all three into; default: their own places)
Inputs, edited by hand: lists.tsv (one line a list, in the order shown), channels.tsv (one line a channel) and
sources.tsv (the pages read). before.tsv is only for the test: the 77 lists by country these were merged from. Outputs: firmware/worldchan/wc_table.c, web/world-channels.js, docs/world-channels.md.
`make check` makes them again and fails when one differs.

To leave a list out, put # in front of its line in lists.tsv: its channels stay in channels.tsv, unused. To leave it out
of one area, take that area out of its line.
lists.tsv: areas are the parts of the world that use the list (AREAS below), 'all' for everywhere; regions are the
radio's Region values it is a plan of (1, 2, 3, CA, US), '-' for everywhere; flag is one of FLAGS or empty; grids are the
rasters its channels must sit on, each first/step/lowest/highest in Hz, empty for none.
channels.tsv: number is the plan's own, or 1, 2, 3 where it has none; place says which part of the list's places has the
channel ('Canada only'), empty for all of them; second_hz is the other frequency of a channel that has two, empty for one; mode FM is a 25 kHz channel
and NFM a 12.5 kHz one; tone in Hz or '-'; data yes: nothing to hear by ear; sure no: one source, not a regulator's."""
import csv, os, re, sys

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(os.path.dirname(HERE))
CATEGORIES = ['CB radio', 'Walkie-talkies', 'Marine', 'Weather and time', 'Ham radio', 'Aviation']
AREAS = [('na', 'North America'), ('all', 'Everywhere'), ('eu', 'Europe'), ('as', 'Asia'), ('oc', 'Australia and New Zealand'),
         ('sa', 'South and Central America'), ('af', 'Africa')]                                 # wc_area_t
AREA_IDS = [a for a, _ in AREAS]
AREA_OF_REGION = ['all', 'eu', 'sa', 'as', 'na', 'na']          # by the radio's Region value, the first guess
FLAGS = {'digital': "Digital radios only: this radio can't turn them into speech", 'ended': 'No longer in use'}   # not ticked at first
REGIONS = {'1': 1, '2': 2, '3': 3, 'CA': 4, 'US': 5}            # TXP_REGION_* in firmware/txpolicy/txpolicy.h
MODES = ['NFM', 'FM', 'AM', 'USB', 'LSB', 'CW']                 # wc_mode_t
JS_MODE = {'NFM': 5, 'FM': 8, 'AM': 4, 'USB': 1, 'LSB': 0, 'CW': 2}   # CHAN_MODES in web/oproto.js
TONES = ['-', '67.0', '74.4', '88.5', '141.3']
NAME_MAX, PLACE_MAX, TITLE_MAX, LISTS_MAX, ROWS_MAX = 12, 16, 35, 126, 256     # 35: a list's line on the radio, beside its count


def read(name):
    with open(os.path.join(HERE, name), encoding='utf-8', newline='') as f:
        return list(csv.DictReader(f, delimiter='\t', quoting=csv.QUOTE_NONE))


def load(lists, rows):
    """The lists kept, in order, each with its rows; the ones left out with # are gone."""
    by = {}
    for r in rows:
        by.setdefault(r['list'], []).append(r)
    return [dict(s, rows=by.get(s['list'], [])) for s in lists if not s['list'].startswith('#')]


def faults(lists, rows, sources):
    """Every fault in the lists, as text; an empty list when they are right."""
    bad, seen, last, grid = [], {}, 0, {}
    src, ids = {s['number'] for s in sources}, [s['list'].lstrip('# ') for s in lists]
    bad += [f'{i}: two lines in lists.tsv' for i in sorted({i for i in ids if ids.count(i) > 1})]
    kept = load(lists, rows)
    if len(kept) > LISTS_MAX:
        bad.append(f'{len(kept)} lists, {LISTS_MAX} at most')
    for s in kept:
        t, g, a = s['list'], s['regions'].split(','), s['areas'].split(',')
        if not (0 < len(s['name']) <= TITLE_MAX and s['name'].isascii() and s['name'].isprintable()):
            bad.append(f'{t}: the name')
        if s['category'] not in CATEGORIES:
            bad.append(f'{t}: category {s["category"]}')
            continue
        if CATEGORIES.index(s['category']) < last:
            bad.append(f'{t}: out of the categories\' order')
        last = CATEGORIES.index(s['category'])
        if not 0 < len(s['rows']) <= ROWS_MAX:
            bad.append(f'{t}: {len(s["rows"])} channels, 1 to {ROWS_MAX} fit')
        if s['regions'] != '-' and (set(g) - set(REGIONS) or g != sorted(set(g), key=lambda x: REGIONS.get(x, 9))):
            bad.append(f'{t}: regions {s["regions"]}')
        if set(a) - set(AREA_IDS) or a != sorted(set(a), key=AREA_IDS.index) or ('all' in a and len(a) > 1):
            bad.append(f'{t}: areas {s["areas"]}')
        if (s['areas'] == 'all') != (s['regions'] == '-'):
            bad.append(f'{t}: areas {s["areas"]} with regions {s["regions"]}')
        if s['flag'] and s['flag'] not in FLAGS:
            bad.append(f'{t}: flag {s["flag"]}')
        if s['grids']:
            grid[t] = [[int(x) for x in g.split('/')] for g in s['grids'].split()]
    for i, r in enumerate(rows, 2):
        e = lambda what: bad.append(f"line {i} {r['list']} {r['number']}: {what}")
        n = r['name']
        if r['list'] not in ids:
            e('no such list')
        if not (0 < len(n) <= NAME_MAX and n.isascii() and n.isprintable() and n == n.strip()):
            e('name ' + n)
        if not re.fullmatch(r'[0-9A-Z]{1,5}', r['number']):
            e('number')
        if len(r['place']) > PLACE_MAX or not r['place'].isascii() or r['place'] != r['place'].strip():
            e('place ' + r['place'])
        for k, key in (('number', (r['place'], r['number'])), ('name', r['name']), ('channel', (r['rx_hz'], r['second_hz'], r['mode'], r['tone']))):
            if (r['list'], k, key) in seen:
                e(f'{k} {r.get(k, n)} twice')
            seen[(r['list'], k, key)] = 1
        if r['mode'] not in MODES:
            e('mode')
        if r['tone'] not in TONES:
            e('tone')
        if r['data'] not in ('', 'yes') or r['sure'] not in ('yes', 'no'):
            e('data or sure')
        if not r['source'] or set(r['source'].split(',')) - src:
            e('source')
        if r['second_hz'] == r['rx_hz']:
            e('the second frequency is the first')
        for f in [r['rx_hz']] + ([r['second_hz']] if r['second_hz'] else []):
            if not re.fullmatch(r'\d+', f) or not 100000 <= int(f) <= 2000000000:
                e(f + ' outside 0.1-2000 MHz')
            elif r['list'] in grid and all((int(f) - a) % step or not lo <= int(f) <= hi for a, step, lo, hi in grid[r['list']]):
                e(f + ' off the grid')
    return bad


def mask_of(s):
    return 0 if s['regions'] == '-' else sum(1 << REGIONS[x] for x in s['regions'].split(','))


def areas_of(s):
    return sum(1 << AREA_IDS.index(a) for a in s['areas'].split(','))


def in_area(sets, area):
    return [i for i, s in enumerate(sets) if area in s['areas'].split(',')]


def different(sets):
    return len({(r['rx_hz'], r['second_hz']) for s in sets for r in s['rows']})


# --- the firmware's table: runs of evenly spaced channels -----------------------------------------------------------
def fill(pattern, n):
    return re.sub('[\x01-\x04]', lambda m: f'{n:0{ord(m.group())}d}', pattern)


def patterns(text, n):
    """The ways text can say the number n: itself, or with n in it as \\1 (plain) to \\4 (padded with zeros to 4)."""
    return [text] + [text[:m.start()] + chr(w) + text[m.end():] for w in (4, 3, 2, 1) for m in re.finditer(r'\d+', text) if m.group() == f'{n:0{w}d}']


def runs_of(rows):
    """[(rx, split, step, count, first number, number pattern, name pattern, place, bits)], the longest run at each row."""
    v = []
    for r in rows:
        rx, d = int(r['rx_hz']), re.search(r'\d+', r['number'])
        v.append((rx, int(r['second_hz']) - rx if r['second_hz'] else 0, int(d.group()) if d else 0, r['number'], r['name'],
                  MODES.index(r['mode']) | (8 if r['data'] else 0) | (0 if r['sure'] == 'yes' else 16) | TONES.index(r['tone']) << 5, r['place']))
    out, i = [], 0
    while i < len(v):
        rx, split, first, number, name, bits, place = v[i]
        step = v[i + 1][0] - rx if i + 1 < len(v) else 0
        best = (1, number, name)
        for a in patterns(number, first):
            for b in patterns(name, first):
                n = 1
                while (0 < step < 65536 and i + n < len(v) and n < 255 and v[i + n][:2] == (rx + n * step, split) and v[i + n][5:] == (bits, place)
                       and v[i + n][3:5] == (fill(a, first + n), fill(b, first + n))):
                    n += 1
                if n > best[0] or (n == best[0] and len(a) + len(b) < len(best[1]) + len(best[2])):
                    best = (n, a, b)
        out.append((rx, split, step if best[0] > 1 else 0, best[0], first, best[1], best[2], place, bits))
        i += best[0]
    return out


def c_str(t):
    return '"' + ''.join(c if ' ' <= c <= '~' and c not in '"\\?' else f'\\{ord(c):03o}' for c in t) + '\\0"'


def c_table(sets):
    at, runs, heads, size = {}, [], [], 0

    def put(t):
        nonlocal size
        if t not in at:
            at[t] = size
            size += len(t) + 1
        return at[t]
    for s in sets:
        first = len(runs)
        for rx, split, step, count, n, a, b, place, bits in runs_of(s['rows']):
            runs.append((rx, split, step, put(a + '\0' + b + '\0' + place), n, count, bits))
        heads.append((put(s['name']), first, len(runs) - first, len(s['rows']), CATEGORIES.index(s['category']), mask_of(s), areas_of(s),
                      0 if not s['flag'] else 1 + list(FLAGS).index(s['flag'])))
    order = [in_area(sets, a) for a in AREA_IDS]
    ends = [sum(len(x) for x in order[:i]) for i in range(len(order) + 1)]
    assert size < 65536 and ends[-1] < 256
    o = ['/* SPDX-License-Identifier: GPL-3.0-or-later */',
         '/* The world\'s channel lists, made by tools/worldchan/gen.py from the lists there: never edited by hand.',
         f' * {len(sets)} lists, {sum(len(s["rows"]) for s in sets)} channels, {len(runs)} runs: {len(runs) * 16 + len(sets) * 12 + size + 1 + 2 * len(TONES) + 2 + ends[-1] + len(ends) + len(AREA_OF_REGION)} bytes. */',
         '#include "worldchan.h"', '',
         '_Static_assert(sizeof(wc_run_t) == 16 && sizeof(wc_set_t) == 12, "worldchan: the table\'s size");', '',
         f'const uint16_t wc_nsets = {len(sets)};', '',
         f'const uint16_t wc_tones[{len(TONES)}] = {{ {", ".join("0" if t == "-" else str(round(float(t) * 10)) for t in TONES)} }};', '',
         '/* the lists of each area, by type: area a has wc_order[wc_area_first[a]] up to wc_order[wc_area_first[a + 1]] */',
         f'const uint8_t wc_area_first[{len(ends)}] = {{ {", ".join(map(str, ends))} }};', f'const uint8_t wc_order[{ends[-1]}] = {{']
    o += [f'    {", ".join(map(str, x))},   /* {name} */' for x, (_, name) in zip(order, AREAS) if x]
    o += ['};', f'const uint8_t wc_region_area[{len(AREA_OF_REGION)}] = {{ {", ".join(str(AREA_IDS.index(a)) for a in AREA_OF_REGION)} }};', '',
          '/* name, first run, runs, channels, category, regions, areas, flag */', f'const wc_set_t wc_sets[{len(sets)}] = {{']
    o += [f'    {{ {a}, {b}, {c}, {d}, {e}, 0x{m:02X}, 0x{w:02X}, {k} }},   /* {s["name"]} */' for (a, b, c, d, e, m, w, k), s in zip(heads, sets)]
    o += ['};', '', '/* first frequency, split, step, text, first number, count, bits */', f'const wc_run_t wc_runs[{len(runs)}] = {{']
    o += [f'    {{ {rx}u, {sp}, {st}, {t}, {n}, {c}, 0x{b:02X} }},' for rx, sp, st, t, n, c, b in runs]
    o += ['};', '', f'const char wc_text[{size + 1}] =']
    o += ['    ' + ' '.join(c_str(x) for x in p.split('\0')) for p in at]
    o[-1] += ';'
    return '\n'.join(o) + '\n'


# --- the app's table and the page ------------------------------------------------------------------------------------
def js_table(sets):
    q = lambda t: "'" + t.replace('\\', '\\\\').replace("'", "\\'") + "'"
    o = ["/* The world's channel lists, made by tools/worldchan/gen.py from the lists there: never edited by hand.",
         ' * A row: number, name, frequency in Hz, the second frequency (0 for one), mode as CHAN_MODES, tone in 0.1 Hz,',
         ' * flags (1 data, 2 not confirmed by a second source), its place when not all of the list\'s, a note. What a row leaves',
         ' * off its end is 0 or empty. areas: a bit for each of areas. flag: why the list isn\'t ticked at first. regionArea: the',
         ' * area to begin with for each value of the radio\'s Region setting. */',
         '(function (root) {', "  'use strict';", '  const categories = [' + ', '.join(q(s) for s in CATEGORIES) + '];',
         '  const areas = [' + ', '.join(q(n) for _, n in AREAS) + '];', f"  const everywhere = {AREA_IDS.index('all')}, regionArea = [{', '.join(str(AREA_IDS.index(a)) for a in AREA_OF_REGION)}];",
         '  const lists = [']
    for s in sets:
        o.append(f"    {{ id: {q(s['list'])}, category: {CATEGORIES.index(s['category'])}, name: {q(s['name'])}, about: {q(s['about'])}, areas: {areas_of(s)}, flag: {q(FLAGS.get(s['flag'], ''))}, rows: [")
        for r in s['rows']:
            v = [q(r['number']), q(r['name']), r['rx_hz'], r['second_hz'] or '0', str(JS_MODE[r['mode']]),
                 '0' if r['tone'] == '-' else str(round(float(r['tone']) * 10)), str((1 if r['data'] else 0) | (0 if r['sure'] == 'yes' else 2)),
                 q(r['place']) if r['place'] else '0', q(r['note']) if r['note'] else '0']
            while v[-1] == '0' and len(v) > 5:
                v.pop()
            o.append('      [' + ','.join(v) + '],')
        o.append('    ] },')
    o += ['  ];', '  const api = { categories, areas, everywhere, regionArea, lists };', "  if (typeof module !== 'undefined' && module.exports) module.exports = api;",
          '  else root.WorldChannels = api;', "})(typeof self !== 'undefined' ? self : this);"]
    return '\n'.join(o) + '\n'


def page(sets, sources):
    unsure = sum(r['sure'] == 'no' for s in sets for r in s['rows'])
    o = ['# The world\'s channel lists', '',
         '<!-- Made by tools/worldchan/gen.py from the lists in tools/worldchan/: never edited by hand. -->', '',
         f'Every known channel plan, ready to tune: {different(sets):,} different channels in {len(sets)} lists, by the part of the world that uses them. '
         'Channels that countries share are listed once, and the rest say whose they are. The plans come from the public pages '
         'named at the end; only frequencies, numbers and tones were taken from them.', '',
         f'A list marked "?" has channels not confirmed by a second source ({unsure} channels in all): each rests on one page that isn\'t a regulator\'s own. '
         'To correct or add a channel, edit `tools/worldchan/channels.tsv`, name its source in `sources.tsv` and run `python3 -I tools/worldchan/gen.py`.', '',
         'Left out on purpose: the whole airband, broadcast bands, repeaters, and trunked, police and company channels.']
    for a, area in AREAS:
        here = [sets[i] for i in in_area(sets, a)]
        o += ['', f'## {area}', '', f'{different(here):,} different channels in {len(here)} lists.', '', '| Type | List | What it is | Channels | Sources |', '|---|---|---|---:|---|']
        for s in here:
            src = sorted({x for r in s['rows'] for x in r['source'].split(',')}, key=int)
            k = sum(r['sure'] == 'no' for r in s['rows'])
            mark = '' if not k else ' ?' if k == len(s['rows']) else f' ? ({k} of them)'
            about = '. '.join(x for x in (s['about'], FLAGS.get(s['flag'], '')) if x)
            o.append(f"| {s['category']} | {s['name']}{mark} | {about} | {len(s['rows'])} | {', '.join(src)} |")
    o += ['', '## Sources', '', '| No. | Page | Read |', '|---:|---|---|']
    o += [f"| {s['number']} | [{s['title']}](<{s['address']}>) | {s['read']} |" for s in sources]
    return '\n'.join(o) + '\n'


def made(lists, rows, sources):
    sets = load(lists, rows)
    return {'firmware/worldchan/wc_table.c': c_table(sets), 'web/world-channels.js': js_table(sets), 'docs/world-channels.md': page(sets, sources)}


def main(argv):
    lists, rows, sources = read('lists.tsv'), read('channels.tsv'), read('sources.tsv')
    bad = faults(lists, rows, sources)
    if bad:
        print('\n'.join(bad[:40]), f'\nworld channels: {len(bad)} faults, nothing written', file=sys.stderr)
        return 1
    for path, text in made(lists, rows, sources).items():
        path = os.path.join(argv[1], os.path.basename(path)) if len(argv) > 1 else os.path.join(ROOT, path)
        os.makedirs(os.path.dirname(path), exist_ok=True)
        with open(path, 'w', encoding='utf-8', newline='\n') as f:
            f.write(text)
    sets = load(lists, rows)
    print(f'world channels: {different(sets)} different channels, {sum(len(s["rows"]) for s in sets)} rows, {len(sets)} lists, {len(lists) - len(sets)} left out')
    return 0


if __name__ == '__main__':
    sys.exit(main(sys.argv))
