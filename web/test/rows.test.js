'use strict';
// app-noise: every settings row the app's code names, by id or by words, is a row of the radio's own table, read here from
// firmware/settings/settings.c, never typed again: a renamed or renumbered row fails here instead of leaving a control
// that does nothing on a real radio while the demo works.
const test = require('node:test');
const assert = require('node:assert/strict');
const fs = require('node:fs');
const path = require('node:path');
const O = require('../oproto.js');
const Gen = require('../../tools/settings-table.js');
const { DemoRadio } = require('../demo.js');

const WEB = path.join(__dirname, '..'), SRC = fs.readFileSync(path.join(__dirname, '../../firmware/settings/settings.c'), 'utf8');
const Table = (() => { const m = { exports: {} }; Function('module', 'globalThis', Gen.build())(m, {}); return m.exports; })();
const byId = new Map(Table.rows.map(r => [r[0], r])), labels = new Set(Table.rows.map(r => r[4].toLowerCase()));
const WORDS = new Set(['settings-table.js', 'js8-words.js', 'world-channels.js']);   // made files and word lists: no code
const code = Object.fromEntries(fs.readdirSync(WEB).filter(f => f.endsWith('.js') && !WORDS.has(f))
  .map(f => [f, fs.readFileSync(path.join(WEB, f), 'utf8').replace(/\/\*[\s\S]*?\*\//g, '').replace(/(^|\s)\/\/[^\n]*/g, '$1')]));
// the rows a map in settings.js names, by its text
const block = (name, end) => { const s = code['settings.js'], i = s.indexOf('const ' + name + ' = '); assert.ok(i >= 0, name); return s.slice(i, s.indexOf(end, i)); };
// store ids the table keeps on no model's page: the radio doesn't list them, so only an old backup's name may lead there
const GONE = [...SRC.matchAll(/^\s*\{ (\d+), \d+, ST_\w+, \w+, ST_M_NONE,/gm)].map(m => Number(m[1]));

test('the rows the app reads and sets (oproto.js ROWS) are the radio\'s, by id and by label', () => {
  assert.ok(Object.keys(O.ROWS).length >= 18);
  for (const [k, [id, label, was]] of Object.entries(O.ROWS)) {
    assert.ok(byId.has(id), k + ': the radio has no row ' + id);
    assert.equal(byId.get(id)[4], label, k);
    if (was) assert.ok(!labels.has(was.toLowerCase()), k + ': "' + was + '" is an older radio\'s name, not a row\'s of this one');
  }
  assert.ok(!labels.has(O.OLD_DECODER.toLowerCase()));
});

test('every settings id written in the app\'s code is a row of the radio', () => {
  const seen = [];
  for (const f in code) {
    const at = (id, text) => seen.push([f, id, text]);
    for (const m of code[f].matchAll(/\b0x([41])000 \+ (\d+)\b/g)) at((m[1] === '4' ? 0x4000 : 0x1000) + Number(m[2]), m[0]);
    for (const m of code[f].matchAll(/\bR\((\d+)\)/g)) if (f === 'demo.js') at(0x4000 + Number(m[1]), m[0]);
    for (const m of code[f].matchAll(/\b0x(4[0-3][0-9a-f]{2}|10[0-7][0-9a-f])\b/gi)) if (!['4000', '1000'].includes(m[1])) at(parseInt(m[1], 16), m[0]);
    for (const m of code[f].matchAll(/\b(?:REGION|item:|item ===|item ==) ?=? ?(\d+)\b/g)) at(Number(m[1]), m[0]);
  }
  const OLD_FILES = 0x4000 + 996;   // settings.js LOW_POWER: a row of older builds, looked for in their files only
  const bad = seen.filter(([, id]) => !byId.has(id) && id !== OLD_FILES);
  assert.deepEqual(bad, [], 'not rows of settings.c');
  for (const f of ['app.js', 'cw.js', 'settings.js', 'strip.js', 'demo.js', 'oproto.js', 'world.js']) assert.ok(seen.some(s => s[0] === f), f + ' names its rows by id');
});

test('A-CALL\'s slots, Region, the beacon and the panel\'s levels are the rows the app means', () => {
  const Cw = code['cw.js'], S = require('../strip.js'), W = require('../world.js');
  assert.match(Cw, /slotItem = n => 0x4000 \+ 686 \+ 16 \* n;/); assert.match(Cw, /slotOnItem = n => 0x4000 \+ 678 \+ n;/);
  for (let n = 0; n < 8; n++) {
    assert.equal(byId.get(0x4000 + 686 + 16 * n)[4], 'Slot ' + (n + 1) + ' text');
    assert.equal(byId.get(0x4000 + 678 + n)[4], 'Slot ' + (n + 1) + ' on');
  }
  assert.equal(byId.get(W.REGION)[4], 'Region');
  assert.equal(byId.get(Number(code['app.js'].match(/APRS_BEACON = (0x\w+)/)[1]))[4], 'APRS beacon');
  assert.equal(byId.get(O.POWER_BY)[4], 'Power set by');
  for (const k of ['vol', 'rfg', 'pre']) assert.equal(byId.get(S.rxCtl(k).item)[4], S.rxCtl(k).name);
  assert.equal(byId.get(S.rxCtl('sql').item)[4], 'FM squelch');
});

test('the words settings.js tells a row by are the radio\'s, or a named older radio\'s', () => {
  const old = ['mic/line select', 'vox_en', 'vox_threshold', 'ptt via virtual rts', 'crypt key'];   // UHSDR's menu, before the table
  for (const name of ['STARTS_TX', 'CRYPT']) {
    const words = [...block(name, ']])').matchAll(/\['([^']+)',/g)].map(m => m[1]);
    assert.ok(words.length >= 3, name);
    for (const w of words) assert.ok(labels.has(w) !== old.includes(w), name + ': "' + w + '"');
  }
});

test('an old backup\'s names (V1) lead to rows the radio has, but for the ones the table keeps on no page', () => {
  const S = require('../settings.js'), all = [...block('V1', '\n  ]);').matchAll(/\['([^']+)', \[(0x[0-9a-f]+(?: \+ \d+)?|\d+)/gi)];
  assert.ok(all.length > 80);
  const st = new S.Settings(), gone = [];
  for (const [, name, expr] of all) {
    const id = expr.split(' + ').reduce((a, x) => a + Number(x), 0), to = st.alias({ item: 5, label: 'UHSDR menu / ' + name, value: 0, text: '' }).item;
    if (GONE.includes(id)) gone.push(name);
    else assert.ok(byId.has(to), name + ' leads to ' + to);
  }
  assert.deepEqual(gone.sort(), ['decoder', 'ft8', 'signal threshold']);
});

test('no page looks for a row by its words on its own: oproto.js rowOf and settings.js do it, held above', () => {
  for (const f in code) {
    if (['oproto.js', 'settings.js'].includes(f)) continue;
    assert.ok(!/\.label\b[^;\n]*\.to(Lower|Upper)Case\(\)/.test(code[f]), f + ' compares a label: use O.rowOf');
    assert.ok(!/\.label === '(?!demo radio')/.test(code[f]), f + ' compares a label: use O.rowOf');
  }
});

test('the choices the app counts by number are the radio\'s, in its order', () => {
  const N = require('../noise.js'), D = require('../decoders.js'), V = require('../olivia.js'), W = require('../wefax.js');
  const opts = key => byId.get(O.ROWS[key][0])[11];
  assert.deepEqual(opts('dsp_mode'), ['off', 'NR', 'auto notch', 'NR and auto notch', 'manual notch', 'TONE']);
  assert.equal(N.MODES.length, opts('dsp_mode').length);
  opts('dsp_mode').forEach((t, v) => {   // each value's flags, by the radio's own words
    const f = N.flagsOf(v);
    assert.deepEqual([!!(f & N.F.NR), !!(f & N.F.AUTO), !!(f & N.F.MANUAL), !!(f & N.F.TONE)], [/NR/.test(t), /auto notch/.test(t), /manual notch/.test(t), /TONE/.test(t)], t);
  });
  assert.deepEqual(opts('nr_type'), ['spectral', 'leaky LMS']);
  assert.deepEqual(opts('wefax_lpm'), W.LPM.map(String)); assert.deepEqual(opts('wefax_ioc'), W.IOC.map(String));
  opts('olivia_pair').forEach((t, v) => assert.equal(V.pairName(v), t));
  const cen = byId.get(O.ROWS.olivia_centre[0]);
  assert.deepEqual([V.CENTRE.min, V.CENTRE.max], [cen[5], cen[6]]);
  const names = { 1: 'NavTex', 2: 'DSC', 4: 'Feld Hell', 5: 'APRS', 6: 'SSTV', 7: 'WeFax' }, modes = opts('mode');
  for (const row in D.MODE_DECODER) assert.equal(modes[row], names[D.MODE_DECODER[row]]);
  for (const [id, key] of [['dsp-hz', 'notch_hz'], ['dsp-width', 'notch_width'], ['dsp-strength', 'nr_strength'], ['dsp-gain', 'lms_gain'], ['dsp-level', 'nb_level'], ['dsp-tc', 'nb_time']]) {
    const m = fs.readFileSync(path.join(WEB, 'index.html'), 'utf8').match(new RegExp('id="' + id + '" min="(\\d+)" max="(\\d+)"')), r = byId.get(O.ROWS[key][0]);
    assert.deepEqual([Number(m[1]), Number(m[2])], [r[5], r[6]], id);
  }
});

test('the demo lists the radio\'s own groups and rows and nothing else', () => {
  const want = new Map(Table.groups.map(g => [g[0], g[1]]).concat(Table.rows.map(r => [r[0], r[4]])));
  assert.deepEqual(new DemoRadio({}).menu.map(m => [m.item, m.label]).sort((a, b) => a[0] - b[0]), [...want].sort((a, b) => a[0] - b[0]));
});
