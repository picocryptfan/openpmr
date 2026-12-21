'use strict';
// power-steps: the PMR-171's power as a step 1-20 on the link (1.6): STATE's last byte, STATE_SET bit 5
const test = require('node:test');
const assert = require('node:assert/strict');
const O = require('../oproto.js');

test('STATE carries the step at its end, and an old STATE has none', () => {
  const p = O.encodePayload(O.T.STATE, { rx_hz: 14074000, tx_hz: 14074000, mode: 7, flags: 0, filter_hz: 3000, power_dw: 0, power_step: 7 });
  assert.equal(p.length, 15);
  const m = O.decodePayload(O.T.STATE, p);
  assert.equal(m.power_step, 7);
  assert.equal(m.power_dw, 0);
  const old = O.encodePayload(O.T.STATE, { rx_hz: 14074000, tx_hz: 14074000, mode: 7, flags: 0, filter_hz: 3000, power_dw: 50 });
  assert.equal(old.length, 14);
  assert.equal(O.decodePayload(O.T.STATE, old).power_step, undefined);
  assert.equal(O.decodePayload(O.T.STATE, old).power_dw, 50);
});

test('steps-30: the step goes to 30 over the link, red above 25 (steps-usb)', () => {
  assert.equal(O.POWER_STEP_MAX, 30);
  assert.equal(O.powerStepRed(25), false);
  assert.equal(O.powerStepRed(26), true);
  assert.equal(O.powerStepRed(30), true);
  const p = O.encodePayload(O.T.STATE_SET, { mask: 0x20, power_step: 28 });
  assert.deepEqual(Array.from(p), [0x20, 28]);
  assert.equal(O.decodePayload(O.T.STATE_SET, p).power_step, 28);
});

test('STATE_SET bit 5 sends the step as one byte', () => {
  const p = O.encodePayload(O.T.STATE_SET, { mask: 0x20, power_step: 12 });
  assert.deepEqual(Array.from(p), [0x20, 12]);
  assert.equal(O.decodePayload(O.T.STATE_SET, p).power_step, 12);
  assert.equal(O.VERSION.minor, 6);
});
