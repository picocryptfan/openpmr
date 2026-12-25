// SPDX-License-Identifier: GPL-3.0-or-later
// wspr-send-3: WSPR_CTL (0xDA) and WSPR_STATE (0xDB), bit 6 of the second capability word. The frames themselves are in vectors.json.
'use strict';
const test = require('node:test');
const assert = require('node:assert/strict');
const O = require('../oproto.js');
const { T } = O;

const START = { action: 1, every: 10, hours: 2, dw: 10, tone: 0 };

test('the numbers, and control for a start alone', () => {
  assert.deepEqual([T.WSPR_CTL, T.WSPR_STATE, O.Cap2.WSPR], [0xDA, 0xDB, 64]);
  assert.deepEqual([0, 1, 2].map(action => O.needsControl(T.WSPR_CTL, { action })), [false, true, true]);
  assert.equal(O.needsControl(T.WSPR_STATE, {}), false);
});

test('only the radio page\'s own figures start a beacon; a stop needs none', () => {
  const pack = f => O.encodePayload(T.WSPR_CTL, Object.assign({}, START, f)), back = f => O.decodePayload(T.WSPR_CTL, pack(f));
  assert.deepEqual(back({}), START);
  for (const every of [2, 3, 5, 10]) for (const hours of [1, 2, 4, 8, 24]) for (const dw of [2, 5, 10, 20, 50]) back({ every, hours, dw });
  for (const bad of [{ action: 3 }, { every: 0 }, { every: 1 }, { hours: 3 }, { dw: 100 }, { dw: 0 }, { tone: 1409 }, { tone: 1591 }]) {
    assert.throws(() => back(bad), e => e.code === O.Err.BAD_VALUE || e.error === O.Err.BAD_VALUE, JSON.stringify(bad));
  }
  assert.equal(back({ action: 2, every: 0 }).action, 2);
  assert.equal(back({ action: 0, every: 0, hours: 0, dw: 0 }).action, 0);
});

test('the state: what it says, with no place for a call sign or grid', () => {
  const f = { run: 1, flags: 2, every: 10, hours: 2, stop: 0, dw: 10, gives_dw: 7, last_dw: 9, last_swr: 125, tone: 0, air_hz: 1503, sent: 3,
    next_s: 240, end_s: 7200, text: '' };
  const p = O.encodePayload(T.WSPR_STATE, f);
  assert.equal(p.length, 25);
  assert.deepEqual(O.decodePayload(T.WSPR_STATE, p), f);
  assert.deepEqual(Object.keys(f).filter(k => /call|grid|station/.test(k)), []);
});
