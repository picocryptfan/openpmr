'use strict';
// The Radio page's own keys (facekeys.js): each acts or says why, nothing the front panel did is lost, the pad's rule.
const test = require('node:test');
const assert = require('node:assert/strict');
const fs = require('node:fs');
const path = require('node:path');
const O = require('../oproto.js');
const K = require('../facekeys.js');
const S = require('../settings.js');
const ui = fs.readFileSync(path.join(__dirname, '../facekeys-ui.js'), 'utf8');
const all = { connected: true, away: false, control: true, keyed: false, has: () => true };

test('24 keys on the PMR-171, in the order of the drawing; another radio has those it says it can do', () => {
  const names = K.keysFor({ model: 6, variant: 0 }, () => false).map(k => K.KEYS[k].name);
  assert.equal(names.join(', '), 'Band, Mode, Filter, Step, Scan down, Scan up, Channel, Zero in, VFO, A to B, Split, Tone, RF gain, Squelch, AGC, RIT, Noise red., Blanker, Notch, XIT, Power, Tuner, Outside tuner, TX lock');
  assert.deepEqual(K.keysFor({ model: 1, variant: 0 }, () => false), ['band', 'mode', 'filter', 'step', 'channel', 'power']);
  assert.ok(K.keysFor({ model: 1, variant: 0 }, c => c === O.Cap.VFO).includes('split'));
  for (const k of K.ORDER) assert.ok(K.KEYS[k].cap === true || O.Cap[K.KEYS[k].cap] > 0, k + ' asks for a capability there is');
});

test('every key acts, or says why in a few words', () => {
  const fill = ui.slice(ui.indexOf('const FILL = {')), tap = ui.slice(ui.indexOf('const TAP = {'), ui.indexOf('function act('));
  for (const k of K.ORDER) {
    assert.equal(K.why(k, all), '', k);
    if (k !== 'lock') assert.match(K.KEYS[k].does === 'sheet' ? fill : tap, new RegExp('\\b' + k + '(\\(\\)|:)'), k + ' does something');   // lock: app.js's own key
    const no = [{ connected: false }, { away: true }, { control: false }, { keyed: true }, { has: () => false }].map(c => K.why(k, Object.assign({}, all, c)));
    for (const w of no) assert.ok(w === '' || (w.length > 10 && w.length < 60 && w.endsWith('.')), k + ': ' + w);
    assert.ok(no[0], k + ' without a radio');
    if (!K.KEYS[k].far) assert.match(no[1], /from away/);
    if (!K.KEYS[k].free) assert.match(no[2], /control/);
  }
  assert.match(ui, /if \(no\) \{ tell\(no\); return; \}/);
});

test('the keys that change where or whether it transmits wait while it transmits', () => {
  for (const k of ['band', 'mode', 'vfo', 'copy', 'split', 'xit', 'power', 'tuner', 'up', 'down', 'channel']) assert.match(K.why(k, Object.assign({}, all, { keyed: true })), /transmits/, k);
});

test('nothing the front panel did is lost: each key and each hold is on a key here, or has its place', () => {
  const was = new Set(Object.values(K.KEYS).flatMap(k => k.was).concat(Object.keys(K.ELSEWHERE)));
  const doc = fs.readFileSync(path.join(__dirname, '../../docs/manual/03-keys-and-screens.md'), 'utf8').split('\n');
  const at = doc.findIndex(l => l.startsWith('| Key | Short press | Hold |')), rows = [];
  for (let i = at + 2; doc[i].startsWith('|'); i++) rows.push(doc[i].split('|').slice(1, 4).map(c => c.replace(/<!--.*?-->/g, '').trim()));
  assert.ok(rows.length >= 21, 'the manual\'s table');
  const NAME = { 'Knob, turn': ['Knob turn'], 'Knob, press': ['Knob press', 'Knob held'], 'Up, down': ['UP', 'DOWN'], 'Left, right': ['LEFT', 'RIGHT', 'LEFT held', 'RIGHT held'], '0-9': ['0-9', '1-4 held', '7 held'], '`.`': ['.'], Power: ['POWER', 'POWER held'] };
  for (const [key, , held] of rows) for (const n of NAME[key] || [key].concat(held ? [key + ' held'] : [])) assert.ok(was.has(n), n + ' has no place');
  for (const b of S.PANELS ? S.PANELS['6/0'].blocks : []) for (const n of b.rows.flat()) assert.ok(n, n);
});

test('the pad: MHz with a point, else MHz, kHz or Hz, the first the radio hears', () => {
  const t = (text, hz, unit) => assert.deepEqual(K.typed(text), { hz, unit }, text);
  t('7096', 7096000, 'kHz'); t('7.096', 7096000, 'MHz'); t('7,096', 7096000, 'MHz'); t('146520', 146520000, 'kHz'); t('10000000', 10000000, 'Hz'); t('14', 14000000, 'MHz'); t('.5', 500000, 'MHz');
  for (const bad of ['', '.', '0', '0.05', '99999999999', '1.2.3']) assert.ok(K.typed(bad).why, bad);
  let s = ''; for (const k of ['7', '0', '9', '7', 'Backspace', '6']) s = K.press(s, k);
  assert.equal(s, '7096'); t(s, 7096000, 'kHz');
  assert.equal(K.press('7.0', '.'), '7.0'); assert.equal(K.press('', ','), '0.'); assert.equal(K.press('7', 'a'), null);
  assert.equal(K.mhz(7096000), '7.096'); assert.equal(K.mhz(14070500), '14.070500');
});

test('every band goes to a place inside itself', () => { for (const b of K.BANDS) { assert.ok(b.hz >= b.lo && b.hz <= b.hi, b.name); assert.equal(K.bandAt(b.hz), b); } assert.equal(K.bandAt(9e6), null); });

test('the keyboard: F9 opens Settings, F1, F2, F3 and F6 their keys, digits the pad, [ and ] the bar, Escape closes, then goes to Radio', () => {
  const at = (key, c) => K.keyAction(key, Object.assign({ field: false, shown: '', keyed: false, home: true }, c));
  assert.deepEqual([at('F9'), at('F10', { field: true })], [{ act: 'settings' }, { act: 'settings' }]);
  assert.deepEqual(['F1', 'F2', 'F3', 'F6'].map(k => at(k).arg), ['power', 'band', 'filter', 'mode']);
  for (const k of ['7', '.', ',']) assert.deepEqual(at(k), { act: 'pad' });
  assert.equal(at('7', { field: true }), null, 'a field keeps its digits');
  assert.equal(at('7', { shown: 'band' }), null, 'another sheet is not turned into the pad');
  assert.equal(at('Enter'), null); assert.deepEqual(at('Enter', { shown: 'pad' }), { act: 'pad' });
  assert.deepEqual(at('Escape', { shown: 'band', field: true }), { act: 'close' });
  assert.deepEqual(at('Escape', { home: false }), { act: 'home' }); assert.equal(at('Escape'), null);
  for (const c of [{ shown: 'band' }, { home: false }]) assert.equal(at('Escape', Object.assign({ keyed: true }, c)), null, 'while it transmits Escape only stops that');
  const bar = ['a', 'b', 'c'];
  assert.deepEqual([K.barStep(bar, 'c', 1), K.barStep(bar, 'a', -1), K.barStep(bar, 'x', 1), K.barStep(bar, 'x', -1)], ['a', 'c', 'a', 'c']);
});
