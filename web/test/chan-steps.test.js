'use strict';
// chan-steps: a channel's power as a step 1-30 (steps-30-fix: was 1-25; 0 as the VFO) on a radio whose CHAN_INFO lists POWER_STEP (0x0D);
// a model in watts keeps its levels.
const test = require('node:test');
const assert = require('node:assert/strict');
const O = require('../oproto.js');
const C = require('../channels.js');

const STEPS = { count: 1000, name_len: 12, fields: (1 << 0x01) | (1 << 0x0D), power_dw: [] };
const WATTS = { count: 1000, name_len: 12, fields: (1 << 0x01) | (1 << 0x09), power_dw: [10, 50, 100] };

test('POWER_STEP: tag 0x0D, u8, every step round-trips, 31 refused', () => {
  assert.equal(O.TAG_OF.power_step, 0x0D);
  assert.deepEqual(Array.from(O.chanTags({ power_step: 7 })), [0x0D, 1, 7]);
  for (let s = 0; s <= 30; s++) assert.deepEqual(O.chanParse(O.chanTags({ rx_hz: 145500000, power_step: s }), true), { rx_hz: 145500000, power_step: s });
  assert.throws(() => O.chanParse(Uint8Array.of(0x0D, 1, 31), true), e => e.code === O.Err.BAD_VALUE);
});

test('a steps model: the view and the bulk edit in steps', () => {
  assert.equal(C.steps(STEPS), true);
  assert.equal(C.steps(WATTS), false);
  const opts = C.powerOptions(STEPS, 30);
  assert.equal(opts.length, 31);
  assert.deepEqual(opts[0], ['as VFO', 0]);
  assert.deepEqual(opts[25], ['step 25', 25]);
  assert.deepEqual(opts[30], ['step 30', 30]);
  assert.equal(C.bulkPowerLabel(STEPS, 30), 'power step, 1-30');
  assert.deepEqual(C.bulkPower('12', STEPS, 30), { power_step: 12 });
  assert.deepEqual(C.bulkPower('0', STEPS, 30), { power_step: 0 });
  for (const bad of ['31', '-1', '2.5', '', 'five']) assert.ok(C.bulkPower(bad, STEPS, 30).error, bad);
});

test('a watts model keeps its own levels', () => {
  assert.deepEqual(C.powerOptions(WATTS), [['', ''], ['1 W', 0], ['5 W', 1], ['10 W', 2]]);
  assert.equal(C.bulkPowerLabel(WATTS), 'power W');
  assert.equal(C.bulkPowerLabel(null), 'power W'); // chan-steps-3: no channels capability, bulkPower asks for watts
  assert.deepEqual(C.bulkPower('6', WATTS), { power: 1 });
  assert.ok(C.bulkPower('6', { ...WATTS, power_dw: [] }).error);
});

test('CSV: the power step column out and back; 31 refused', () => {
  const csv = C.exportCsv([{ index: 3, rx_hz: 145500000, tx_hz: 145500000, mode: 5, power_step: 17 }]);
  assert.ok(csv.split('\r\n')[0].includes('Power,Power step,'));
  const rows = C.parseCsv(csv, STEPS);
  assert.equal(rows.length, 1);
  assert.equal(rows[0].chan.power_step, 17);
  const bad = C.parseCsv(csv.replace(',17,', ',31,'), STEPS);
  assert.ok(bad[0].error && /power step/.test(bad[0].error));
  // chan-step-mark: the range follows the board's top as the app knows it; 1 to 30 with FM's note when it doesn't
  assert.match(bad[0].error, /or 1 to 30 \(FM transmits at step 25 at most\)\.$/);
  const a2 = C.parseCsv(csv.replace(',17,', ',31,'), STEPS, { step_top: 30, step_fm_top: 25 });
  assert.match(a2[0].error, /or 1 to 30 \(FM transmits at step 25 at most\)\.$/);
  const a01 = C.parseCsv(csv.replace(',17,', ',31,'), STEPS, { step_top: 25, step_fm_top: 25 });
  assert.match(a01[0].error, /or 1 to 25\.$/);
  assert.equal(C.stepRange({ step_top: 0 }), '1 to 30 (FM transmits at step 25 at most)');
  assert.equal(C.parseCsv(csv.replace(',17,', ',28,'), STEPS, { step_top: 25, step_fm_top: 25 })[0].chan.power_step, 28); // kept, as the radio keeps it
});

test('steps-30-fix: the pickers stop at the radio\'s top for the mode; an older radio is offered 1-25', () => {
  assert.equal(C.powerOptions(STEPS).length, 26);
  assert.equal(C.powerOptions(STEPS, 25).length, 26);
  assert.equal(C.bulkPowerLabel(STEPS), 'power step, 1-25');
  assert.ok(C.bulkPower('26', STEPS).error);
  assert.deepEqual(C.bulkPower('26', STEPS, 30), { power_step: 26 });
  assert.equal(O.stepTop(null, false), 25);
  const st = { rx_hz: 7100000, tx_hz: 7100000, mode: 1, flags: 0, filter_hz: 2400, power_dw: 0, power_step: 28, step_top: 30, step_fm_top: 25 };
  const m = O.decodePayload(O.T.STATE, O.encodePayload(O.T.STATE, st));
  assert.equal(m.power_step, 28); assert.equal(m.step_top, 30); assert.equal(m.step_fm_top, 25);
  assert.equal(O.stepTop(m, false), 30); assert.equal(O.stepTop(m, true), 25);
  const old = O.decodePayload(O.T.STATE, O.encodePayload(O.T.STATE, { ...st, step_top: 0 }));
  assert.equal(old.step_top, undefined); assert.equal(O.stepTop(old, false), 25);
});
