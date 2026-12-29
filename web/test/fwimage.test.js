'use strict';
// web/fwimage.js: the image checks, the backups' verdicts, which are offered and kept, and the check of the firmware that
// came with the app. No device.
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

test('a bad image is refused, with make-update.py\'s reasons', () => {
  const cases = [
    [new Uint8Array(4), /too short/],
    [image(4096, { sp: 0x20010000 }), /stack pointer 0x20010000 outside/],
    [image(4096, { sp: 0x24100000 }), /stack pointer/],
    [image(4096, { reset: 0x08020198 }), /not a Thumb address/],
    [image(4096, { reset: 0x08030001 }), /outside the image/],
    [image(0x08140000 - 0x08020000 + 1), /past sector 9/],
  ];
  for (const [img, why] of cases) {
    assert.match(I.checkImage(img, 0x08140000).errs.join(';'), why);   // a limit given: here the end of sector 9
  }
  // the test images: the page's copy of the list is tools/test-images.txt, and each is refused by its text alone
  const list = require('node:fs').readFileSync(require('node:path').join(__dirname, '../../tools/test-images.txt'), 'utf8')
    .split('\n').filter(l => l && l[0] !== '#').map(l => l.split('\t'));
  assert.ok(list.length >= 4);
  assert.deepEqual(I.TEST_IMAGES, list);
  for (const [text, what] of list) {
    const img = image(4096); img.set(Buffer.from(text), 2001);
    assert.deepEqual(I.checkImage(img).errs, ['this is ' + what]);
    img[2001] = 0x70;
    assert.equal(I.checkImage(img).ok, true);
  }
  const ok = I.checkImage(image(1000));
  assert.ok(ok.ok); assert.equal(ok.padded.length, 1024); assert.equal(ok.padded[1000], 0xFF);
  assert.equal(I.checkImage(image(0x08140000 - 0x08020000)).ok, true);
});

test('a backup\'s file name carries the UTC time; the store in memory keeps a backup and the mark', async () => {
  assert.equal(I.backupName(new Date(Date.UTC(2026, 11, 3, 18, 5, 9, 250))), 'pmr171-backup-20261203T180509Z.bin');
  const s = I.memoryStore();
  await s.add({ name: 'a', bytes: new Uint8Array(4) });
  assert.equal((await s.all()).length, 1);
  await s.setMark({ time: 1 }); assert.deepEqual(await s.getMark(), { time: 1 });
  await s.clearMark(); assert.equal(await s.getMark(), null);
});

test('dfu-web-2: each backup gets a verdict from the image checks; one read after an unfinished write is never startable', () => {
  const nine = I.APP_END - I.APP_BASE, old = image(nine);
  old.fill(7, 0, 8);
  assert.equal(I.backupVerdict(old).bootable, false);                 // no vector table in it
  const good = new Uint8Array(nine).fill(0xFF); good.set(image(8192));
  assert.deepEqual(I.backupVerdict(good), { bootable: true, why: 'holds a startable image' });
  assert.equal(I.backupVerdict(good, true).bootable, false);
  const erased = good.slice(); erased.fill(0xFF, 0, 1024);
  assert.match(I.backupVerdict(erased).why, /vector table is erased/);
  assert.equal(I.backupVerdict(good.subarray(1)).bootable, false);
});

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

test('the built-in firmware is checked against its manifest, then as any image', async () => {
  const img = image(0x20000 + 3000);
  const m = { name: 'OpenPMR', version: '1.0-beta1', file: 'FW-NEW.bin', size: img.length, sha256: await I.sha256(img) };
  const good = await I.checkBuiltIn(m, img);
  assert.ok(good.ok, good.errs.join(' ')); assert.equal(good.label, 'OpenPMR 1.0-beta1'); assert.ok(good.img.length >= img.length);
  const short = await I.checkBuiltIn(m, img.subarray(0, 100));
  assert.equal(short.ok, false); assert.match(short.errs[0], /100 bytes, not the/);
  const bent = img.slice(); bent[5000] ^= 1;
  const bad = await I.checkBuiltIn(m, bent);
  assert.equal(bad.ok, false); assert.match(bad.errs[0], /damaged/); assert.equal(bad.img, null);
  const noThumb = image(4096, { reset: 0x08020198 });
  const nt = await I.checkBuiltIn(Object.assign({}, m, { size: noThumb.length, sha256: await I.sha256(noThumb) }), noThumb);
  assert.equal(nt.ok, false); assert.ok(nt.errs.length > 0, 'the image check refuses it');
  for (const mm of [null, {}, Object.assign({}, m, { file: '../x.bin' }), Object.assign({}, m, { sha256: 'ab' }), Object.assign({}, m, { version: '' })])
    assert.equal((await I.checkBuiltIn(mm, img)).ok, false, JSON.stringify(mm && mm.file));
  assert.equal(await I.checkBuiltIn(m, null).then(r => r.ok), false);
  assert.equal(I.manifestFile({ file: 'sub/FW.bin' }), null); assert.equal(I.manifestFile(m), 'FW-NEW.bin');
});
