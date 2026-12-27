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

// #3: the DFU file handler must not change fw, the checks or the page under a write, cut out of dfu-ui.js and run over stand-ins
function picker() {
  const src = read('dfu-ui.js'), at = src.indexOf("  $('dfu-file').addEventListener('change', async ev => {");
  assert.ok(at > 0);
  const page = { checks: ['old'], shown: 0 }, els = {};
  const $ = id => els[id] || (els[id] = { open: false, addEventListener(what, fn) { this[what] = fn; },
    replaceChildren(...l) { page.checks = l; } });
  const h = new Function('$', 'window', 'D', 'li', 'show', 'updShow', 'update',
    'let busy = false, writing = false, updBusy = false, fw = "old", fwWhy = "", upd = null;' +
    src.slice(at, src.indexOf('\n  });\n', at) + 7) +
    'return { fw: () => fw, set: (b, w, u) => { busy = b; writing = w; updBusy = u; } };'
  )($, { PmrImage: { checkFile: b => ({ ok: true, info: { size: b.length, lastSector: 1 }, errs: [], padded: b }) },
    PmrStock: { match: async () => { await page.match; return null; } } },
  { APP_END: 9, APP_BASE: 0 }, t => t, () => { page.shown++; }, () => {}, () => {});
  const pick = bytes => { const target = { files: [{ name: 'new.bin', arrayBuffer: async () => { await bytes; return new ArrayBuffer(4); } }], value: 'new.bin' };
    return { target, done: els['dfu-file'].change({ target }) }; };
  return { h, page, pick };
}
const untouched = (p, target, why) => {
  assert.equal(p.h.fw(), 'old', why); assert.deepEqual(p.page.checks, ['old'], why); assert.equal(p.page.shown, 0, why);
  assert.equal(target.value, '', why + ': the box is clear, so the same file can be picked again');
};
test('a file picked with nothing running becomes the image, and the box is clear for the same file again', async () => {
  const p = picker(), { target, done } = p.pick();
  await done;
  assert.equal(p.h.fw().label, 'new.bin'); assert.equal(p.page.shown, 1); assert.equal(target.value, '');
});
test('a file picked during a step changes nothing, for each of the three marks', async () => {
  for (const marks of [[true, false, false], [false, true, false], [false, false, true]]) {
    const p = picker(); p.h.set(...marks);
    const { target, done } = p.pick(); await done;
    untouched(p, target, 'marks ' + marks);
  }
  const p = picker(); let go; p.h.set(false, true, false);   // nor when that step ends while the file is still being read
  const { target, done } = p.pick(new Promise(r => { go = r; }));
  await tick(); p.h.set(false, false, false); go(); await done;
  untouched(p, target, 'picked during a write that ended');
});
test('a write that starts while the file is read, or while it is matched to the stock, keeps its image and its page', async () => {
  for (const wait of ['read', 'match']) {
    const p = picker(); let go; const held = new Promise(r => { go = r; });
    if (wait === 'match') p.page.match = held;
    const { target, done } = p.pick(wait === 'read' ? held : null);
    await tick(); p.h.set(false, true, false); go(); await done;
    untouched(p, target, 'started during the ' + wait);
  }
});
