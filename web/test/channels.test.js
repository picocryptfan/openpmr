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

// The frame of one channel lost on the way, n times.
function lose(radio, index, n) {
  const chan = radio.chan.bind(radio), reply = radio.reply.bind(radio);
  let left = n, now = -1;
  radio.chan = i => { now = i; return chan(i); };
  radio.reply = (type, seq, f) => (type === O.T.CHAN && now === index && left > 0 && left-- ? undefined : reply(type, seq, f));
}

test('a channel lost on the way is asked for again, never shown empty', async () => {
  const { radio, s } = await connected();
  const whole = await C.readAll(s);
  assert.ok(C.inUse(whole.chans[1]));
  for (const n of [1, 2]) {
    lose(radio, 1, n);
    assert.deepEqual((await C.readAll(s)).chans, whole.chans);
  }
  lose(radio, 1, 3);
  await assert.rejects(C.readAll(s), /Channel 1 did not arrive from the radio/);
  assert.deepEqual((await C.readAll(s)).chans, whole.chans);
  assert.deepEqual((await C.readRange(s, 1, 2)).map(c => c.index), [1, 2]);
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

test('rows that come back from their own CSV are no change; one edited in the file is', () => {
  // as the PMR-171 sends them: no DCS, no power level, no tuning step, its own bytes beside
  const raw = Uint8Array.from([1, 2, 3]), of = c => Object.assign({ rx_tone: 0, tx_tone: 0, flags: 0, power_step: 0, watts_dw: 0, raw }, c);
  const stored = [of({ index: 0, rx_hz: 146520000, tx_hz: 146520000, mode: 5, name: 'CALLING' }),
    of({ index: 1, rx_hz: 7074000, tx_hz: 7074000, mode: 0, name: '', watts_dw: 50, power_step: 9 }),
    of({ index: 2, rx_hz: 438500000, tx_hz: 430900000, mode: 9, dmr_own: 1234567, dmr_call: 91, dmr_type: 0, dmr_cc: 0, dmr_slot: 1 }),
    { index: 3, rx_hz: 446000000, tx_hz: 446000000, mode: 5, name: 'SHOP' }, { index: 4, rx_hz: 0 }];
  const put = csv => { const work = copyAll(stored); for (const { chan } of C.parseCsv(csv, null)) work[chan.index] = C.overStored(chan, stored[chan.index]); return work; };
  const csv = C.exportCsv(stored), same = put(csv);
  assert.deepEqual(C.changed(stored, same), []);
  assert.deepEqual(same[0].raw, raw, 'and the channel keeps what a CSV has no column for');
  const ids = text => C.changed(stored, put(text)).map(c => c.index);
  assert.deepEqual(ids(csv.replace('SHOP', 'BARN')), [3]);
  assert.deepEqual(ids(csv.replace('CALLING,146.520,146.520,FM,,', 'CALLING,146.520,146.520,FM,,100.0')), [0], 'a tone');
  assert.deepEqual(ids(csv.replace(',9,5,', ',9,,')), [1], 'by step, not in watts');
  assert.deepEqual(ids(csv.replace('SHOP,446.000,446.000,FM,,,,,', 'SHOP,446.000,446.000,FM,,,,,0')), [3], 'a power level, 0 the first');
  assert.deepEqual(ids(csv + '4,NEW,145.500,,FM\r\n'), [4], 'on an empty channel');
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

// --- a channel backup from someone else: checked as a CSV is, and its list says where each channel transmits ---
const RPTR = { index: 5, rx_hz: 146940000, tx_hz: 146340000, mode: 5, rx_tone: 0, tx_tone: 1000, rx_dcs: 0, tx_dcs: 0, name: 'Rptr', power_step: 5, flags: O.CF_TX_OFF };
const INFO = { count: 10, name_len: 12, raw_len: 4, fields: Object.keys(O.TAGS).map(Number).filter(t => t < 32).reduce((a, t) => (a | (1 << t)) >>> 0, 0), power_dw: [] };   // a radio that keeps every tag
const slots = c => Array.from({ length: 10 }, (_, i) => (i === c.index ? { ...c } : { index: i, rx_hz: 0 }));
const planOf = (chans, work, info = INFO) => {
  const body = JSON.stringify(chans);
  return C.restorePlan(JSON.stringify({ format: 'pmr171-channels', model: 6, channels: chans, checksum: C.crc32(body) }), work || slots(RPTR), { model: 6 }, info);
};

test('the list of a restore shows TX, tones, power step and TX off beside the old ones when they differ', () => {
  const p = planOf([{ ...RPTR, tx_hz: 147540000, tx_tone: 0, power_step: 25, flags: 0 }]);
  assert.equal(p.length, 1);
  const line = C.changeText(p[0].before, p[0].after, INFO);
  for (const re of [/TX 146\.340 MHz to 147\.540 MHz/, /TX tone 100\.0 to none/, /power step 5 to 25/, /TX off yes to no/]) assert.match(line, re);
  assert.doesNotMatch(line, /RX tone|DCS|skip/, 'only what differs');
  // a new channel says all of it
  const add = planOf([{ ...RPTR, index: 7, tx_dcs: 0o23 | O.DCS_INVERT }], slots({ index: 0, rx_hz: 0 }));
  assert.match(C.changeText(add[0].before, add[0].after, INFO), /TX 146\.340 MHz.*TX tone 100\.0.*TX DCS D023I.*power step 5.*TX off yes/);
  assert.equal(C.changeText(RPTR, { index: 5, rx_hz: 0 }, INFO), '', 'a cleared one has nothing to add');
  // the radio's own bytes hold more than this page can name: said, not hidden
  const raw = planOf([{ ...RPTR, raw: '01020304' }]);
  assert.match(C.changeText(raw[0].before, raw[0].after, INFO), /other settings/);
});

test('a DCS code or a step that the radio does not keep per channel (CHAN_INFO leaves it out) is said to be so', () => {
  const without = (...ks) => ({ ...INFO, fields: ks.reduce((f, k) => (f & ~(1 << O.TAG_OF[k])) >>> 0, INFO.fields) }), pmr = without('tx_dcs', 'rx_dcs', 'power');
  const add = planOf([{ ...RPTR, index: 7, tx_dcs: 0o23 }], slots({ index: 0, rx_hz: 0 }), pmr);
  const line = C.changeText(add[0].before, add[0].after, pmr);
  assert.match(line, /TX DCS D023N, which this radio doesn't keep/);
  assert.doesNotMatch(line, /RX DCS|(MHz|100\.0|yes), which/, 'only what it doesn\'t keep');
  const old = planOf([{ ...RPTR, power_step: 25 }], undefined, without('power_step'));
  assert.match(C.changeText(old[0].before, old[0].after, without('power_step')), /power step 5 to 25, which this radio doesn't keep/);
});

test('a field left out of a backup, or tucked into extra, is shown as what the radio will hold', () => {
  const { tx_hz, flags, tx_tone, ...bare } = RPTR;
  const p = planOf([bare]);
  assert.deepEqual([p[0].after.tx_hz, p[0].after.flags, p[0].after.tx_tone], [146940000, 0, 0], 'said and sent, not left as the radio had them');
  assert.match(C.changeText(p[0].before, p[0].after, INFO), /TX 146\.340 MHz to 146\.940 MHz.*TX off yes to no/);
  const extra = O.toHex(O.chanTags({ tx_hz: 147540000 }));
  const q = planOf([{ ...bare, extra }]);
  assert.equal(q[0].after.tx_hz, 147540000);
  assert.equal(q[0].after.extra, undefined);
  assert.deepEqual(planOf([{ ...RPTR, name: 'Rptr 2', extra }]).refused.map(r => r.index), [5], 'twice in one channel');
});

test('a backup gets every check a CSV gets; a bad channel stays as the radio has it, listed with the reason', () => {
  const bad = { mode: 261, tx_hz: 2 ** 32 + 146340000, rx_hz: 146940000.5, tx_tone: 1234, rx_dcs: 0o24, name: 'A name of 13+', power_step: 31, flags: 9, power: 999, step_hz: -5, raw: '0102' };
  for (const [k, v] of Object.entries(bad)) {
    const p = planOf([{ ...RPTR, [k]: v }]);
    assert.deepEqual([p.length, p.refused.map(r => r.index)], [0, [5]], k);
    assert.ok(p.refused[0].error.length > 10, k + ': a reason');
  }
  for (const [k, v] of Object.entries({ dmr_cc: 16, dmr_slot: 3, dmr_type: 3, dmr_call: 2 ** 32, dmr_own: -1 })) {
    const { name, ...dmr } = RPTR;
    assert.equal(planOf([{ ...dmr, mode: 9, dmr_own: 1, dmr_call: 2, dmr_type: 0, dmr_cc: 1, dmr_slot: 1, [k]: v }]).refused.length, 1, k);
  }
  assert.throws(() => planOf([{ ...RPTR, index: 0.5 }]), /channel 0\.5/);
  assert.throws(() => planOf([RPTR, RPTR]), /twice/);
  assert.throws(() => planOf([null]), /not a channel/);
  assert.deepEqual([planOf([RPTR]).length, planOf([RPTR]).refused.length], [0, 0], 'its own backup: nothing to write');
});

test('a CSV row with a power level or DMR numbers out of range is refused', () => {
  const head = 'Channel,Name,RX MHz,Mode,Power,DMR own id,DMR call id,DMR call type,Colour code,Slot\r\n';
  const of = row => C.parseCsv(head + row + '\r\n', { count: 10, name_len: 12, fields: 0, power_dw: [50, 200] })[0].error;
  assert.equal(of('1,Ok,146.52,FM,1,,,,,'), undefined);
  assert.match(of('1,Ok,146.52,FM,2,,,,,'), /power/i);
  assert.equal(of('1,,146.52,DMR,,1,2,group,1,1'), undefined);
  assert.match(of('1,,146.52,DMR,,1,2,group,16,1'), /DMR/);
  assert.match(of('1,,146.52,DMR,,1,2,group,1,3'), /DMR/);
  assert.match(of('1,,146.52,DMR,,1,5000000000,group,1,1'), /DMR/);
});

test('both channel lists say what changes in TX', () => {
  const app = require('node:fs').readFileSync(require('node:path').join(__dirname, '../app.js'), 'utf8');
  assert.match(app, /const becomes = .*changeText\(a, b, chInfo\)/);
  assert.match(app, /becomes\(chStored\[c\.index\], c\)/, 'a write');
  assert.match(app, /becomes\(p\.before, p\.after\)/, 'a restore');
});

test('an import says what this radio does not keep: DCS, a power it can not hold, the tuning step', () => {
  const bits = (...ks) => ks.reduce((f, k) => (f | (1 << O.TAG_OF[k])) >>> 0, 0), base = ['rx_hz', 'tx_hz', 'mode', 'rx_tone', 'tx_tone', 'name', 'flags', 'power_step'];
  const pmr = { count: 1000, name_len: 12, raw_len: 32, power_dw: [], fields: bits(...base, 'watts_dw') }, old = { ...pmr, fields: bits(...base) };   // the PMR-171's, now and before watts
  const chirp = 'Location,Name,Frequency,Duplex,Offset,Tone,rToneFreq,cToneFreq,DtcsCode,DtcsPolarity,Mode,TStep,Skip,Power\n'
    + '1,A,146.940000,-,0.600000,DTCS,88.5,88.5,023,NN,FM,5.00,,5.0W\n2,B,146.520000,,0.000000,,88.5,88.5,023,NN,FM,5.00,,50W\n';
  const rows = C.parseCsv(chirp, pmr);
  assert.deepEqual(rows.map(r => r.error), [undefined, undefined]);
  assert.equal(rows[0].chan.watts_dw, 50);
  const said = C.notKept(rows, pmr);
  assert.match(said, /leaves it out: the DCS code \(1 channel\), the power \(1 channel\), the tuning step \(2 channels\)\. A repeater that needs a DCS code/);
  assert.match(said, /VFO’s power unless you set one in the Power column/);
  assert.match(C.notKept(C.parseCsv(chirp, old), old), /the power \(2 channels\)/, 'a radio without watts');
  const ours = C.parseCsv('Channel,RX MHz,Mode,Power,Power step,Name\n3,14.200,USB,2,,X\n4,14.250,USB,2,7,Y\n', pmr);
  assert.match(C.notKept(ours, pmr), /out: the power \(1 channel\)\./, 'another model\'s power level; one with a step keeps the step');
  assert.equal(C.notKept(C.parseCsv('Channel,RX MHz,Mode,Power W,Name\n3,14.200,USB,5,X\n', pmr), pmr), '', 'all of it kept: nothing said');
  assert.equal(C.notKept(rows, { ...pmr, power_dw: [50], fields: 0xFFFFFFFF }).includes('DCS'), false, 'a radio that keeps DCS');
  assert.equal(C.notKept(rows, null), '', 'the radio not read yet');
});
