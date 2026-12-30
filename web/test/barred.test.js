'use strict';
// What this page never asks the radio for: a start of any kind while TX lock is known to be on. It says why instead, once,
// and every stop still goes out. The radio has the last word: what the page doesn't know, it refuses.
const test = require('node:test');
const assert = require('node:assert/strict');
const O = require('../oproto.js');
const { Session } = require('../link.js');
const { T } = O, LOCK = 16553;

function made(whole) {
  const out = [], t = { whole, open: async () => {}, close: async () => {}, write(b) { for (const f of new O.Decoder().feed(b, 0)) out.push([f.type, O.decodePayload(f.type, f.payload)]); } };
  const s = new Session(t, { name: 'test' }), said = [];
  s.connected = true; s.radio = {}; s.access = O.Access.CONTROL; s.has = s.has2 = () => true;
  s.on('barred', w => said.push(w));
  const lock = (value, flags) => s.feed(O.encode(T.SETTING, 0, { item: LOCK, flags, value, min: 0, max: 1, text: '' }));
  return { s, out, said, lock };
}
const STARTS = [[T.PTT, { on: 1 }], [T.TUNER_CTL, { action: 1 }], [T.SWEEP, { op: 1 }], [T.FT8_SEND, { action: 1, parity: 0, hz: 1500, text: 'CQ' }], [T.JS8_SEND, { action: 1, value: 0, text: 'CQ' }],
  [T.SSTV_SEND, { action: 1, mode: 0 }], [T.WSPR_CTL, { action: 1, every: 2, hours: 1, dw: 5, tone: 0 }], ...[1, 2, 3, 4, 5].map(target => [T.TEXT_SEND, { target, flags: O.TS.NOW, text: 'CQ' }])];
const STOPS = [[T.PTT, { on: 0 }], [T.TUNER_CTL, { action: 0 }], [T.SWEEP, { op: 0 }], [T.FT8_SEND, { action: 0, parity: 0, hz: 0, text: '' }], [T.JS8_SEND, { action: 0, value: 0, text: '' }],
  [T.SSTV_SEND, { action: 0, mode: 0 }], [T.WSPR_CTL, { action: 0, every: 0, hours: 0, dw: 0, tone: 0 }], [T.TEXT_SEND, { target: 1, flags: O.TS.CLEAR, text: '' }]];

test('with TX lock on no start leaves the page, by either way out, and each is told in words', async () => {
  for (const flags of [O.SF.PUSHED, 0]) for (const [type, f] of STARTS) {
    const { s, out, said, lock } = made(false);
    lock(1, flags);
    out.length = 0;   // a push of it ends what is held
    assert.equal(s.send(type, f), -1);
    await assert.rejects(s.request(type, f, [T.STATE]), /TX lock is on/);
    assert.equal(out.length, 0, O.NAMES[type]);
    assert.equal(said.length, 2);
    assert.match(said[0], /TX lock is on.*Turn it off/);
  }
});

test('a hold of the transmit key too; off again, all goes out; and nothing is held back before the radio has said', () => {
  const { s, out, said, lock } = made(false);
  lock(1, 0);
  assert.equal(s.pttOn(), false);
  assert.equal(s.keep.held, false);
  assert.equal(said.length, 1);
  lock(0, 0);
  assert.equal(s.pttOn(), true);
  s.pttOff();
  for (const [type, f] of STARTS) assert.ok(s.send(type, f) >= 0, O.NAMES[type]);
  const m = made(false);
  for (const [type, f] of STARTS) assert.ok(m.s.send(type, f) >= 0, O.NAMES[type]);
  assert.equal(m.said.length + said.length, 1);
});

test('every stop goes out with TX lock on, and what sends nothing', () => {
  const { s, out, lock } = made(false);
  lock(1, 0);
  for (const [type, f] of STOPS) assert.ok(s.send(type, f) >= 0, O.NAMES[type]);
  assert.ok(s.send(T.STATE_GET, {}) >= 0 && s.send(T.SWEEP, { op: 2 }) >= 0);
  assert.equal(out.length, STOPS.length + 2);
});

test('inside Dashboard no start follows a key of the keyboard; a finger or the mouse, and it goes out', async () => {
  for (const [type, f] of STARTS.concat([[T.KEY, { key: 1, action: 1 }]])) {
    const { s, out, said } = made(true);
    let keys = true;
    s.byKeys = () => keys;
    assert.equal(s.send(type, f), -1, O.NAMES[type]);
    await assert.rejects(s.request(type, f, [T.STATE]), /keyboard starts no sending/);
    assert.deepEqual([out.length, said.length], [0, 2]);
    for (const [t, g] of STOPS) assert.ok(s.send(t, g) >= 0, O.NAMES[t]);
    keys = false;
    assert.ok(s.send(type, f) >= 0, O.NAMES[type]);
    assert.equal(said.length, 2);
  }
});

test('there the later pieces of a text go on whatever key is pressed, a beacon switched on by one does not', async () => {
  const { s, out } = made(true);
  s.byKeys = () => true;
  assert.notEqual(s.textSend('PARIS', 1), false);
  assert.equal(out.length, 1);
  await assert.rejects(s.request(T.SET_VALUE, { item: 1, value: 1 }, [T.SETTING], undefined, { start: 'aprs' }), /keyboard/);
  assert.equal(out.length, 1);
});

test("in the app's own window the keyboard starts what it did", () => {
  const { s, out } = made(false);
  s.byKeys = () => true;
  for (const [type, f] of STARTS) assert.ok(s.send(type, f) >= 0, O.NAMES[type]);
  assert.equal(out.length, STARTS.length);
});
