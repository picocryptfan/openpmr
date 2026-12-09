'use strict';
// chan-steps: a channel's power as a step 1-25 (0 as the VFO) on a radio whose CHAN_INFO lists POWER_STEP (0x0D);
// a model in watts keeps its levels.
const test = require('node:test');
const assert = require('node:assert/strict');
const O = require('../oproto.js');
const C = require('../channels.js');

const STEPS = { count: 1000, name_len: 12, fields: (1 << 0x01) | (1 << 0x0D), power_dw: [] };
const WATTS = { count: 1000, name_len: 12, fields: (1 << 0x01) | (1 << 0x09), power_dw: [10, 50, 100] };

test('POWER_STEP: tag 0x0D, u8, every step round-trips, 26 refused', () => {
  assert.equal(O.TAG_OF.power_step, 0x0D);
  assert.deepEqual(Array.from(O.chanTags({ power_step: 7 })), [0x0D, 1, 7]);
  for (let s = 0; s <= 25; s++) assert.deepEqual(O.chanParse(O.chanTags({ rx_hz: 145500000, power_step: s }), true), { rx_hz: 145500000, power_step: s });
  assert.throws(() => O.chanParse(Uint8Array.of(0x0D, 1, 26), true), e => e.code === O.Err.BAD_VALUE);
});

test('a steps model: the view and the bulk edit in steps', () => {
  assert.equal(C.steps(STEPS), true);
  assert.equal(C.steps(WATTS), false);
  const opts = C.powerOptions(STEPS);
  assert.equal(opts.length, 26);
  assert.deepEqual(opts[0], ['as VFO', 0]);
  assert.deepEqual(opts[25], ['step 25', 25]);
  assert.equal(C.bulkPowerLabel(STEPS), 'power step, 1-25');
  assert.deepEqual(C.bulkPower('12', STEPS), { power_step: 12 });
  assert.deepEqual(C.bulkPower('0', STEPS), { power_step: 0 });
  for (const bad of ['26', '-1', '2.5', '', 'five']) assert.ok(C.bulkPower(bad, STEPS).error, bad);
});

test('a watts model keeps its own levels', () => {
  assert.deepEqual(C.powerOptions(WATTS), [['', ''], ['1 W', 0], ['5 W', 1], ['10 W', 2]]);
  assert.equal(C.bulkPowerLabel(WATTS), 'power W');
  assert.equal(C.bulkPowerLabel(null), 'power W'); // chan-steps-3: no channels capability, bulkPower asks for watts
  assert.deepEqual(C.bulkPower('6', WATTS), { power: 1 });
  assert.ok(C.bulkPower('6', { ...WATTS, power_dw: [] }).error);
});

test('CSV: the power step column out and back; 26 refused', () => {
  const csv = C.exportCsv([{ index: 3, rx_hz: 145500000, tx_hz: 145500000, mode: 5, power_step: 17 }]);
  assert.ok(csv.split('\r\n')[0].includes('Power,Power step,'));
  const rows = C.parseCsv(csv, STEPS);
  assert.equal(rows.length, 1);
  assert.equal(rows[0].chan.power_step, 17);
  const bad = C.parseCsv(csv.replace(',17,', ',26,'), STEPS);
  assert.ok(bad[0].error && /power step/.test(bad[0].error));
});
