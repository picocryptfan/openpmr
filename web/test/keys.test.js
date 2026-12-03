'use strict';
const test = require('node:test');
const assert = require('node:assert/strict');
const fs = require('node:fs');
const path = require('node:path');
const K = require('../keys.js');

const hex = h => Uint8Array.from(h.match(/../g) || [], b => parseInt(b, 16));
const toHex = b => Buffer.from(b).toString('hex');
// one JSON object a line; lines that aren't one (a header, brackets) are skipped
const VECTORS = fs.readFileSync(path.join(__dirname, '../../firmware/test/vectors/crypt.json'), 'utf8')
  .split('\n').map(l => l.trim().replace(/,$/, '')).filter(l => l.startsWith('{') && l.endsWith('}'))
  .map(l => JSON.parse(l)).filter(v => v.kind === 'master');

test('crypt.json has the key scheme vectors', () => assert.ok(VECTORS.length >= 2));

for (const v of VECTORS) {
  test(`master, sub-keys and id as the C gives them (net "${Buffer.from(hex(v.net)).toString()}")`, async () => {
    const m = await K.deriveMaster(hex(v.pass), hex(v.net));
    assert.equal(toHex(m), v.master);
    for (const label of K.LABELS) if (typeof v[label] === 'string' && v[label].length === 64)
      assert.equal(toHex(await K.subkey(m, label)), v[label], label);
    const id = await K.keyId(m);
    const want = v.key_id !== undefined ? v.key_id : (typeof v.id === 'string' && v.id.length === 4 ? v.id : v.id.slice(0, 4));
    assert.equal(K.idText(id), String(typeof want === 'number' ? K.idText(want) : want).toUpperCase());
  });
}

test('one character changed gives another id', async () => {
  const v = VECTORS[0], p = hex(v.pass);
  p[0] ^= 0x01;
  const m = await K.deriveMaster(p, hex(v.net));
  assert.notEqual(toHex(m), v.master);
  assert.notEqual(K.idText(await K.keyId(m)), K.idText(await K.keyId(hex(v.master))));
});

test('KEY_SET payload and refusals', () => {
  const master = Uint8Array.from({ length: 32 }, (_, i) => i + 1);
  const p = K.keySetPayload(3, 'TEST', master);
  assert.deepEqual([...p.subarray(0, 6)], [3, 4, 0x54, 0x45, 0x53, 0x54]);
  assert.equal(p.length, 38);
  assert.deepEqual([...p.subarray(6)], [...master]);
  assert.throws(() => K.keySetPayload(4, 'TEST', master));
  assert.throws(() => K.keySetPayload(0, 'THIRTEEN CHRS', master));
  assert.throws(() => K.keySetPayload(0, 'A\nB', master));
  assert.throws(() => K.keySetPayload(0, '', master.subarray(1)));
  return assert.rejects(K.deriveMaster('', 'NET'));
});

test('KEY_LIST from the radio', () => {
  const p = Uint8Array.from([2, 1, 0x2A, 0x3F, 4, 0x54, 0x45, 0x53, 0x54, 0, 0, 0, 0]);
  assert.deepEqual(K.keyListParse(p), [{ slot: 0, present: true, id: 0x3F2A, net: 'TEST' }, { slot: 1, present: false, id: 0, net: '' }]);
  assert.equal(K.keyListParse(p.subarray(0, 12)), null);
  assert.equal(K.keyListParse(Uint8Array.from([5])), null);
});
