'use strict';
// A firmware file cut short (web-1-0): every way in refuses it before anything is erased. A made-up image with the
// record firmware/imgsum/imgsum.h describes. No radio.
const test = require('node:test');
const assert = require('node:assert/strict');
const I = require('../fwimage.js');

const BASE = I.APP_BASE, LEN = 0xE0000 + 0x49000;   // past bank 2's start, as a release
function image(record) {
  const b = new Uint8Array(LEN).fill(0x5A), dv = new DataView(b.buffer);
  dv.setUint32(0, 0x24080000, true); dv.setUint32(4, BASE + 0x301, true);
  dv.setUint32(28, 0x4D504F00 | 1 << 6, true);   // the model mark: PMR-171
  if (record) {
    b.set(Buffer.from('OPMIMSUM'), 0x298);
    [BASE, BASE + 0x80000, 0x08100000, BASE + LEN].forEach((v, k) => dv.setUint32(0x2A0 + 4 * k, v, true));
  }
  dv.setUint32(LEN - 4, 0xDEADBEEF, true);
  return b;
}
const CUTS = { '1 byte': 1, 'one flash word': 32, 'a sector': I.SECTOR, 'half': LEN / 2 };

test('a whole file passes', () => {
  const c = I.checkFile(image(true));
  assert.deepEqual(c.errs, []);
  assert.equal(I.cutShort(c.padded), '', 'and the padded copy the cable sends passes its second look');
});

test('a file short by any amount is refused: the page\'s checks, for the cable, DFU and the stick', () => {
  for (const [name, n] of Object.entries(CUTS)) {
    const b = image(true).subarray(0, LEN - n);
    for (const c of [I.checkFile(b), I.checkImage(b)]) {
      assert.equal(c.ok, false, name);
      assert.ok(c.errs.some(e => /^the download is incomplete: the file has \d+ of the \d+ bytes/.test(e)), name + ': ' + c.errs.join('; '));
    }
  }
});

test('a file with no record is judged as before', () => {
  for (const n of [0, ...Object.values(CUTS)]) {
    const b = image(false).subarray(0, LEN - n);
    assert.equal(I.cutShort(b), '');
    assert.equal(I.checkImage(b).ok, true, 'short by ' + n);
  }
});
