'use strict';
// reconnect-dfu-guards: the three fixes in #442 on the dropped-link and DFU paths.
// app.js and dfu-ui.js run in a page/browser, so setState is cut out by name (as power-step.test.js does)
// and the two DFU-handler guards, which sit in an anonymous change listener, are pinned against the source.
const test = require('node:test');
const assert = require('node:assert/strict');
const fs = require('node:fs');
const path = require('node:path');
const O = require('../oproto.js');

const read = f => fs.readFileSync(path.join(__dirname, '..', f), 'utf8').replace(/\r\n/g, '\n');
const tick = () => new Promise(r => setImmediate(r));

// #1: a setting left in `wanted` when the link drops must not reach the next session.
// closed() now clears `wanted`; here setState is driven with a stale `wanted` both left in place
// (the bug) and cleared (the fix), and the clear is pinned to closed()'s own line.
test('a setting left queued at a drop is not merged into the next session once closed() clears it', async () => {
  const app = read('app.js');
  const set = app.match(/ {2}let stepDown = 0;[^]*?\n {2}}\n/)[0];
  const sent = [];
  const st = { mode: 1, power_step: 14 };
  const session = { setState: async f => { sent.push(f); return st; } };
  const api = new Function('O', 'ui', 'session', 'state', 'control', 'showState', 'sayPower', 'say',
    'let wanted = null, busy = false, powerSteps = true;' + set +
    'return { setState, drop: v => { wanted = v; }, clear: () => { wanted = null; } };'
  )(O, { power: { value: '', addEventListener() {} } }, session, st, () => true, () => {}, () => {}, () => {});

  // without the clear, a stale field rides along with the next one (the bug)
  api.drop({ mode: 9 });
  api.setState({ filter_hz: 3000 });
  await tick();
  assert.deepEqual(sent, [{ mode: 9, filter_hz: 3000 }], 'stale mode merged when wanted is not cleared');

  // with the clear closed() now does, only the new field is sent
  sent.length = 0;
  api.drop({ mode: 9 });
  api.clear();
  api.setState({ filter_hz: 3000 });
  await tick();
  assert.deepEqual(sent, [{ filter_hz: 3000 }], 'the stale mode is gone after the clear');

  assert.match(app, /session = null; demo = null; modeRow = null; rowAt = -1; wanted = null;/,
    'closed() clears wanted in its reset line');
});

// #2: a blur as the link drops must not read a null session in readRow.
test('readRow bails on a null session before it touches session.has', () => {
  const app = read('app.js');
  assert.match(app, /function readRow\(\)[^]*?\n {4}if \(!session\) return;/,
    'readRow guards a null session first');
});

// #3: the DFU file handler must not change fw or report under an in-progress write.
test('the dfu-file handler clears the input before its guard and re-checks after the awaits', () => {
  const dfu = read('dfu-ui.js');
  // the box is cleared before the early return, so the same file picked again later still fires a change
  assert.match(dfu, /const f = ev\.target\.files\[0\];\n {4}ev\.target\.value = '';[^]*?\n {4}if \(!f\) return;\n {4}if \(busy \|\| writing \|\| updBusy\) return;/,
    'value cleared before the busy guard');
  // a write may start during f.arrayBuffer()/PmrStock.match(), so the guard is checked again before fw is set
  assert.match(dfu, /await window\.PmrStock\.match\(c\.padded\) : null;[^]*?\n {4}if \(busy \|\| writing \|\| updBusy\) return;/,
    'guard re-checked after the awaits, before fw is set');
});
