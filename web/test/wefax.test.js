'use strict';
const test = require('node:test');
const assert = require('node:assert/strict');
const O = require('../oproto.js');
const W = require('../wefax.js');

test('wefax: a chart from WEFAX_LINE parts through the codec, 4 bits a pixel, a missing line black', () => {
  const lines = W.demoLines(5, 576, 12).filter(f => f.line !== 7), rx = new W.Receiver();
  assert.equal(W.demoLines(5, 576, 1).length, 3, 'three parts a 1809-pixel line');
  for (const f of lines) {
    const d = O.decodePayload(O.T.WEFAX_LINE, O.encodePayload(O.T.WEFAX_LINE, f));
    rx.onLine(d.fields || d);
  }
  const c = rx.cur;
  assert.equal(c.width, 1809); assert.equal(c.rows, 12); assert.equal(c.got, 11);
  assert.equal(c.lines[0][10], 0, 'the dead-sector bar black'); assert.equal(c.lines[1][330], 255, 'white is 15 x 17');
  const a = c.rgba(7, 8); assert.ok(a.every((v, i) => (i % 4 === 3 ? v === 255 : v === 0)), 'line 7 missing: black');
  const done = rx.onLine({ pic: 6, line: 0, width: 905, x0: 0, px: new Uint8Array(320) });
  assert.equal(done, c, 'a new picture hands back the one before');
  assert.equal(rx.cur.width, 905);
  assert.deepEqual(Array.from(W.unpack(W.pack(Uint8Array.from([0, 17, 34, 255, 128])), 5)), [0, 17, 34, 255, 136], '128 keeps its top 4 bits, level 8');
});

test('wefax: WEFAX_STATE round trip, a negative offset', () => {
  const s = { state: 2, lpm: 240, ioc: 288, offset_dhz: -623, lines: 1350 };
  const d = O.decodePayload(O.T.WEFAX_STATE, O.encodePayload(O.T.WEFAX_STATE, s));
  assert.deepEqual(Object.fromEntries(Object.keys(s).map(k => [k, (d.fields || d)[k]])), s);
  assert.equal(O.Cap.WEFAX, 1 << 27);
});

test('wefax: the schedule checks, sorts, keeps and fires each entry once a day', () => {
  const st = W.memoryStorage(), s = new W.Schedule(st);
  assert.match(s.add({ station: '', hz: 4235000, utc: '12:00', lpm: 120, ioc: 576 }), /name/);
  assert.match(s.add({ station: 'NMF', hz: 4235000, utc: '25:00', lpm: 120, ioc: 576 }), /HH:MM/);
  assert.match(s.add({ station: 'NMF', hz: 4235000, utc: '12:00', lpm: 100, ioc: 576 }), /Lines/);
  assert.match(s.add({ station: 'NMF', hz: 4235000, utc: '12:00', lpm: 120, ioc: 300 }), /IOC/);
  assert.match(s.add({ station: 'NMF', hz: 50, utc: '12:00', lpm: 120, ioc: 576 }), /frequency/);
  assert.equal(s.add({ station: 'Test B', hz: 8502000, utc: '18:30', lpm: 120, ioc: 576 }), '');
  assert.equal(s.add({ station: 'Test A', hz: 4235000, utc: '06:05', lpm: 90, ioc: 288 }), '');
  assert.deepEqual(s.list.map(e => e.utc), ['06:05', '18:30']);
  const again = new W.Schedule(st);
  assert.equal(again.list.length, 2, 'kept in storage');
  assert.deepEqual(again.due(new Date('2026-12-03T06:04:59Z')), []);
  assert.deepEqual(again.due(new Date('2026-12-03T06:05:10Z')).map(e => e.station), ['Test A']);
  assert.deepEqual(again.due(new Date('2026-12-03T06:05:40Z')), [], 'once');
  assert.deepEqual(again.due(new Date('2026-12-04T06:05:00Z')).map(e => e.station), ['Test A'], 'the next day again');
  again.remove(0);
  assert.equal(new W.Schedule(st).list.length, 1);
  assert.equal(W.fileName('NMF', Date.UTC(2026, 11, 3, 6, 5)), 'wefax-NMF-2026-12-03T06-05Z.png');
});
