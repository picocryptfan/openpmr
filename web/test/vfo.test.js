'use strict';
// ctl-vfo (1.8): VFO_CTL's codec and the strip's VFO controls (web/vfo.js)
const test = require('node:test');
const assert = require('node:assert/strict');
const O = require('../oproto.js');
const V = require('../vfo.js');

test('VFO_CTL is 0xA3, cap bit 21, control, u8 action and s16 value', () => {
  assert.equal(O.T.VFO_CTL, 0xA3); assert.equal(O.NAMES[0xA3], 'VFO_CTL'); assert.equal(O.Cap.VFO, 1 << 21);
  assert.equal(O.VERSION.minor, 8);
  assert.ok(O.needsControl(O.T.VFO_CTL, { action: 0, value: 0 }));
  assert.deepEqual(Array.from(O.encodePayload(O.T.VFO_CTL, { action: 5, value: -340 })), [5, 0xAC, 0xFE]);
  assert.deepEqual(O.decodePayload(O.T.VFO_CTL, Uint8Array.from([4, 1, 0])), { action: 4, value: 1 });
  for (const p of [[7, 0, 0], [4, 2, 0], [6, 0xC4, 0x04]])
    assert.throws(() => O.decodePayload(O.T.VFO_CTL, Uint8Array.from(p)), e => e.code === O.Err.BAD_VALUE, p.join());
  assert.throws(() => O.decodePayload(O.T.VFO_CTL, Uint8Array.from([0, 0])), e => e.code === O.Err.BAD_LENGTH);
});

test('the controls ask for what the radio keys do, offsets as the radio keeps them', () => {
  assert.deepEqual(V.request('swap'), { action: 0, value: 0 });
  assert.deepEqual(V.request('b'), { action: 2, value: 0 });
  assert.deepEqual(V.request('copy'), { action: 3, value: 0 });
  assert.deepEqual(V.request('split', true), { action: 4, value: 1 });
  assert.deepEqual(V.request('split', false), { action: 4, value: 0 });
  assert.deepEqual(V.request('rit', '-345'), { action: 5, value: -340 });
  assert.deepEqual(V.request('xit', 5000), { action: 6, value: 1200 });
  assert.deepEqual([V.offset(-10), V.offset(10), V.offset('x'), V.offset(-0)], [-20, 20, 0, 0]);
  assert.throws(() => V.request('band'));
  for (const what of ['swap', 'a', 'b', 'copy', 'split', 'rit', 'xit'])   // every request is one the radio takes
    assert.doesNotThrow(() => O.decodePayload(O.T.VFO_CTL, O.encodePayload(O.T.VFO_CTL, V.request(what, 1300))));
});

test('the strip reads VFO, split, RIT and XIT from STATE', () => {
  assert.equal(V.summary({ flags: 0 }), 'VFO A');
  assert.equal(V.summary({ flags: 0x06, rit_hz: -340, xit_hz: 0 }), 'VFO B, split: TX on VFO A, RIT -340 Hz');
  assert.deepEqual(V.view({ flags: 0x02, xit_hz: 120 }), { vfo: 'A', split: true, rit: 0, xit: 120 });
  assert.equal(V.summary(null), 'VFO A');
});

test('the link asks VFO_CTL and takes STATE back; the page has the controls in the frequency sheet', () => {
  const fs = require('node:fs'), path = require('node:path');
  const link = fs.readFileSync(path.join(__dirname, '..', 'link.js'), 'utf8');
  assert.match(link, /vfo\(fields\) \{ return this\.request\(T\.VFO_CTL, fields, \[T\.STATE\]\); \}/);
  const html = fs.readFileSync(path.join(__dirname, '..', 'index.html'), 'utf8');
  const sheet = html.slice(html.indexOf('id="sheet-freq"'), html.indexOf('class="sheet-btns"'));
  for (const id of ['vfo-row', 'vfo-swap', 'vfo-copy', 'vfo-split', 'vfo-rit', 'vfo-xit', 'vfo-now']) assert.ok(sheet.includes('id="' + id + '"'), id);
  assert.ok(html.indexOf('src="vfo.js"') > 0 && html.indexOf('src="vfo.js"') < html.indexOf('src="app.js"'));
});
