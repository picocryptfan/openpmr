'use strict';
// The demo radio's GPS answers, driven by frames as a link would send them. Made-up passphrase-free masters.
const test = require('node:test');
const assert = require('node:assert/strict');
const O = require('../oproto.js');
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

test('GPS: SUBSCRIBE on stream 6 gets a fix each second, a rate 0 one fix; made-up spot in open sea', () => {
  const { r, send, take } = link();
  send(T.SUBSCRIBE, { stream: O.Stream.GPS, rate: 1, points: 0 });
  assert.equal(take(T.SUBSCRIBED).pop().rate, 1);
  r.tick(0); r.tick(1000); r.tick(2100);
  const fixes = take(T.GPS);
  assert.ok(fixes.length >= 2);
  const f = fixes[0];
  assert.deepEqual([f.fix, f.flags, f.lat_e7, f.lon_e7, f.grid], [1, 0x3F, 305000000, -406000000, 'GM90qm80']);
  assert.ok(f.sats >= 7 && f.sats <= 10);
  const a = r.gpsFix(1000), b = r.gpsFix(61000);
  assert.equal(b.utc_ms - a.utc_ms, 60000);
  const one = link();
  one.send(T.SUBSCRIBE, { stream: O.Stream.GPS, rate: 0, points: 0 });
  assert.equal(one.take(T.GPS).length, 1);
  one.r.tick(0); one.r.tick(5000);
  assert.equal(one.take(T.GPS).length, 1, 'rate 0 stops the stream');
});

test('the demo claims the GPS cap', () => { assert.ok(new DemoRadio().caps & O.Cap.GPS); });
