'use strict';
// ctl-tune: TUNER_CTL (0xA7, 1.7) starts or stops a tune as the radio's TUNE press; TUNER_STATE shows the result.
const test = require('node:test');
const assert = require('node:assert/strict');
const O = require('../oproto.js');
const S = require('../settings.js');

test('TUNER_CTL: 0xA7, one byte, a client message', () => {
  assert.equal(O.T.TUNER_CTL, 0xA7);
  assert.equal(O.VERSION.minor, 7);
  assert.deepEqual([...O.encodePayload(O.T.TUNER_CTL, { action: 1 })], [1]);
  assert.deepEqual([...O.encodePayload(O.T.TUNER_CTL, { action: 0 })], [0]);
  assert.ok(!O.RADIO_TYPES.has(O.T.TUNER_CTL));
  assert.ok(O.needsControl(O.T.TUNER_CTL, { action: 1 }) && !O.needsControl(O.T.TUNER_CTL, { action: 0 }));   // review-241 3
  assert.ok(O.needsControl(O.T.SAT_CTL, { action: 1 }) && !O.needsControl(O.T.SAT_CTL, { action: 0 }));
  assert.ok(O.needsControl(O.T.SSTV_SEND, { action: 1 }) && !O.needsControl(O.T.SSTV_SEND, { action: 0 }));
  assert.throws(() => O.decodePayload(O.T.TUNER_CTL, Uint8Array.of(2)), e => e.code === O.Err.BAD_VALUE);   // review-241 5
  assert.throws(() => O.decodePayload(O.T.TUNER_CTL, new Uint8Array(0)), e => e.code === O.Err.BAD_LENGTH);
});

test('the tuner line in plain words', () => {
  assert.equal(S.tunerText(null), 'Tuner: not known yet.');
  assert.equal(S.tunerText({ state: 2, band: 3, swr_x100: 0, readings: 0, end: 0 }), 'Tuner tuning on 40 m.');
  assert.equal(S.tunerText({ state: 1, band: 5, swr_x100: 135, readings: 40, end: 1 }), 'Tuner matched on 20 m, SWR 1.35; last tune: matched.');
  assert.equal(S.tunerText({ state: 0, band: 255, swr_x100: 0, readings: 0, end: 8 }), 'Tuner bypassed; last tune: stopped.');
  assert.equal(S.tunerText({ state: 0, band: 0, swr_x100: 0, readings: 0, end: 20 }), 'Tuner bypassed on 160 m; last tune: FM from 28 MHz.');
});
