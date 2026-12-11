'use strict';
// app-strip: the one mode list (the radio's Mode row, the sideband from STATE) and the strip docked by control
const test = require('node:test');
const assert = require('node:assert/strict');
const fs = require('node:fs');
const path = require('node:path');
const O = require('../oproto.js');
const S = require('../strip.js');

test('the list is the radio\'s Mode row, then "other"', () => {
  assert.deepEqual(S.choices().map(c => c.name), O.RADIO_MODES.concat(['other']));
  assert.deepEqual(S.choices().map(c => c.value), O.RADIO_MODES.map((m, i) => i).concat([S.OTHER]));
});

test('picking a mode sends SET_VALUE on the Mode row, as Decoder mode did', () => {
  for (let row = 0; row < O.RADIO_MODES.length; row++)
    assert.deepEqual(S.pick(row), { type: O.T.SET_VALUE, fields: { item: O.MODE_ROW, value: row } });
  assert.equal(O.MODE_ROW, 0x1031);
});

test('the shown mode is the row the radio reports, and the sideband comes from STATE', () => {
  assert.deepEqual(S.shown(7, 7), { row: 7, fromRow: true, sideband: 'USB' });     // FT8 on DIG-U
  assert.deepEqual(S.shown(12, 6), { row: 12, fromRow: true, sideband: 'LSB' });   // FT4 on DIG-L
  assert.deepEqual(S.shown(20, 4), { row: 20, fromRow: true, sideband: '' });      // "other" on AM
  assert.deepEqual(S.shown(0, 0), { row: 0, fromRow: true, sideband: 'LSB' });
});

test('with no row from the radio, STATE\'s mode picks the row', () => {
  const want = { 0: [0, 'LSB'], 1: [1, 'USB'], 2: [2, 'USB'], 3: [2, 'LSB'], 4: [3, ''], 5: [4, ''], 6: [11, 'LSB'], 7: [11, 'USB'] };
  for (const [mode, [row, sb]] of Object.entries(want)) {
    for (const reported of [null, undefined, -1, 21, 2.5]) assert.deepEqual(S.shown(reported, +mode), { row, fromRow: false, sideband: sb }, 'mode ' + mode);
    assert.equal(O.RADIO_MODES[row], ['LSB', 'USB', 'CW', 'CW', 'AM', 'FM', 'DIGI', 'DIGI'][mode]);
  }
});

test('the sideband choices send STATE modes that show that sideband; none for AM and FM', () => {
  assert.deepEqual(S.sidebands(4), []);
  assert.deepEqual(S.sidebands(5), []);
  for (const mode of [0, 1, 2, 3, 6, 7]) {
    const c = S.sidebands(mode);
    assert.deepEqual(c.map(x => x.name), ['LSB', 'USB']);
    assert.ok(c.some(x => x.mode === mode), 'mode ' + mode + ' is one of its own choices');
    for (const x of c) assert.equal(S.shown(null, x.mode).sideband, x.name);
    if (mode > 1) for (const x of c) assert.equal(S.shown(null, x.mode).row, S.shown(null, mode).row);   // CW and DIG: the other side stays on its row
  }
  assert.deepEqual(S.sidebands(2).map(x => O.MODES[x.mode]), ['CW-R', 'CW']);
  assert.deepEqual(S.sidebands(7).map(x => O.MODES[x.mode]), ['DIG-L', 'DIG-U']);
});

test('the strip docks while control is held and undocks when it is not', () => {
  const cls = new Set(), el = { classList: { toggle: (c, on) => { if (on) cls.add(c); else cls.delete(c); } } };
  for (const [access, held] of [[O.Access.LISTEN, false], [O.Access.WAITING, false], [O.Access.CONTROL, true], [O.Access.LISTEN, false]]) {
    assert.equal(S.dock(el, access === O.Access.CONTROL), held);
    assert.equal(cls.has('held'), held);
  }
});

test('the page: the strip holds the dial, mode, filter, power, meters and PTT; docked only under body.held', () => {
  const html = fs.readFileSync(path.join(__dirname, '..', 'index.html'), 'utf8');
  const app = fs.readFileSync(path.join(__dirname, '..', 'app.js'), 'utf8');
  const strip = html.slice(html.indexOf('<section id="strip"'), html.indexOf('</section>', html.indexOf('id="ptt"')));
  for (const id of ['freq', 'mode', 'sideband', 'filter', 'power', 'm-sig', 'm-swr', 'm-fwd', 'ptt', 'ptt-why']) assert.ok(strip.includes('id="' + id + '"'), id);
  assert.ok(!html.includes('radio-mode') && !html.includes('Decoder mode'));
  const ctl = html.slice(html.indexOf('<div id="ctl">'), html.indexOf('<p id="status"'));
  assert.ok(ctl.includes('id="access"') && ctl.includes('id="operator"'));
  assert.match(html, /body\.held #strip \{ position: sticky; top: 0;/);
  assert.match(html, /@media \(max-width: 40rem\) \{[^}]*\}\s*body\.held #strip \{ position: fixed; top: auto; bottom: 0;/);
  assert.match(html, /body\.held #ctl \{ display: flex;/);
  assert.ok(!/(^|\n)#strip \{[^}]*position/.test(html), 'the strip is docked only under body.held');
  assert.match(app, /function enableControls\(\) \{\n    const on = control\(\);[^]*?S\.dock\(document\.body, on\);[^]*?\n  \}/);
  assert.ok(html.indexOf('src="strip.js"') < html.indexOf('src="demo.js"'));
});
