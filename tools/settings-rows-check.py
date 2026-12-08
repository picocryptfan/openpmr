#!/usr/bin/env python3
"""settings-g11: every setting docs/settings-app.md §1 lists is a row of the settings table
(firmware/settings/settings.c), by store id or, for one with none, by label; and no UHSDR menu
entry is left for a setting the table has. --list prints UHSDR's menu entries still left (menu-out).
menu-out-fix: and every store field has a row or is listed as internal or not yet traced.
Exit 0 only when all hold. Paths may be given: --doc, --table, --conf, --menu, --confc."""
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

# menu-out-fix: every field the store (ui_configuration.c's descriptor, its band macros expanded) loads has a row, by store id,
# or is named below. INTERNAL: not a setting (bookkeeping, flag words whose bits are rows, state the panel's own keys and knobs
# set, a touch panel this board lacks). NOT_TRACED: not yet traced, whether this image reads it or not (menu-out-fix's Next):
# each comes off this list into a row, or into INTERNAL or a dropped-and-unread note, with its reason.
INTERNAL = [
    'ZERO_LOC', 'NUMBER_OF_ENTRIES', 'VERSION_MAJOR', 'VERSION_MINOR', 'VERSION_RELEASE', 'FLAGS1', 'FLAGS2', 'EXPFLAGS1',
    'AUDIO_GAIN', 'TX_POWER_LEVEL', 'DSP_MODE', 'VFO_MEM_MODE', 'MANUAL_NOTCH', 'MANUAL_PEAK', 'PMR171_RFG', 'PMR171_AB',
    'TScal0_High', 'TScal1_High', 'TScal2_High', 'TScal3_High', 'TScal4_High', 'TScal5_High',
    # menu-out-fix-2: set by the panel's span and range keys (pmr171_uikeys_glue.c), the main view's layout at start
    # (pmr171_mainview_glue.c), the panel's compressor item (pmr171_menu_glue.c), the mode keys and apps (ts.digital_mode);
    # the TX range's Regional mirror and the one-time SWR step flag (ui_configuration.c); the notch buffer and taps, whose
    # store range is one value (128, 64)
    'SPECTRUM_MAGNIFY', 'SPECTRUM_DB_DIV', 'SPECTRUM_SIZE', 'Scope_Graticule_Ypos', 'TX_AUDIO_COMPRESS', 'DIGI_MODE_CONF',
    'PMR171_REGION_LOCK', 'PMR171_SWR_STEP', 'DSP_NOTCH_DECOR_BUFLEN', 'DSP_NOTCH_FFT_NUMTAPS',
    # menu-out-fix-4: UHSDR's band-edge set follows our region setting (Pmr171TxPolicy_BandFollow): no row of its own
    'BAND_REGION',
]
# NOT_READ (menu-out-fix-2): the PMR-171 image never reads the stored value (no use of the field has a line in the
# image's line table). The first 9 are commented out in the store's descriptor; STEP_SIZE_CONFIG and the I2C speeds
# are only overwritten at start (uhsdr_main.c); the rest were read only by UHSDR's menu or code this build leaves out.
NOT_READ = [
    'WIDE_FILT_CW_DISABLE', 'NARROW_FILT_SSB_DISABLE', 'MAX_RX_GAIN', 'NB_AGC_TIME_CONST', 'WATERFALL_OFFSET',
    'SPECTRUM_SCOPE_NOSIG_ADJUST', 'WATERFALL_NOSIG_ADJUST', 'FFT_WINDOW', 'S_METER',
    'STEP_SIZE_CONFIG', 'I2C1_SPEED', 'I2C2_SPEED',
    'AGC_CUSTOM_DECAY', 'METER_COLOUR_UP', 'METER_COLOUR_DOWN', 'SPECTRUM_TRACE_COLOUR', 'SPECTRUM_GRID_COLOUR',
    'SPECTRUM_SCALE_COLOUR', 'FILTER_DISP_COLOUR', 'Scope_TRACE_HL_BW', 'Scope_TRACE_HL_BW_BGR', 'DSP_NR_DECOR_BUFLEN',
    'DSP_NR_FFT_NUMTAPS', 'DSP_MODE_MASK',
    # integ-11: legacy-temp put SoftTcxo, the TCXO display and the MCP9801 check under PMR171_BOARD; no line that reads
    # df.temp_enabled is in the integ-11 image's line table (only the store's load and save, and the clear at
    # ui_driver.c:2555), so the two TCXO rows menu-out-fix-5 made went
    'TCXO_STATE',
]
# HELD (menu-out-fix-2; menu-out-fix-3, the coordinator's call): read by the image, but a wrong value can weaken a
# protection, so these get no row: the SWR sensor null and coupling factors feed the power and SWR the trip reads
# (pmr171_meters_glue.c); the PA bias goes to DAC1 (Board_SetPaBiasValue), which the TX drive also uses. Their saved
# or imported values are kept: the store loads and saves them as before. A list of its own, never folded into another.
HELD = [
    'PA_BIAS', 'PA_CW_BIAS', 'SENSOR_NULL', 'DETECTOR_COUPLING_COEFF_2200M', 'DETECTOR_COUPLING_COEFF_630M',
    'DETECTOR_COUPLING_COEFF_160M', 'DETECTOR_COUPLING_COEFF_80M', 'DETECTOR_COUPLING_COEFF_40M',
    'DETECTOR_COUPLING_COEFF_20M', 'DETECTOR_COUPLING_COEFF_15M', 'DETECTOR_COUPLING_COEFF_6M',
]
# ROW_NEXT (menu-out-fix-2): read by the image; a row needs work this job didn't do: bit masks and packed pairs
# (AM_MODE_DISABLE, DSP_MODE_MASK, CW_DECODER_FLAGS, SMETER_ALPHAS), a colour list, the TX filter's value 0 (TX),
# the TX meter and frequency font (whether they show on this screen), the band region (band edges), the TCXO
# (whether this board has the sensor: not known).
# menu-out-fix-3: METER_MODE is read by UiDriver_HandleTXMeters (ui_driver.c:5123) and Freq_Display_Font by
# UiDriver_UpdateLcdFreq (ui_driver.c:2860), both lines in menu-out-fe191915.elf's line table, so neither is NOT_READ.
# BAND_REGION (bandinfo_idx) is UHSDR's band-edge set: read at load (ui_configuration.c:1247), it picks bandInfo,
# the band edges radio_management.c names the band by. Nothing in firmware/ or drivers/pmr171 reads it; the TX range's
# Regional uses its own region setting, so this is a second region value. menu-out-fix-4: it follows that setting now
# (INTERNAL).
# menu-out-fix-5: the rest are rows now; DSP_MODE_MASK onto NOT_READ (UiDriver_DspModeMaskInit, ui_driver.c:968, overwrites
# it at start when no touch panel is found, and nothing in this image sets mchf_touchscreen.present).
ROW_NEXT = []
NOT_TRACED = []
CONFC = Path(a.get('--confc', R / 'uhsdr/mchf-eclipse/drivers/ui/ui_configuration.c'))
def store_ids(text):
    macros = {m[0]: m[1] for m in re.findall(r'#define\s+(\w+)\(bandName\)\s*\\\n((?:.*\\\n)*.*\n)', text)}
    for name, body in macros.items():
        for band in re.findall(r'^\s*%s\((\w+)\)' % name, text, re.M):
            text += body.replace('##bandName##', band).replace('\\\n', '\n')
    return [n for n in re.findall(r'\{\s*ConfigEntry_\w+(?:\s*\|\s*\w+)?\s*,\s*EEPROM_(\w+)\s*,', text) if '##' not in n]
store_bad = []
for sid in dict.fromkeys(store_ids(CONFC.read_text())):
    if sid in INTERNAL or sid in NOT_TRACED or sid in NOT_READ or sid in HELD or sid in ROW_NEXT: continue
    if sid not in defs: store_bad.append('store id EEPROM_%s: no #define' % sid)
    elif defs[sid] not in keys: store_bad.append('store field EEPROM_%s (%d) has no row and is not on the internal list' % (sid, defs[sid]))
bad += store_bad

for b in bad: print('FAIL', b)
print('settings-rows-check: %d rows of §1, %d table rows, %d UHSDR menu entries left, %d store fields not traced (internal %d, not read %d, held %d, row next %d), %d failing' % (n, len(keys), len(menu), len(NOT_TRACED), len(INTERNAL), len(NOT_READ), len(HELD), len(ROW_NEXT), len(bad)))
if '--list' in sys.argv:
    groups = {}
    for p, i, l in menu: groups.setdefault(p, []).append(l)
    for p, ls in groups.items(): print('%s (%d): %s' % (p, len(ls), '; '.join(ls)))
sys.exit(1 if bad else 0)
