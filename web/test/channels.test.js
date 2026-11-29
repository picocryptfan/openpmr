'use strict';
const test = require('node:test');
const assert = require('node:assert/strict');
const O = require('../oproto.js');
const { Session } = require('../link.js');
const { DemoRadio, DemoTransport } = require('../demo.js');
const C = require('../channels.js');
const flush = () => new Promise(r => setImmediate(r));
async function connected(caps) {
  const clock = { t: 1000 };
  const radio = new DemoRadio();
  if (caps !== undefined) radio.caps = caps;
  const s = new Session(new DemoTransport({ radio, now: () => clock.t, auto: false }), { name: 'node test', now: () => clock.t });
  await s.open();
  return { radio, s };
}
async function control(radio, s) { s.askControl(); await flush(); radio.operatorAccept(); await flush(); assert.equal(s.access, O.Access.CONTROL); }
const copyAll = chans => chans.map(c => Object.assign({}, c));

test('one range read fills every channel with every field', async () => {
  const { s } = await connected();
  const r = await C.readAll(s);
  assert.equal(r.proto, '1.1');
  assert.equal(r.chans.length, 100);
  assert.equal(r.chans.filter(C.inUse).length, 5);
  const c = r.chans[1];
  assert.deepEqual([c.rx_hz, c.tx_hz, c.tx_tone, c.name, c.step_hz, c.power], [147060000, 147660000, 1000, 'Demo rptr', 12500, 0]);
  assert.equal(r.info.power_dw.length, 4);
});

test('a bulk edit writes back only the channels that changed', async () => {
  const { radio, s } = await connected();
  const r = await C.readAll(s);
  const work = copyAll(r.chans);
  C.bulkSet(work, [0, 1, 50], { tx_tone: 1230, power: 2, flags: O.CF_SKIP });   // 50 is empty: left alone
  assert.deepEqual(C.changed(r.chans, work).map(c => c.index), [0, 1]);
  await control(radio, s);
  const out = await C.writeChanged(s, r.chans, work, r.proto);
  assert.deepEqual([out.stored.length, out.errors.length], [2, 0]);
  const again = await C.readAll(s);
  assert.deepEqual([again.chans[1].tx_tone, again.chans[1].power, again.chans[1].flags], [1230, 2, O.CF_SKIP]);
  assert.equal(C.changed(again.chans, work).length, 0);
});

test('move, insert, copy and clear renumber the working copy', () => {
  const work = [0, 1, 2, 3].map(i => ({ index: i, rx_hz: i < 3 ? 146e6 + i * 1e6 : 0, name: 'C' + i }));
  C.move(work, 0, 2);
  assert.deepEqual(work.map(c => c.name), ['C1', 'C2', 'C0', 'C3']);
  assert.deepEqual(work.map(c => c.index), [0, 1, 2, 3]);
  C.insert(work, 1);
  assert.deepEqual(work.map(c => c.name || ''), ['C1', '', 'C2', 'C0']);
  assert.throws(() => C.insert(work, 0), /no room/);
  C.copy(work, 0, 1);
  assert.deepEqual([work[1].name, work[1].index], ['C1', 1]);
  C.clear(work, 0);
  assert.equal(C.inUse(work[0]), false);
  assert.deepEqual(C.sortBy(C.filter(work, { inUse: true, band: '2 m' }), 'rx_hz').map(c => c.index), [3, 1, 2]);   // 146, 147 (the copy), 148 MHz
});

test('CHIRP generic CSV round trip: tones, DCS, duplex, TX off; DMR named as lost', () => {
  const work = [
    { index: 0, rx_hz: 147060000, tx_hz: 147660000, mode: 5, tx_tone: 1000, rx_tone: 0, name: 'Rptr', flags: 0, step_hz: 12500 },
    { index: 1, rx_hz: 446000000, tx_hz: 446000000, mode: 5, tx_dcs: 0o23, rx_dcs: 0o23 | O.DCS_INVERT, name: 'Dcs', flags: O.CF_SKIP, step_hz: 12500 },
    { index: 2, rx_hz: 162550000, tx_hz: 162550000, mode: 5, rx_tone: 0, tx_tone: 0, name: 'Wx', flags: O.CF_TX_OFF, step_hz: 25000 },
    { index: 3, rx_hz: 438500000, tx_hz: 430900000, mode: 9, dmr_own: 1234567, dmr_call: 91, dmr_type: 0, dmr_cc: 1, dmr_slot: 1, flags: 0 },
  ];
  const out = C.exportChirp(work, null);
  assert.deepEqual(out.lost, ['Channel 3: DMR ids, colour code, slot and call type']);
  const rows = C.parseCsv(out.text, null);
  assert.equal(rows.filter(r => r.error).length, 0);
  const back = rows.map(r => r.chan);
  assert.deepEqual([back[0].tx_hz, back[0].tx_tone, back[0].rx_tone], [147660000, 1000, 0]);
  assert.deepEqual([back[1].tx_dcs, back[1].rx_dcs, back[1].flags], [0o23, 0o23 | O.DCS_INVERT, O.CF_SKIP]);
  assert.deepEqual([back[2].flags, back[2].step_hz], [O.CF_TX_OFF, 25000]);
  assert.equal(back[3].mode, 9);
  const ours = C.parseCsv(C.exportCsv(work), null).map(r => r.chan);
  assert.deepEqual([ours[3].dmr_own, ours[3].dmr_call, ours[3].dmr_slot, ours[1].rx_dcs], [1234567, 91, 1, 0o23 | O.DCS_INVERT]);
});

test('a backup restores with its change list, and a changed file is refused', async () => {
  const { radio, s } = await connected();
  const r = await C.readAll(s);
  const file = C.backup(r.chans, { model: 0, variant: 0 });
  const work = copyAll(r.chans);
  work[1].name = 'Changed'; C.clear(work, 0); work[9] = { index: 9, rx_hz: 145500000, tx_hz: 145500000, mode: 5, name: 'New' };
  const plan = C.restorePlan(file, work, { model: 0 });
  assert.deepEqual(plan.map(p => [p.index, p.what]), [[0, 'add'], [1, 'change'], [9, 'clear']]);
  assert.throws(() => C.restorePlan(file.replace('Demo rptr', 'Demo rptX'), work, { model: 0 }), /checksum/);
  assert.throws(() => C.restorePlan(file, work, { model: 6 }), /model 0/);
  await control(radio, s);
  const target = copyAll(work);
  for (const p of plan) target[p.index] = p.after;
  const out = await C.writeChanged(s, r.chans, target, r.proto);
  assert.equal(out.errors.length, 0);
});

test('a bad row is refused with its reason, and the radio refuses a bad set whole', async () => {
  const rows = C.parseCsv('Channel,Name,RX MHz,TX MHz,Mode,RX tone,TX tone,RX DCS\r\n1,Ok,146.52,,FM,,,\r\n2,Bad,146.52,,FM,,123.4,\r\n3,Bad,146.52,,FM,,,D999\r\n', null);
  assert.deepEqual(rows.map(r => !!r.error), [false, true, true]);
  assert.match(rows[1].error, /55-tone/);
  const { radio, s } = await connected();
  await control(radio, s);
  await assert.rejects(C.writeOne(s, { index: 4, rx_hz: 146520000, tx_hz: 146520000, mode: 5, power: 9 }, '1.1'), e => e.code === O.Err.BAD_VALUE);
  await assert.rejects(C.writeOne(s, { index: 4, rx_hz: 146520000, mode: 9, name: 'Dmr' }, '1.1'), e => e.code === O.Err.BAD_VALUE);
});

test('a 1.0 radio still works through MEM', async () => {
  const { radio, s } = await connected(O.Cap.STATE | O.Cap.MEMORIES);
  const r = await C.readAll(s);
  assert.equal(r.proto, '1.0');
  assert.equal(r.chans.filter(C.inUse).length, 5);
  const work = copyAll(r.chans);
  work[1].name = 'Via MEM';
  await control(radio, s);
  const out = await C.writeChanged(s, r.chans, work, r.proto);
  assert.deepEqual([out.stored.length, out.stored[0].name], [1, 'Via MEM']);
});
