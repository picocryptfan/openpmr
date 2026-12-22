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
  const tick = async () => { await new Promise(res => setTimeout(res, 20)); };
  send(T.HELLO, { major: O.VERSION.major, minor: O.VERSION.minor, max_payload: O.PAYLOAD_MAX, name: 'test' });
  send(T.CONTROL, { want: 1 }); r.operatorAccept();
  return { r, got, send, take, tick };
}

test('the demo claims the crypt and hop caps', () => {
  const r = new DemoRadio();
  for (const c of [O.Cap.CRYPT, O.Cap.HOP]) assert.ok(r.caps & c);
});

test('a key set, a list, Crypt on and off, a clear: the Keys page works on the demo', async () => {
  const { r, take, send, tick } = link();
  // Crypt is a Settings row: item 140, Crypt key 141, Hop 142
  const master = new Uint8Array(32).fill(7), id = await K.keyId(master);
  send(T.KEY_SET, { raw: K.keySetPayload(2, 'NET X', master) });
  for (let i = 0; i < 500 && take(T.KEY_LIST).length === 0; i++) await tick();   // the key id comes from the thread pool: wait for the list, not a fixed 20 ms
  const lists = take(T.KEY_LIST);
  assert.equal(lists.length, 1);
  const parsed = K.keyListParse(lists[0].raw);
  assert.deepEqual(parsed.map(s => [s.present, s.net, s.id]), [[false, '', 0], [false, '', 0], [true, 'NET X', id], [false, '', 0]]);
  assert.ok(!JSON.stringify(r.keySlots).includes('7,7,7'), 'the master is not kept');
  send(T.KEY_LIST, {});
  assert.equal(take(T.KEY_LIST).length, 2);
  // Crypt key 3, Crypt on: CRYPT_STATE carries the slot and its id
  send(T.SET_VALUE, { item: 141, value: 3 }); send(T.SET_VALUE, { item: 140, value: 1 });
  let c = take(T.CRYPT_STATE).pop();
  assert.deepEqual([c.on, c.slot, c.id], [1, 2, id]);
  send(T.SET_VALUE, { item: 140, value: 0 });
  assert.equal(take(T.CRYPT_STATE).pop().on, 0);
  send(T.SET_VALUE, { item: 142, value: 1 });
  const h = take(T.HOP_STATE).pop();
  assert.deepEqual([h.on, h.rate, h.synced], [1, 10, 1]);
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
  const { r, send, take, tick } = link();
  const page = new KeysPage({ has: c => !!(r.caps & c), request: async (type, fields) => {
    const n = take(T.KEY_LIST).length; send(type, fields);
    for (let i = 0; i < 50 && take(T.KEY_LIST).length === n; i++) await tick();
    return take(T.KEY_LIST).pop();
  } }, { iterations: 1000 });
  assert.ok(page.available());
  const made = await page.make(1, 'DEMO', 'pass phrase');
  await page.send();
  assert.equal(page.rows()[1].present, true);
  assert.equal(page.rows()[1].id, made.id);
});
