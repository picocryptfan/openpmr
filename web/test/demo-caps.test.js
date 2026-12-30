'use strict';
// The demo radio's Keys and GPS answers, driven by frames as a link would send them. Made-up passphrase-free masters.
const test = require('node:test');
const assert = require('node:assert/strict');
const O = require('../oproto.js');
const K = require('../keys.js');
const { KeysPage } = require('../keys-ui.js');
const { DemoRadio } = require('../demo.js');
const T = O.T;

function link(opts) {
  const r = new DemoRadio(opts), dec = new O.Decoder(), got = [];
  let seq = 0;
  r.connect(b => { for (const fr of dec.feed(b, 0)) got.push({ type: fr.type, f: O.decodePayload(fr.type, fr.payload) }); });
  const send = (type, fields) => r.receive(O.encode(type, ++seq, fields), 0);
  const take = type => got.filter(g => g.type === type).map(g => g.f);
  // Poll every 5 ms, at most 5 s, until pred() holds; the failure names what never came.
  const until = async (pred, what) => {
    const end = Date.now() + 5000;
    while (!pred()) {
      if (Date.now() > end) assert.fail('timed out after 5 s waiting for ' + what);
      await new Promise(res => setTimeout(res, 5));
    }
  };
  send(T.HELLO, { major: O.VERSION.major, minor: O.VERSION.minor, max_payload: O.PAYLOAD_MAX, name: 'test' });
  send(T.CONTROL, { want: 1 }); r.operatorAccept();
  return { r, got, send, take, until };
}

test('the demo claims the crypt and hop caps', () => {
  const r = new DemoRadio();
  for (const c of [O.Cap.CRYPT, O.Cap.HOP]) assert.ok(r.caps & c);
});

test('a key set, a list, Crypt on and off, a clear: the Keys page works on the demo', async () => {
  const { r, take, send, until } = link();
  // Crypt is a Settings row: item 140, Crypt key 141, Hop 142
  const master = new Uint8Array(32).fill(7), id = await K.keyId(master);
  send(T.KEY_SET, { raw: K.keySetPayload(2, 'NET X', master) });
  await until(() => take(T.KEY_LIST).length >= 1, 'the KEY_LIST answer after KEY_SET');
  const lists = take(T.KEY_LIST);
  assert.equal(lists.length, 1);
  const parsed = K.keyListParse(lists[0].raw);
  assert.deepEqual(parsed.map(s => [s.present, s.net, s.id]), [[false, '', 0], [false, '', 0], [true, 'NET X', id], [false, '', 0]]);
  assert.ok(!JSON.stringify(r.keySlots).includes('7,7,7'), 'the master is not kept');
  send(T.KEY_LIST, {});
  assert.equal(take(T.KEY_LIST).length, 2);
  const CRYPT = 0x4000 + 619, SLOT = 0x4000 + 620, HOP = 0x4000 + 624;   // the radio's rows
  // Key slot 3, Crypt on: CRYPT_STATE carries the slot and its id
  send(T.SET_VALUE, { item: SLOT, value: 3 }); send(T.SET_VALUE, { item: CRYPT, value: 1 });
  let c = take(T.CRYPT_STATE).pop();
  assert.deepEqual([c.on, c.slot, c.id], [1, 2, id]);
  send(T.SET_VALUE, { item: CRYPT, value: 0 });
  assert.equal(take(T.CRYPT_STATE).pop().on, 0);
  send(T.SET_VALUE, { item: HOP, value: 1 });
  const h = take(T.HOP_STATE).pop();
  assert.deepEqual([h.on, h.rate, h.synced], [1, 5, 1]);
  send(T.KEY_CLEAR, { slot: 2 });
  assert.equal(K.keyListParse(take(T.KEY_LIST).pop().raw)[2].present, false);
  send(T.KEY_CLEAR, { slot: 9 });
  assert.equal(take(T.ERROR).pop().code, O.Err.BAD_VALUE);
});

test('KEY_SET is refused on a LAN link, a short payload and a listen-only link', async () => {
  const lan = link({ link: O.Link.LAN });
  lan.send(T.KEY_SET, { raw: K.keySetPayload(0, 'A', new Uint8Array(32)) });
  assert.equal(lan.take(T.ERROR).pop().code, O.Err.NOT_ON_LINK);
  const usb = link();
  usb.send(T.KEY_SET, { raw: Uint8Array.from([0, 0, 1, 2, 3]) });
  assert.equal(usb.take(T.ERROR).pop().code, O.Err.BAD_LENGTH);
  const listen = new DemoRadio(), got = [], dec = new O.Decoder();
  listen.connect(b => { for (const fr of dec.feed(b, 0)) got.push(fr.type); });
  listen.receive(O.encode(T.HELLO, 1, { major: O.VERSION.major, minor: O.VERSION.minor, max_payload: O.PAYLOAD_MAX, name: 't' }), 0);
  listen.receive(O.encode(T.KEY_CLEAR, 2, { slot: 0 }), 0);
  assert.ok(got.includes(T.ERROR));
});

test('KeysPage on the demo: set a key, see its id in the list', async () => {
  const { r, send, take, until } = link();
  const page = new KeysPage({ has: c => !!(r.caps & c), request: async (type, fields) => {
    const n = take(T.KEY_LIST).length; send(type, fields);
    await until(() => take(T.KEY_LIST).length > n, 'the KEY_LIST answer to the request');
    return take(T.KEY_LIST).pop();
  } }, { iterations: 1000 });
  assert.ok(page.available());
  const made = await page.make(1, 'DEMO', 'pass phrase');
  await page.send();
  assert.equal(page.rows()[1].present, true);
  assert.equal(page.rows()[1].id, made.id);
});
