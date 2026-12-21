'use strict';
// The tuner memory list and clear (tuner-mem-ui.js) over a stub radio that encodes and decodes each message
// through oproto.js and keeps 24 slots as firmware/tuner's store does. Made-up matches; no radio.
const test = require('node:test');
const assert = require('node:assert/strict');
const O = require('../oproto.js');
const { listParse, errorWords, TunerMemPage, CAP_TUNER, ALL } = require('../tuner-mem-ui.js');
const T = O.T;

function stub() {
  const slots = new Array(24).fill(null), sent = [];
  slots[3] = { flags: 1, band: 5, side: 1, l: 0x05, c: 0x06, hz: 14100000, swr: 130 };
  slots[20] = { flags: 3, band: 1, side: 0, l: 0x03, c: 0x04, hz: 0, swr: 120 };
  const list = () => {
    const b = [24];
    for (const s of slots) {
      if (!s) { b.push(0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0); continue; }
      b.push(s.flags, s.band, s.side, s.l, s.c, s.hz & 0xFF, s.hz >> 8 & 0xFF, s.hz >> 16 & 0xFF, s.hz >>> 24, s.swr & 0xFF, s.swr >> 8);
    }
    return { raw: Uint8Array.from(b) };
  };
  return {
    slots, sent, caps: CAP_TUNER, refuse: 0,
    has(cap) { return !!(this.caps & cap); },
    async request(type, fields, replies) {
      const bytes = O.encodePayload(type, fields);
      sent.push({ type, bytes: Uint8Array.from(bytes) });
      const f = O.decodePayload(type, bytes);
      assert.deepEqual(replies, [T.TUNER_MEM]);
      if (type === T.TUNER_MEM) { assert.equal(bytes.length, 0); return list(); }
      assert.equal(type, T.TUNER_MEM_CLEAR);
      if (this.refuse) throw Object.assign(new Error('refused'), { code: 7, detail: this.refuse });
      if (f.slot === ALL) slots.fill(null); else slots[f.slot] = null;
      return list();
    },
  };
}

test('the ids and the clear needs control', () => {
  assert.equal(T.TUNER_MEM, 0xA7);
  assert.equal(T.TUNER_MEM_CLEAR, 0xAF);
  assert.deepEqual(Array.from(O.encodePayload(T.TUNER_MEM_CLEAR, { slot: 0xFF })), [0xFF]);
});

test('the list reads the saved matches, a carried-over one anywhere on its band', async () => {
  const p = new TunerMemPage(stub());
  assert.ok(p.available());
  await p.refresh();
  assert.deepEqual(p.rows(), [
    { slot: 3, band: '20 m', freq: '14100.0 kHz', side: '1', l: '00000101', c: '00000110', swr: '1.30' },
    { slot: 20, band: '80 m', freq: 'anywhere on the band', side: '0', l: '00000011', c: '00000100', swr: '1.20' },
  ]);
});

test('a list that does not read is refused', () => {
  assert.equal(listParse(Uint8Array.from([1, 0, 0])), null);
  assert.equal(listParse(Uint8Array.from([25])), null);
  assert.equal(listParse(Uint8Array.from([1, 1, 12, 0, 0, 0, 0, 0, 0, 0, 0, 0])), null);
  assert.equal(listParse(Uint8Array.from([1, 4, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0])), null);
  assert.deepEqual(listParse(Uint8Array.from([0])), []);
});

test('clear one asks first, then sends that slot', async () => {
  const s = stub(), p = new TunerMemPage(s);
  await p.refresh();
  await assert.rejects(p.confirmClear(3), /Clear first/);
  assert.match(p.askClear(3), /slot 4 \(20 m, 14100\.0 kHz\)\? Press Confirm/);
  assert.equal(await p.confirmClear(3), 'Cleared slot 4.');
  assert.deepEqual(Array.from(s.sent.at(-1).bytes), [3]);
  assert.deepEqual(p.rows().map(r => r.slot), [20]);
});

test('clear all asks first, then sends 0xFF', async () => {
  const s = stub(), p = new TunerMemPage(s);
  await p.refresh();
  assert.match(p.askClear(ALL), /Clear every saved match/);
  p.cancelClear();
  await assert.rejects(p.confirmClear(ALL), /Clear first/);
  p.askClear(ALL);
  assert.equal(await p.confirmClear(ALL), 'Cleared all saved matches.');
  assert.deepEqual(Array.from(s.sent.at(-1).bytes), [0xFF]);
  assert.deepEqual(p.rows(), []);
});

test('a clear refused while keyed or tuning keeps the list and says why', async () => {
  for (const [detail, words] of [[1, /transmitting/], [2, /tuning/], [3, /no tuner/]]) {
    const s = stub(), p = new TunerMemPage(s);
    await p.refresh();
    s.refuse = detail;
    p.askClear(ALL);
    const e = await p.confirmClear(ALL).catch(x => x);
    assert.match(errorWords(e), words);
    assert.equal(p.rows().length, 2);
  }
  assert.match(errorWords({ code: 4 }), /needs control/);
});

test('hidden without the tuner cap', () => {
  const s = stub(); s.caps = 0;
  assert.equal(new TunerMemPage(s).available(), false);
});
