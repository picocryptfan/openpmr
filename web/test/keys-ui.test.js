'use strict';
// The Keys page's logic (keys-ui.js KeysPage) over a stub radio that encodes and decodes each message through
// oproto.js and keeps four slots as firmware/keyslot does. Made-up passphrases and net names; no radio.
const test = require('node:test');
const assert = require('node:assert/strict');
const O = require('../oproto.js');
const K = require('../keys.js');
const { KeysPage, errorWords } = require('../keys-ui.js');
const T = O.T;
const ITER = 1000; // fast; the id is checked against keys.js at the same count

function stub(opts) {
  const slots = [null, null, null, null], sent = [];
  const err = code => Object.assign(new Error('refused ' + code), { code });
  const list = () => {
    const parts = [4];
    for (const s of slots) {
      if (!s) { parts.push(0, 0, 0, 0); continue; }
      parts.push(1, s.id & 0xFF, s.id >> 8, s.net.length, ...Buffer.from(s.net));
    }
    return { raw: Uint8Array.from(parts) };
  };
  return {
    slots, sent, caps: K.CAP_CRYPT, link: (opts && opts.link) || 'usb', sending: false,
    has(cap) { return !!(this.caps & cap); },
    async request(type, fields, replies) {
      const bytes = O.encodePayload(type, fields);
      sent.push({ type, bytes: Uint8Array.from(bytes) });
      const f = O.decodePayload(type, bytes);
      assert.deepEqual(replies, [T.KEY_LIST]);
      if (type === T.KEY_LIST) return O.decodePayload(T.KEY_LIST, O.encodePayload(T.KEY_LIST, list()));
      if (this.sending) throw err(7);
      if (type === T.KEY_SET) {
        if (this.link !== 'usb') throw err(15);
        const p = f.raw, n = p[1], net = Buffer.from(p.subarray(2, 2 + n)).toString(), master = p.subarray(2 + n);
        assert.equal(master.length, 32);
        slots[p[0]] = { net, id: await K.keyId(master) };
      } else if (type === T.KEY_CLEAR) {
        if (f.slot === 0xFF) slots.fill(null); else slots[f.slot] = null;
      }
      return O.decodePayload(T.KEY_LIST, O.encodePayload(T.KEY_LIST, list()));
    },
  };
}
const has = (hay, needle) => Buffer.from(hay).includes(Buffer.from(needle));

test('shown only with the crypt cap; four empty slots read from KEY_LIST', async () => {
  const s = stub(), page = new KeysPage(s, { iterations: ITER });
  assert.ok(page.available());
  s.caps = 0; assert.ok(!page.available()); s.caps = K.CAP_CRYPT;
  await page.refresh();
  assert.deepEqual(page.rows().map(r => r.present), [false, false, false, false]);
  assert.equal(s.sent[0].type, T.KEY_LIST); assert.equal(s.sent[0].bytes.length, 0);
});

test('the id is shown before sending, KEY_SET then holds it, and the passphrase never leaves', async () => {
  const s = stub(), page = new KeysPage(s, { iterations: ITER });
  const m = await page.make(1, 'TESTNET', 'made up words');
  const want = K.idText(await K.keyId(await K.deriveMaster('made up words', 'TESTNET', ITER)));
  assert.equal(m.id, want);
  assert.match(m.text, new RegExp('Key id ' + want + ' for slot 2, net TESTNET'));
  assert.equal(s.sent.length, 0, 'nothing sent before Send');
  const master = page.pending.master;
  const row = await page.send();
  assert.deepEqual(row, { slot: 1, present: true, net: 'TESTNET', id: want });
  assert.ok(master.every(b => b === 0), 'the master is wiped once sent');
  assert.equal(page.pending, null);
  assert.ok(!s.sent.some(x => has(x.bytes, 'made up words')), 'the passphrase is in no message');
  await assert.rejects(page.send(), /Make a key first/);
});

test('a dropped key is wiped and sends nothing', async () => {
  const s = stub(), page = new KeysPage(s, { iterations: ITER });
  await page.make(0, '', 'other made up words');
  const master = page.pending.master;
  page.drop();
  assert.ok(master.every(b => b === 0));
  assert.equal(s.sent.length, 0);
  await assert.rejects(page.make(0, '', ''), /Type a passphrase/);
  await assert.rejects(page.make(4, 'X', 'abc'), /slot from 1 to 4/);
});

test('ERROR 7 while sending and ERROR 15 on another link, in plain words, and the master still wiped', async () => {
  const s = stub(), page = new KeysPage(s, { iterations: ITER });
  await page.make(0, 'NET1', 'made up');
  const master = page.pending.master;
  s.sending = true;
  const e7 = await page.send().catch(e => e);
  assert.equal(e7.code, 7);
  assert.match(errorWords(e7), /sending.*back on receive/);
  assert.ok(master.every(b => b === 0));
  s.sending = false; s.link = 'lan';
  await page.make(0, 'NET1', 'made up');
  const e15 = await page.send().catch(e => e);
  assert.equal(e15.code, 15);
  assert.match(errorWords(e15), /USB or Bluetooth only/);
  assert.equal(page.rows()[0].present, false);
  assert.match(errorWords({ code: 4 }), /needs control/);
  assert.match(errorWords(new Error('The link dropped.')), /The link dropped/);
});

test('clear asks first: a confirm without the ask, or after another action, sends nothing', async () => {
  const s = stub(), page = new KeysPage(s, { iterations: ITER });
  await page.make(2, 'NET3', 'made up');
  await page.send();
  const n = s.sent.length;
  await assert.rejects(page.confirmClear(2), /Press Clear first/);
  assert.match(page.askClear(2), /Clear slot 3 \(NET3, id [0-9A-F]{4}\)\? Press Confirm/);
  page.cancelClear();
  await assert.rejects(page.confirmClear(2), /Press Clear first/);
  page.askClear(2);
  await page.make(0, 'NET1', 'made up'); page.drop(); // another action cancels the ask
  await assert.rejects(page.confirmClear(2), /Press Clear first/);
  page.askClear(1);
  await assert.rejects(page.confirmClear(2), /Press Clear first/, 'the confirm is for the slot asked');
  assert.equal(s.sent.length, n);
  page.askClear(2);
  assert.equal(await page.confirmClear(2), 'Cleared slot 3.');
  assert.deepEqual([...s.sent.at(-1).bytes], [2]);
  assert.equal(page.rows()[2].present, false);
});

test('clear all sends slot 0xFF after its confirm', async () => {
  const s = stub(), page = new KeysPage(s, { iterations: ITER });
  for (const i of [0, 3]) { await page.make(i, 'N' + i, 'made up ' + i); await page.send(); }
  assert.match(page.askClear(K.KEY_ALL), /Clear all four slots\?/);
  assert.equal(await page.confirmClear(K.KEY_ALL), 'Cleared all four slots.');
  assert.deepEqual([...s.sent.at(-1).bytes], [0xFF]);
  assert.deepEqual(page.rows().map(r => r.present), [false, false, false, false]);
});

test('a KEY_LIST that does not read is an error, and the oproto table knows the three', () => {
  const page = new KeysPage(stub());
  assert.throws(() => page.take({ raw: Uint8Array.of(5) }), /did not read/);
  assert.equal(O.NAMES[0xA0], 'KEY_LIST'); assert.equal(O.NAMES[0xA1], 'KEY_SET'); assert.equal(O.NAMES[0xA2], 'KEY_CLEAR');
  assert.equal(O.Cap.CRYPT, K.CAP_CRYPT);
  assert.equal(O.ERRORS[15].startsWith('not on this link'), true);
});
