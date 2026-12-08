#!/usr/bin/env python3
"""settings-g11: every setting docs/settings-app.md §1 lists is a row of the settings table
(firmware/settings/settings.c), by store id or, for one with none, by label; and no UHSDR menu
entry is left for a setting the table has. --list prints UHSDR's menu entries still left (menu-out).
Exit 0 only when both hold. Paths may be given: --doc, --table, --conf, --menu."""
import re, sys
from pathlib import Path
R = Path(__file__).resolve().parent.parent
a = dict(zip(sys.argv[1::2], sys.argv[2::2])) if '--list' not in sys.argv else dict(zip([x for x in sys.argv[1:] if x != '--list'][0::2], [x for x in sys.argv[1:] if x != '--list'][1::2]))
DOC = Path(a.get('--doc', R / 'docs/settings-app.md'))
TAB = Path(a.get('--table', R / 'firmware/settings/settings.c'))
CONF = Path(a.get('--conf', R / 'uhsdr/mchf-eclipse/drivers/ui/ui_configuration.h'))
MENU = Path(a.get('--menu', R / 'uhsdr/mchf-eclipse/drivers/ui/menu/ui_menu_structure.c'))
# Lives-in text naming no store id: the table's labels it means (UHSDR's labels, ts. fields, the System lines)
ALIAS = {
    '"TOT-TIMER"': ['TX timer'], '"Mic/Line Select"': ['TX audio from'], 'CONFIG_PMR171_TUNE_STEP': ['Tuning step'],
    '"Save Out-Of-Band Freq."': ['Keep out-of-band'], '"CW decoder enable"': ['CW decoder'], '"Signal threshold"': ['CW threshold'],
    'none yet': ['CW break-in'], '`ts.fm_sql_threshold`': ['FM squelch'], '"FM Deviation"': ['FM deviation'],
    '"FreeDV Mode"': ['FreeDV mode'], '"FreeDV Squelch threshold"': ['FreeDV SNR squelch'], '"OLIVIA PAIR"': ['Olivia pair'],
    '"OLIVIA CENTRE"': ['Olivia centre'], '"RTC Hour"': ['Time: hour'], '"RTC Min"': ['Time: minute'], '"RTC Seconds"': ['Time: second'],
    '"PTT via virtual RTS"': ['PTT by USB RTS'], '"TUNER"': ['Antenna tuner'], '"TUNER AUTO"': ['Auto tune at SWR'], '"VSWR-TUNER"': ['Tuner accepts SWR'],
    '"TUNER TIME"': ['Tuner time limit'], '"TUNER STEPS"': ['Tuner readings'], '"Low Voltage Threshold"': ['Low voltage cutoff', 'Low voltage at'],
    "today's SET row": ['Firmware update'], 'CONFIG_PMR171_CHAN_IMPORT': ['Import channels'], '_CHAN_SETS': ['Load channel sets'],
    "System Info's lines": ['Firmware', 'Based on', 'Build', 'Bootloader', 'CPU', 'Flash', 'RF board'],
}
IGNORE = {'FLAGS2_KEY_BEEP_ENABLE', 'TX_DISABLE_ALWAYS', 'R', 'TX'}   # a flag bit and a bit value inside a named store; the words R? and TX
defs = {m[0]: int(m[1]) for m in re.findall(r'#define\s+EEPROM_(\w+)\s+(\d+)\b', CONF.read_text())}
keys, labels = {}, {}
for m in re.finditer(r'\{\s*(ST_KEY_NONE \+ \d+|\d+),\s*(\d+),\s*ST_[A-Z]+,[^"\n]*"([^"]*)"', TAB.read_text()):
    k = 0x1000 + int(m[1].split('+')[1]) if '+' in m[1] else int(m[1])
    keys[k] = m[3]; labels.setdefault(m[3].lower(), k)
doc = DOC.read_text(); s1 = doc[doc.index('## 1. '):doc.index('Dropped, with why')]
bad, uhsdr_refs, n = [], set(), 0
for line in s1.splitlines():
    c = [x.strip() for x in line.split('|')]
    if len(c) < 7 or c[1] == 'Group' or c[1].startswith('---'):
        continue
    n += 1; cell, what = c[3], c[2]
    need_lab = [l for t, ls in ALIAS.items() if t in cell for l in ls]
    uhsdr_refs |= {t for t in ALIAS if t in cell and (t.startswith('"') or t.startswith('CONFIG_')) and all(l.lower() in labels for l in ALIAS[t])}   # the table has it
    rest = cell
    for t in ALIAS:
        rest = rest.replace(t, ' ')
    rest = re.sub(r'`[^`]*`', ' ', rest)
    rest = re.sub(r'\(([^)]*)\)', lambda m: ' %s ' % m[1] if re.fullmatch(r'[\d\-, ]+', m[1]) else ' %s ' % ' '.join(re.findall(r'\b[A-Z][A-Z0-9_]{3,}', m[1])), rest)
    need_id, prev = [], None
    for tok in re.findall(r'_?[A-Z][A-Z0-9_]*\*?|\b\d{1,3}(?:-\d{1,3})?\b', rest):
        if tok[0].isdigit():
            lo, hi = (tok.split('-') + [tok])[:2]
            need_id += [(i, tok) for i in range(int(lo), int(hi) + 1)]
        elif tok.endswith('*'):
            ids = [v for k, v in defs.items() if k.startswith(tok[:-1])]
            if not any(i in keys for i in ids): bad.append('%s: %s, no row' % (what, tok))
        elif tok.startswith('_'):
            segs = (prev or '').split('_'); hit = None
            for j in range(len(segs) - 1, 0, -1):
                if '_'.join(segs[:j]) + tok in defs: hit = '_'.join(segs[:j]) + tok; break
            if hit: need_id.append((defs[hit], hit))
            else: bad.append('%s: %s not a store id' % (what, tok))
        elif tok in defs:
            prev = tok; need_id.append((defs[tok], tok))
        elif tok not in IGNORE:
            bad.append('%s: %s not a store id' % (what, tok))
    for i, t in need_id:
        if i not in keys: bad.append('%s: %s (%d) not in the table' % (what, t, i))
    for l in need_lab:
        if l.lower() not in labels: bad.append('%s: no row "%s"' % (what, l))
menu = re.findall(r'\{\s*(MENU_\w+),\s*MENU_(?:ITEM|INFO),\s*(\w+),\s*[^,]*,\s*"([^"]*)"', MENU.read_text())
left = [(p, i, l) for p, i, l in menu if '"%s"' % l in uhsdr_refs or i in uhsdr_refs or ('_' + i.split('PMR171_')[-1]) in uhsdr_refs]
for p, i, l in left:
    bad.append('UHSDR menu still has "%s" (%s), a table row now' % (l, i))
for b in bad: print('FAIL', b)
print('settings-rows-check: %d rows of §1, %d table rows, %d UHSDR menu entries left, %d failing' % (n, len(keys), len(menu), len(bad)))
if '--list' in sys.argv:
    groups = {}
    for p, i, l in menu: groups.setdefault(p, []).append(l)
    for p, ls in groups.items(): print('%s (%d): %s' % (p, len(ls), '; '.join(ls)))
sys.exit(1 if bad else 0)
