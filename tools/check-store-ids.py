#!/usr/bin/env python3
"""Check the PMR-171 store ids in ui_configuration.h: no two settings share an id, and every id is below
EEPROM_FIRST_UNUSED (the PMR-171 one), at or above the UHSDR ids' end (432) or one of the ids under it that no build of
this port ever wrote (FREE_LOW), and none of the ids in NEVER. docs/reports/count-freeze.md has where the lists come from.

A setting's span is its own id, or the id ranges its comment gives from that id on: "880-963", or
"525-530 ... 531-532" (ranges that follow on are joined; "515-522 and 675-676" stops at 522).
Usage: check-store-ids.py ui_configuration.h   (exit 0 clean, 1 a clash or an id out of range)
"""
import re
import sys

UHSDR_END = 432
# under UHSDR_END: no define of UHSDR's, or one that nothing on this port reads or writes
FREE_LOW = frozenset([77, 83, 84, 144, 150, 151, 166, 314, *range(316, 327), 354, 355, 362, 374,
                      11, *range(21, 75), 114, *range(132, 139), 200, 218, 236, 254, 272, 290, 305, 306, 413])
OLD = 'an older build stored a value there, which would be read as the new setting\'s'
NEVER = {7: OLD, 672: OLD, 674: OLD, 876: OLD, 553: 'reserved for EEPROM_PMR171_MODE_KEYS', 990: 'claimed by the FX.25 branches',
         **{i: 'a filter path\'s: they run on from EEPROM_FILTER_PATH_MAP_BASE with no define of their own' for i in range(330, 354)}}
DEF = re.compile(r'^\s*#define\s+(EEPROM_PMR171_[A-Z0-9_]+)\s+(\d+)\b(.*)$')
FIRST = re.compile(r'^\s*#define\s+EEPROM_FIRST_UNUSED\s+(\d+)\b')
RANGE = re.compile(r'\b(\d+)\s*-\s*(\d+)\b')


def span(value, comment):
    end = value
    for a, b in RANGE.findall(comment):
        a, b = int(a), int(b)
        if a == end + 1 or (a == value and end == value):
            if b >= a:
                end = b
    return end


def main(path):
    ids, first = [], None
    with open(path, encoding='utf-8', errors='replace') as f:
        for n, line in enumerate(f, 1):
            m = DEF.match(line)
            if m:
                v = int(m.group(2))
                c = m.group(3).split('//', 1)[1] if '//' in m.group(3) else ''
                ids.append((v, span(v, c), m.group(1), n))
                continue
            m = FIRST.match(line)
            if m and first is None and ids:
                first = int(m.group(1))
    bad = []
    if first is None:
        bad.append('no EEPROM_FIRST_UNUSED after the PMR-171 ids')
    ids.sort()
    for k, (v, e, name, n) in enumerate(ids):
        for i in range(v, e + 1):
            if i in NEVER and (i, name) != (553, 'EEPROM_PMR171_MODE_KEYS'):
                bad.append(f'{name} (line {n}) takes id {i}: {NEVER[i]}')
                break
            if i < UHSDR_END and i not in FREE_LOW:
                bad.append(f'{name} (line {n}) takes id {i}, below {UHSDR_END} and not free: a UHSDR setting has it')
                break
        if first is not None and e >= first:
            bad.append(f'{name} {v}-{e} (line {n}) reaches EEPROM_FIRST_UNUSED {first}')
        if k and v <= ids[k - 1][1]:
            pv, pe, pname, pn = ids[k - 1]
            bad.append(f'{name} {v} (line {n}) clashes with {pname} {pv}-{pe} (line {pn})')
    for b in bad:
        print('store ids: ' + b)
    print(f'store ids: {len(ids)} PMR-171 ids checked, {len(bad)} problems, EEPROM_FIRST_UNUSED {first}')
    return 1 if bad else 0


if __name__ == '__main__':
    if len(sys.argv) != 2:
        sys.exit(__doc__)
    sys.exit(main(sys.argv[1]))
