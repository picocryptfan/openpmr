'use strict';
// web/fwimage.js: which backups the page offers and keeps, and the check of the firmware that ships with the app.
// Moved from dfu.test.js when the ROM update route left the page. No device, no USB.
const test = require('node:test');
const assert = require('node:assert/strict');
const I = require('../fwimage.js');

function image(len, o = {}) {
  const img = new Uint8Array(len);
  for (let i = 8; i < len; i++) img[i] = (i * 13 + 1) & 0xFF;
  const dv = new DataView(img.buffer);
  dv.setUint32(0, o.sp !== undefined ? o.sp : 0x24080000, true);
  dv.setUint32(4, o.reset !== undefined ? o.reset : 0x08020199, true);
  return img;
}

test('dfu-web-2: the page offers this radio\'s newest startable backup', () => {
  const ok = { bootable: true, why: 'x' }, no = { bootable: false, why: 'y' };
  const rs = [Object.assign({ id: 1, time: 10, serial: 'A' }, ok), Object.assign({ id: 2, time: 20, serial: 'A' }, no),
    Object.assign({ id: 3, time: 30, serial: 'B' }, ok), Object.assign({ id: 4, time: 5, serial: 'A' }, no),
    Object.assign({ id: 5, time: 40, serial: 'A' }, ok)];
  const p = I.planBackups(rs, 'A');
  assert.equal(p.offer.id, 5);
  assert.deepEqual(p.others.map(r => r.id), [2, 1, 4]);
  assert.deepEqual(p.foreign.map(r => r.id), [3]);
  assert.equal(I.planBackups(rs.filter(r => r.id !== 5), 'A').offer.id, 1);      // the newer, broken one is not offered
  assert.equal(I.planBackups(rs, null).offer.id, 5);
  assert.equal(I.planBackups(rs, null).foreign.length, 0);
  assert.deepEqual(I.pruneBackups(rs), []);                                     // dfu-web-3: 2 not startable kept
  const blank = new Uint8Array(I.APP_END - I.APP_BASE).fill(0xFF);              // a record from before verdicts
  assert.equal(I.planBackups([{ id: 1, time: 1, bytes: blank }], null).offer, null);
});

test('dfu-web-3: at most 3 startable backups per radio, 2 not startable in all, and the marked one always kept', () => {
  const ok = { bootable: true, why: 'x' }, no = { bootable: false, why: 'y' };
  const r = (id, serial, v) => Object.assign({ id, time: id, serial }, v);
  const rs = [r(1, 'A', ok), r(2, 'A', ok), r(3, 'A', ok), r(4, 'A', ok), r(5, 'A', ok),
    r(6, 'B', ok), r(7, 'B', ok), r(8, null, ok), r(9, undefined, ok), r(10, null, ok), r(11, null, ok),
    r(12, 'A', no), r(13, 'B', no), r(14, null, no)];
  assert.deepEqual(I.pruneBackups(rs).sort((a, b) => a - b), [1, 2, 8, 12]);
  assert.deepEqual(I.pruneBackups(rs, 1).sort((a, b) => a - b), [2, 8, 12]);      // the mark's backup stays
  assert.deepEqual(I.pruneBackups(rs, 12).sort((a, b) => a - b), [1, 2, 8]);      // even a not-startable one
  const blank = new Uint8Array(I.APP_END - I.APP_BASE).fill(0xFF);                // no verdict stored: worked out
  assert.deepEqual(I.pruneBackups([1, 2, 3].map(i => ({ id: i, time: i, bytes: blank }))), [1]);
});

test('the built-in firmware is checked against its manifest, then by checkImage', async () => {
  const img = image(0x20000 + 3000);
  const m = { name: 'OpenPMR', version: '1.0-beta1', file: 'FW-NEW.bin', size: img.length, sha256: await I.sha256(img) };
  const good = await I.checkBuiltIn(I, m, img);
  assert.ok(good.ok, good.errs.join(' ')); assert.equal(good.label, 'OpenPMR 1.0-beta1'); assert.ok(good.img.length >= img.length);
  const short = await I.checkBuiltIn(I, m, img.subarray(0, 100));
  assert.equal(short.ok, false); assert.match(short.errs[0], /100 bytes, not the/);
  const bent = img.slice(); bent[5000] ^= 1;
  const bad = await I.checkBuiltIn(I, m, bent);
  assert.equal(bad.ok, false); assert.match(bad.errs[0], /damaged/); assert.equal(bad.img, null);
  const noThumb = image(4096, { reset: 0x08020198 });
  const nt = await I.checkBuiltIn(I, Object.assign({}, m, { size: noThumb.length, sha256: await I.sha256(noThumb) }), noThumb);
  assert.equal(nt.ok, false); assert.ok(nt.errs.length > 0, 'checkImage refuses it');
  for (const mm of [null, {}, Object.assign({}, m, { file: '../x.bin' }), Object.assign({}, m, { sha256: 'ab' }), Object.assign({}, m, { version: '' })])
    assert.equal((await I.checkBuiltIn(I, mm, img)).ok, false, JSON.stringify(mm && mm.file));
  assert.equal(await I.checkBuiltIn(I, m, null).then(r => r.ok), false);
  assert.equal(I.manifestFile({ file: 'sub/FW.bin' }), null); assert.equal(I.manifestFile(m), 'FW-NEW.bin');
});
