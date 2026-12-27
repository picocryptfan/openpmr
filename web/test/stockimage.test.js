// stockimage.js: which file the page takes as the stock firmware of the connected radio. Made-up images only: the
// repository holds no stock bytes, so the known list here is built from the test's own images.
'use strict';
const test = require('node:test');
const assert = require('node:assert/strict');
const crypto = require('node:crypto');
const I = require('../fwimage.js');
const K = require('../stockimage.js');

const SECTOR = I.SECTOR, SIZE = 1134380;          // the size of the largest maker's file measured (made-up bytes here)
function image(n, seed, o = {}) {
  const b = new Uint8Array(n);
  let x = seed * 2654435761 + 1;
  for (let i = 8; i < n; i++) { x ^= x << 13; x ^= x >>> 17; x ^= x << 5; b[i] = x & 0xFF; }
  const dv = new DataView(b.buffer);
  dv.setUint32(0, o.sp || 0x2407FFF8, true); dv.setUint32(4, o.reset || I.APP_BASE + 0x103C9, true);
  b[n - 1] = 0x5A;                                 // ends with data, as the maker's files do
  return b;
}
const hex = b => crypto.createHash('sha256').update(b).digest('hex');
const A = image(SIZE, 1), B = image(SIZE, 2), C = image(SIZE - 8, 3);
const MINE = 7, OTHER = 3;
const known = [
  { model: MINE, name: 'the test stock 1.0', size: A.length, sha256: hex(A) },
  { model: OTHER, name: 'the other model\'s test stock', size: B.length, sha256: hex(B).toUpperCase() },
  { model: MINE, name: 'the test stock 0.9', size: C.length, sha256: hex(C) },
];
const radio = { model: MINE };
const pad32 = b => { const p = new Uint8Array(Math.ceil(b.length / 32) * 32).fill(0xFF); p.set(b); return p; };

test('the maker\'s file for this model: taken whole, padded with 0xFF to 32, the model stated, the variant not', async () => {
  for (const [file, name] of [[A, 'the test stock 1.0'], [C, 'the test stock 0.9']]) {
    const r = await K.recognise(file, radio, { known });
    assert.ok(r.ok, r.why); assert.equal(r.form, 'file'); assert.equal(r.name, name);
    assert.ok(Buffer.compare(r.image, pad32(file)) === 0, 'the same bytes');
    assert.equal(r.model, MINE); assert.equal(r.variant, 0xFF);
    assert.ok(I.checkImage(r.image).ok && I.checkImage(r.image).info.lastSector === 9);
  }
});

test('a whole 2 MB flash read and a copy of sectors 1-9: cut to the maker\'s file, not what the stick left after it', async () => {
  const dump = new Uint8Array(K.DUMP).fill(0xFF);
  dump.fill(0x11, 0, SECTOR);                                          // sector 0: the bootloader (made up)
  dump.set(A, SECTOR);
  dump.fill(0x33, SECTOR + A.length, SECTOR + A.length + 20);          // stale bytes in the stick's last word
  dump.fill(0x44, 10 * SECTOR, 12 * SECTOR);                           // OpenPMR's store, left in 10-11
  dump.fill(0x55, 14 * SECTOR, 16 * SECTOR);                           // the unit's sectors 14-15
  const d = await K.recognise(dump, radio, { known });
  assert.ok(d.ok, d.why); assert.equal(d.form, 'dump'); assert.ok(Buffer.compare(d.image, pad32(A)) === 0, 'the same bytes');
  const area = dump.slice(SECTOR, 10 * SECTOR);
  assert.equal(area.length, K.AREA);
  const a = await K.recognise(area, radio, { known });
  assert.ok(a.ok, a.why); assert.equal(a.form, 'area'); assert.ok(Buffer.compare(a.image, pad32(A)) === 0, 'the same bytes');
});

test('refused: another model\'s file, an unknown or changed file, a cut file, a file past sector 9, no radio, empty', async () => {
  const no = async (bytes, re, r = radio, k = known) => {
    const x = await K.recognise(bytes, r, { known: k });
    assert.equal(x.ok, false); assert.match(x.why, re); assert.equal(x.image, undefined);
  };
  await no(B, /for another model of radio/);
  await no(B, /the model the radio reports: model \d+, its model setting/);
  const changed = A.slice(); changed[500000] ^= 1;
  await no(changed, /doesn't know this file/);
  await no(A.subarray(0, SIZE - 32), /doesn't know this file/);
  await no(new Uint8Array(K.AREA + 1).fill(0), /more than sectors 1-9 hold/);
  await no(A, /Connect the radio first/, null);
  await no(A, /Connect the radio first/, {});
  await no(new Uint8Array(0), /empty/);
  const bad = image(4000, 9, { reset: I.APP_BASE + 0x400 });           // an even reset vector: not a startable image
  await no(bad, /isn't a firmware image/);
  await no(bad, /fails the image checks/, radio, [{ model: MINE, name: 'a bad entry', size: bad.length, sha256: hex(bad) }]);
});

test('the shipped list: frozen, the PMR-171\'s V3.7.6, V3.7.2 and V3.7.7 by size and hash only; a made-up file of that size refused', async () => {
  assert.ok(Object.isFrozen(K.KNOWN)); assert.deepEqual(K.checkKnown(K.KNOWN), []);
  assert.deepEqual(K.KNOWN.map(k => [k.model, k.name, k.size]), [[6, 'PMR-171 V3.7.6', 1134380], [6, 'PMR-171 V3.7.2', 1127552],
    [6, 'PMR-171 V3.7.7', 1369200]]);
  for (const k of K.KNOWN) assert.ok(Object.isFrozen(k) && k.size <= K.stockEnd(k.model) - 0x08020000);
  const D = image(1134380, 9);                     // well formed, V3.7.6's size, not its bytes
  const r = await K.recognise(D, { model: 6 });
  assert.equal(r.ok, false); assert.match(r.why, /doesn't know this file/);
  assert.equal(await K.match(D), null);
  const e = await K.recognise(A, radio, { known: [] });   // an empty list still refuses everything
  assert.equal(e.ok, false); assert.match(e.why, /doesn't list any stock firmware files yet/);
});

test('an unknown file is refused with no way around it: no option, no second confirm; a known one is taken', async () => {
  const D = image(SIZE, 4);                        // well formed, not listed
  for (const o of [{}, { force: true }, { override: true }, { confirm: true }, { allowUnknown: true, second: true }]) {
    const r = await K.recognise(D, radio, Object.assign({ known }, o));
    assert.equal(r.ok, false); assert.match(r.why, /doesn't know this file/); assert.equal(r.image, undefined);
  }
  assert.deepEqual(Object.keys(K).filter(n => /force|override|confirm|unknown|allow/i.test(n)), []);
  const ok = await K.recognise(A, radio, { known });
  assert.equal(ok.ok, true); assert.equal(ok.name, 'the test stock 1.0');
});

test('the list\'s own check: KNOWN passes; a bad size, hash, model, name or a hash twice is named', () => {
  assert.deepEqual(K.checkKnown(K.KNOWN), []);
  const good = { model: MINE, name: 'x', size: A.length, sha256: hex(A) };
  assert.deepEqual(K.checkKnown([good]), []);
  const errs = K.checkKnown([Object.assign({}, good, { size: 7 }), Object.assign({}, good, { size: K.AREA + 1, sha256: hex(B) }),
    Object.assign({}, good, { sha256: hex(C).toUpperCase() }), Object.assign({}, good, { model: 256, sha256: hex(C) }),
    Object.assign({}, good, { name: '', sha256: hex(new Uint8Array(9)) }), good, null]);
  for (const w of ['entry 0: size', 'entry 1: size', 'entry 2: sha256', 'entry 3: model', 'entry 4: name', 'entry 5: sha256 listed twice',
    'entry 6: size', 'entry 6: sha256', 'entry 6: model', 'entry 6: name']) assert.ok(errs.includes(w), w + ' in ' + errs);
});

test('match: a listed release in its file, padded, a copy of sectors 1-9 or a whole flash read, for any model; else null', async () => {
  assert.equal((await K.match(A, { known })).name, 'the test stock 1.0');
  assert.equal((await K.match(pad32(B), { known })).name, 'the other model\'s test stock');
  const area = new Uint8Array(K.AREA).fill(0xFF); area.set(C);
  assert.equal((await K.match(area, { known })).name, 'the test stock 0.9');
  const dump = new Uint8Array(K.DUMP).fill(0xFF); dump.set(A, I.APP_BASE - I.FLASH);
  assert.equal((await K.match(dump, { known })).name, 'the test stock 1.0');
  assert.equal(await K.match(image(SIZE, 4), { known }), null);
  assert.equal(await K.match(A), null, 'the shipped list is empty');
  assert.equal(await K.match(A.subarray(0, 100), { known }), null);
});

test('a file past sector 9 (the size of the V3.7.7 file) is refused with the stick named', async () => {
  const r = await K.recognise(image(1369200, 5), radio, { known });
  assert.equal(r.ok, false); assert.match(r.why, /sectors 1-9/); assert.match(r.why, /USB stick/);   // model 7: no row
});

test('V3.7.7\'s size on the PMR-171: recognised as the file and in a flash read, to sector 11; past it refused', async () => {
  const V = image(1369200, 9), k6 = [{ model: 6, name: 'the test 3.7.7', size: V.length, sha256: hex(V) }], pmr = { model: 6 };
  const r = await K.recognise(V, pmr, { known: k6 });
  assert.equal(r.ok, true, r.why); assert.equal(r.form, 'file'); assert.equal(r.name, 'the test 3.7.7');
  assert.equal(r.image.length, 1369216); assert.deepEqual(r.image.subarray(0, V.length), V);
  const dump = new Uint8Array(K.DUMP).fill(0xFF); dump.set(V, I.APP_BASE - I.FLASH);
  const d = await K.recognise(dump, pmr, { known: k6 });
  assert.equal(d.ok, true, d.why); assert.equal(d.form, 'dump');
  assert.equal((await K.match(dump, { known: k6 })).name, 'the test 3.7.7');
  const area = new Uint8Array(0x160000).fill(0xFF); area.set(V);
  assert.equal((await K.recognise(area, pmr, { known: k6 })).form, 'area');
  const big = await K.recognise(image(0x160000 + 32, 9), pmr, { known: k6 });
  assert.equal(big.ok, false); assert.equal(big.form, 'big'); assert.match(big.why, /sectors 1-11/);
  const other = await K.recognise(V, { model: 7 }, { known: k6 });   // no row: 1-9, so too big for this radio
  assert.equal(other.ok, false); assert.equal(other.form, 'big');
});

test('stock mode reaches its model\'s last sector, 11 for the PMR-171: checkImage by stockEnd, the list checked by its model\'s row', () => {
  const I = require('../fwimage.js');
  const D = image(1369200, 3);                     // V3.7.7's size, made up: to sector 11
  assert.equal(I.checkImage(D, I.APP_END).ok, false);   // to sector 9 where a caller says so
  assert.equal(I.checkImage(D, K.stockEnd(6)).ok, true);
  assert.equal(K.stockEnd(6), 0x08180000); assert.equal(K.stockEnd(7), I.APP_END);
  assert.equal(I.checkImage(image(0x160000 + 32, 3), K.stockEnd(6)).ok, false);   // past sector 11
  const big = { model: 6, name: 'x', size: 0x160000 + 1, sha256: 'a'.repeat(64) };
  assert.deepEqual(K.checkKnown([big]), ['entry 0: size']);
  assert.deepEqual(K.checkKnown([Object.assign({}, big, { size: 1369200 })]), []);
  assert.deepEqual(K.checkKnown([Object.assign({}, big, { model: 7, size: 1369200 })]), ['entry 0: size']);   // no row: 1-9
});
