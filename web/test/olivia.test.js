'use strict';
const test = require('node:test');
const assert = require('node:assert/strict');
const O = require('../oproto.js');
const V = require('../olivia.js');

test('pair values match the radio: 0-7 Olivia, 8-15 Contestia', () => {
  assert.equal(V.pairName(V.PAIR_DEFAULT), 'Olivia 32/1000');
  assert.equal(V.pairName(0), 'Olivia 4/125');
  assert.equal(V.pairName(10), 'Contestia 8/250');
  assert.equal(V.pairName(15), 'Contestia 64/2000');
  assert.equal(V.pairValue(false, 16, 500), 4);
  assert.equal(V.pairValue(true, 8, 250), 10);
  assert.equal(V.pairValue(false, 8, 125), -1);
  assert.ok(V.centreOk(1500) && V.centreOk(500) && V.centreOk(2500));
  assert.ok(!V.centreOk(499) && !V.centreOk(2501) && !V.centreOk(1500.5));
});

test('TEXT source 8 is the text, a source 7 OLIVIA line the reason, others ignored', () => {
  const p = Uint8Array.from([8, 1, ...Buffer.from('CQ DE VE1XYZ')]);
  const f = O.decodePayload(O.T.TEXT, p);
  assert.equal(f.source, 8);
  const rx = new V.Rx();
  assert.equal(rx.add(f), 'text');
  assert.equal(rx.add({ source: 8, flags: 0, text: 'K\r' }), 'text');
  assert.equal(rx.text, 'CQ DE VE1XYZ\nK\n');
  assert.equal(rx.add({ source: 1, flags: 1, text: 'CW' }), null);
  assert.equal(rx.add({ source: 7, flags: 0, text: 'OLIVIA: MODE ARENA ' }), null);
  assert.equal(rx.add({ source: 7, flags: 1, text: 'HELD BY SSTV' }), 'notice');
  assert.equal(rx.notice, 'MODE ARENA HELD BY SSTV');
  assert.equal(rx.add({ source: 7, flags: 1, text: 'SOMETHING ELSE' }), null);
  assert.equal(rx.notice, 'MODE ARENA HELD BY SSTV');
});

test('find, send and run use the menu items and FT8_CTL mode 8', async () => {
  const items = V.find([{ kind: 1, label: 'Olivia Pair', item: 41 }, { kind: 1, label: 'OLIVIA CENTRE', item: 42 }, { kind: 0, label: 'OLIVIA PAIR', item: 9 }]);
  assert.equal(items.pair.item, 41); assert.equal(items.centre.item, 42);
  const sent = [];
  const session = { request: async (t, body, want) => { sent.push([t, body, want]); return { value: body.value }; } };
  await V.send(session, items, 'pair', 10);
  await V.send(session, items, 'centre', 1200);
  await V.run(session, true);
  await V.run(session, false);
  assert.deepEqual(sent, [[O.T.SET_VALUE, { item: 41, value: 10 }, [O.T.SETTING]], [O.T.SET_VALUE, { item: 42, value: 1200 }, [O.T.SETTING]],
    [O.T.FT8_CTL, { mode: 8 }, [O.T.FT8_STATE]], [O.T.FT8_CTL, { mode: 0 }, [O.T.FT8_STATE]]]);
  await assert.rejects(V.send(session, items, 'centre', 3000));
  await assert.rejects(V.send(session, items, 'pair', 16));
  await assert.rejects(V.send(session, {}, 'pair', 1));
  assert.equal(sent.length, 4);
  assert.deepEqual(O.decodePayload(O.T.FT8_CTL, O.encodePayload ? O.encodePayload(O.T.FT8_CTL, { mode: 8 }) : Uint8Array.from([8])), { mode: 8 });
});
