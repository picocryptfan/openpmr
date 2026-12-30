'use strict';
// The SWR sweep view in a stand-in page: the stand-in, return loss, save, compare, CSV out and a CSV file in.
const test = require('node:test');
const assert = require('node:assert/strict');
const fs = require('node:fs');
const path = require('node:path');
const vm = require('node:vm');
const S = require('../sweep.js');

function page() {
  const byId = {}, texts = [], clicked = [];
  const el = tag => ({ tagName: tag, children: [], on: {}, style: {}, value: '', checked: false, disabled: false, files: null,
    _t: '', set textContent(t) { this._t = String(t); this.children = []; }, get textContent() { return this._t; },
    addEventListener(k, f) { this.on[k] = f; }, appendChild(c) { this.children.push(c); return c; },
    append(...c) { this.children.push(...c); }, click() { clicked.push(this); } });
  const ctx = new Proxy({ fillText: t => texts.push(t) }, { get: (t, k) => (k in t ? t[k] : () => {}), set: (t, k, v) => { t[k] = v; return true; } });
  const txStop = { source() {}, report() {}, drop() {} };
  const document = { addEventListener() {}, getElementById: id => byId[id] || (byId[id] = Object.assign(el('x'), id === 'sweep-plot' ? { width: 720, height: 320, getContext: () => ctx } : {})),
    createElement: el, documentElement: {} };
  const store = {}, localStorage = { getItem: k => (k in store ? store[k] : null), setItem: (k, v) => { store[k] = String(v); } };
  byId['sweep-kind'] = Object.assign(el('select'), { value: 'swr' });
  const window = { Sweep: S, localStorage, addEventListener() {}, pmrTxStop: txStop, Oproto: require('../oproto.js') };
  const ctxt = vm.createContext({ window, document, localStorage, getComputedStyle: () => ({ getPropertyValue: () => '#000' }),
    URL: { createObjectURL: b => (clicked.blob = b, 'blob:x'), revokeObjectURL() {} }, Blob, setTimeout: () => 0, Date, Math, Object, Set, Promise });
  vm.runInContext(fs.readFileSync(path.join(__dirname, '..', 'sweep-ui.js'), 'utf8'), ctxt);
  return { $: id => document.getElementById(id), texts, clicked, store, window };
}

test('the stand-in shows its figures; save, compare, CSV and a file in work with no radio', async () => {
  const { $, texts, clicked, store } = page();
  assert.ok($('sweep-save').disabled && $('sweep-csv').disabled, 'nothing to save before a sweep');
  assert.ok(texts.some(t => /No sweep yet/.test(t)));
  $('sweep-demo').on.click();
  assert.equal($('sweep-low').textContent, '1.15 at 7.175862 MHz');
  assert.match($('sweep-what').textContent, /^Made up, not read from a radio: Stand-in \(made up\), /);
  assert.equal($('sweep-unread').textContent, '1 (gaps in the curve: not filled in)');
  assert.match($('sweep-b21').textContent, /^\d+\.\d kHz, /);
  assert.ok(!$('sweep-save').disabled && texts.some(t => t === 'Lowest 1.15'));
  $('sweep-kind').value = 'rl'; $('sweep-kind').on.change();
  assert.ok(texts.some(t => t === '40 dB'), 'return loss axis');
  $('sweep-name').value = 'Dipole, 10 m up'; $('sweep-save').on.click();
  assert.equal(JSON.parse(store[S.KEY])[0].madeUp, true, 'renamed and saved, still made up');
  assert.match($('sweep-note').textContent, /^Saved as Dipole, 10 m up\./);
  assert.equal(JSON.parse(store[S.KEY])[0].name, 'Dipole, 10 m up');
  const li = $('sweep-saved').children[0];
  assert.deepEqual(li.children.slice(1).map(b => b.textContent), ['Show', 'Download CSV', 'Delete']);
  assert.match(li.children[0].children[2], /^ Made up, not read from a radio: Dipole, 10 m up, /, 'the saved list says made up');
  const box = li.children[0].children[0]; box.checked = true; box.on.change();
  $('sweep-csv').on.click();
  const a = clicked[clicked.length - 1];
  assert.match(a.download, /^swr-Dipole_10_m_up-\d{8}-\d{4}\.csv$/);
  assert.equal((await clicked.blob.text()).split('\r\n').slice(0, 3).join('|').replace(/,[^|]*$/, ''), S.MADE_UP + '|frequency_hz,swr,return_loss_db|7000000');
  const file = { name: 'yagi.csv', lastModified: 0, text: () => Promise.resolve('frequency_mhz,swr\n14.0,1.9\n14.1,1.3\n14.2,2.4\n') };
  $('sweep-file').files = [file]; $('sweep-file').on.change({ target: $('sweep-file') });
  await new Promise(r => setImmediate(r));
  assert.equal($('sweep-low').textContent, '1.30 at 14.100 MHz');
  assert.equal($('sweep-name').value, 'yagi');
  assert.match($('sweep-what').textContent, /^yagi, /, 'a real file is not made up');
  li.children[1].on.click();
  assert.match($('sweep-what').textContent, /^Made up, not read from a radio: Dipole, 10 m up, /, 'shown again from the list');
  li.children[2].on.click();
  assert.ok((await clicked.blob.text()).startsWith(S.MADE_UP + '\r\n'), 'its CSV from the list');
  $('sweep-file').files = [Object.assign({}, file, { text: () => Promise.resolve('frequency_hz,swr\n1,2\n') })];
  $('sweep-file').on.change({ target: $('sweep-file') });
  await new Promise(r => setImmediate(r));
  assert.match($('sweep-note').textContent, /^yagi\.csv: .*at least 2 points/);
  li.children[3].on.click();
  assert.deepEqual(JSON.parse(store[S.KEY]), []);
  assert.equal($('sweep-saved').children[0].textContent, 'No saved sweeps yet.');
});

test('the radio\'s own sweep: one key, the chart over the whole band from its first point, the stand-in only in the demo', () => {
  const O = require('../oproto.js'), { $, texts, window } = page();
  assert.ok($('sweep-go').disabled && $('sweep-demo').hidden && /Connect the radio/.test($('sweep-how').textContent));
  const on = {}, sent = [];
  const s = { connected: true, access: O.Access.CONTROL, t: {}, has2: b => !!(s.caps2 & b), caps2: 0, on: (k, f) => { on[k] = f; }, send: (t, f) => sent.push(f.op) };
  window.pmrViews.connected(s);
  assert.ok($('sweep-go').disabled && $('sweep-demo').hidden && $('sweep-how').textContent === 'Sweeping from here needs a newer firmware.');
  s.caps2 = O.Cap2.SWEEP; window.pmrViews.connected(s);
  assert.ok(!$('sweep-go').disabled && $('sweep-go').textContent === 'Sweep this band' && $('sweep-how').textContent === '');
  $('sweep-go').on.click();
  assert.deepEqual(sent, [O.SweepOp.START]); assert.equal($('sweep-go').textContent, 'Stop');
  const st = { op: 3, run: 1, end: 0, flags: 1, id: 1, done: 0, total: 25, lo_hz: 7001563, hi_hz: 7298437, watts: 5, text: '' };
  s.sweepSeq = 1; on.sweep(st); s.sweepSeq = 200;
  on.sweep({ op: 4, id: 1, first: 0, points: [[7001563, 310]] });
  assert.ok(texts.includes('7.001563 MHz') && texts.includes('7.298437 MHz'), 'both edges of the band');
  assert.ok($('sweep-save').disabled, 'nothing to save while it runs');
  on.sweep({ op: 4, id: 1, first: 1, points: Array.from({ length: 24 }, (_, i) => [7013932 + i * 12369, i === 12 ? 120 : 1100]) });
  on.sweep(Object.assign({}, st, { run: 2, end: 1, done: 25, text: 'Sweep done' }));
  assert.equal($('sweep-note').textContent, ''); assert.equal($('sweep-go').textContent, 'Sweep this band');
  assert.match($('sweep-low').textContent, /^1\.20 at 7\.162/); assert.ok(!$('sweep-csv').disabled && !/Made up/.test($('sweep-what').textContent));
  window.pmrViews.closed();
  assert.ok($('sweep-go').disabled && /^1\.20/.test($('sweep-low').textContent), 'the chart stays');
  s.t = { far: {} }; s.caps2 = 0; window.pmrViews.connected(s);
  assert.match($('sweep-how').textContent, /at the radio or its own computer/);
  s.t = { radio: { demo: true } }; window.pmrViews.connected(s);
  assert.ok(!$('sweep-demo').hidden);
});
