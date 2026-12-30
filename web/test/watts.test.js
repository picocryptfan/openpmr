// watts-app: power in watts over the link, in the channel table and in the files, with older radios and older files
'use strict';
const test = require('node:test'), assert = require('node:assert');
const O = require('../oproto.js'), C = require('../channels.js');
const T = O.T;
const bit = k => 1 << O.TAG_OF[k];
const OLD = { count: 1000, name_len: 16, raw_len: 128, fields: bit('power_step') | bit('rx_hz'), power_dw: [] };
const NEW = Object.assign({}, OLD, { fields: OLD.fields | bit('watts_dw') });
const chan = more => Object.assign({ index: 3, rx_hz: 14200000, tx_hz: 14200000, mode: 1, name: 'A', flags: 0 }, more);
// a radio that answers CHAN_SET with what it was sent
const radio = () => ({ sent: [], async request(type, f) { this.sent.push(O.chanParse(O.chanTags(f), true)); return Object.assign({ index: f.index }, f); } });

test('the numbers of the link', () => {
  assert.equal(O.TAG_OF.watts_dw, 0x0E); assert.equal(O.Cap2.WATTS, 32); assert.equal(O.POWER_BY, 0x43F7);
  assert.equal(O.WATT_FIGURES.length, 46); assert.equal(O.WATT_FIGURES[45], 200);
  assert.equal(O.wattFigure(23), 20); assert.equal(O.wattFigure(104), 100); assert.equal(O.wattFigure(0), 0);
  const st = { rx_hz: 7100000, tx_hz: 7100000, mode: 1, flags: 0, filter_hz: 2400, power_dw: 50, power_step: 12, step_top: 30, step_fm_top: 25 };
  const old = O.decodePayload(T.STATE, O.encodePayload(T.STATE, st));
  assert.equal(old.drive_dw, undefined); assert.equal(old.top_dw, undefined); assert.equal(old.step_fm_top, 25);
  const now = O.decodePayload(T.STATE, O.encodePayload(T.STATE, Object.assign({ drive_dw: 48, top_dw: 145 }, st)));
  assert.equal(now.drive_dw, 48); assert.equal(now.top_dw, 145); assert.equal(now.power_dw, 50); assert.equal(now.power_step, 12);
  assert.equal(now.trip_dw, undefined); assert.equal(now.tune_dw, undefined);
  const lim = O.decodePayload(T.STATE, O.encodePayload(T.STATE, Object.assign({ drive_dw: 10, top_dw: 145, trip_dw: 13, tune_dw: 24 }, st)));
  assert.deepEqual([lim.drive_dw, lim.top_dw, lim.trip_dw, lim.tune_dw], [10, 145, 13, 24]);
  const one = O.decodePayload(T.STATE, O.encodePayload(T.STATE, Object.assign({ tune_dw: 24 }, st)));   // no watts known, one limit
  assert.deepEqual([one.drive_dw, one.top_dw, one.trip_dw, one.tune_dw, one.step_fm_top], [0, 0, 0, 24, 25]);
});

test('the low-power line: the radio\'s words, only when the power is under a limit the radio gave', () => {
  const low = (drive_dw, trip_dw, tune_dw) => O.powerLow({ drive_dw, trip_dw, tune_dw });
  assert.equal(low(10, 13, 24), 'Under 1.3 W: no SWR trip or auto tune');
  assert.equal(low(10, 13, 0), 'Under 1.3 W: no SWR trip');
  assert.equal(low(12, 13, 12), 'Under 1.3 W: no SWR trip');
  assert.equal(low(13, 13, 24), 'Under 2.4 W: no auto tune');
  assert.equal(low(23, 0, 200), 'Under 20.0 W: no auto tune');
  assert.equal(low(24, 13, 24), ''); assert.equal(low(0, 13, 24), ''); assert.equal(low(10, 0, 0), ''); assert.equal(O.powerLow({}), '');
  const st = { power_dw: 10, power_step: 3, drive_dw: 10, top_dw: 145, trip_dw: 13, tune_dw: 24, step_top: 30, step_fm_top: 25 };
  assert.equal(O.wattsView(st, false, false).low, 'Under 1.3 W: no SWR trip or auto tune'); assert.equal(O.wattsView(st, false, false).note, '');
  assert.equal(O.wattsView(Object.assign({}, st, { power_dw: 0 }), true, false).low, 'Under 1.3 W: no SWR trip or auto tune');   // steps too
  // the same words as the firmware's, read from its source
  const c = require('fs').readFileSync(require('path').join(__dirname, '../../firmware/tuner/tuner.c'), 'utf8');
  const f = c.slice(c.indexOf('const char *tun_power_note('), c.indexOf('const char *tun_floor_note('));
  assert.deepEqual(f.match(/"[^"]*"/g), ['"Under %u.%u W: no SWR trip%s"', '" or auto tune"', '""', '"Under %u.%u W: no auto tune"']);
});

test('full-power: a power held under what is set comes over the link and the power box says why', () => {
  const st = { rx_hz: 7100000, tx_hz: 7100000, mode: 1, flags: 0, filter_hz: 2400, power_dw: 200, power_step: 25, step_top: 30, step_fm_top: 25, drive_dw: 91, top_dw: 200 };
  const go = more => O.decodePayload(T.STATE, O.encodePayload(T.STATE, Object.assign({}, st, more)));
  assert.equal(go({}).held, undefined); assert.equal(O.wattsView(go({}), false, false).note, '');
  assert.deepEqual([go({ held: 1, held_c: 57 }).held, go({ held: 1, held_c: -3 }).held_c], [1, -3]);
  for (const byStep of [false, true]) assert.equal(O.wattsView(go({ held: 1, held_c: 57 }), byStep, false).note, 'Held back to 9.1 W: the PA is at 57 °C.');
  const why = [1, 2, 3, 4, 5, 9].map(held => O.wattsView(go({ held, drive_dw: 0 }), false, false).note);
  assert.deepEqual(why, ['Held back: the PA is hot.', 'Held back: a lot of sending in the last 5 minutes.', 'Held back: Watt protection is set lower.',
    'Held back: stray signals at the power set.', 'Held back: the supply voltage is low.', 'Held back: the radio gives no reason.']);
});

test('a channel over 20 W is not a channel\'s watts', () => {
  assert.equal(O.chanParse(O.chanTags({ watts_dw: 200 }), true).watts_dw, 200);
  assert.throws(() => O.chanParse(O.chanTags({ watts_dw: 201 }), true));
});

test('the power box: watts, a saved step, steps by the radio\'s row, and a band that gives less', () => {
  const st = { power_dw: 50, power_step: 9, drive_dw: 50, top_dw: 145, step_top: 30, step_fm_top: 25 };
  let v = O.wattsView(st, false, false);
  assert.deepEqual([v.label, v.value, v.steps, v.note], ['Power, W', '5', false, '']);
  v = O.wattsView(Object.assign({}, st, { power_dw: 200, drive_dw: 145 }), false, false);
  assert.equal(v.value, '20'); assert.equal(v.note, 'This band gives 14.5 W at most.');
  // watts-join: a guess here, by STATE's flag: said of the watts and of the band's most, and once of a step
  const far = more => O.wattsView(Object.assign({}, st, { flags: 0x49 }, more), false, false).note;
  assert.equal(far({}), 'Gives about 5 W here: a guess, not measured.');
  assert.equal(far({ drive_dw: 40 }), 'Gives about 4 W here: a guess, not measured.');     // held by the watt protection
  assert.equal(far({ power_dw: 200, drive_dw: 145 }), 'This band gives about 14.5 W at most.');
  assert.equal(far({ power_dw: 0, drive_dw: 32 }), 'Step 9 is set, about 3.2 W.');
  assert.equal(O.wattsView(Object.assign({}, st, { flags: 0x3F }), false, false).note, '');
  v = O.wattsView(Object.assign({}, st, { power_dw: 0, drive_dw: 32 }), false, false);
  assert.equal(v.value, '3.2'); assert.equal(v.note, 'Step 9 is set, about 3.2 W.');
  v = O.wattsView({ power_dw: 0, power_step: 9 }, false, false);           // 2 m: the radio doesn't say
  assert.equal(v.value, ''); assert.equal(v.note, 'Step 9 is set.');
  v = O.wattsView(Object.assign({}, st, { power_dw: 0 }), true, true);
  assert.deepEqual([v.label, v.max, v.value, v.steps], ['Power step, 1-25', 25, '9', true]);
});

test('a write: watts alone to a radio that takes them, the step to an older one, never a figure it can\'t read', async () => {
  const write = async (c, before, info) => { const s = radio(); const r = await C.writeChanged(s, [before], [c], '1.1', info); return { sent: s.sent, errors: r.errors }; };
  const at0 = c => Object.assign(c, { index: 0 }), was = at0(chan({ power_step: 0 }));
  let r = await write(at0(chan({ watts_dw: 50, power_step: 6 })), was, NEW);
  assert.equal(r.sent[0].watts_dw, 50); assert.equal(r.sent[0].power_step, undefined);
  r = await write(at0(chan({ watts_dw: 50, power_step: 6 })), was, OLD);
  assert.equal(r.sent[0].watts_dw, undefined); assert.equal(r.sent[0].power_step, 6);
  r = await write(at0(chan({ watts_dw: 50 })), was, OLD);
  assert.equal(r.sent.length, 0); assert.match(String(r.errors[0].error), /power as a step/);
  r = await write(at0(chan({ power_step: 6 })), at0(chan({ power_step: 6, watts_dw: 50 })), NEW);   // the step the radio keeps beside 5 W, picked as a step
  assert.equal(r.sent[0].watts_dw, 0); assert.equal(r.sent[0].power_step, 6);
  r = await write(at0(chan({ watts_dw: 50, power_step: 6 })), at0(chan({ watts_dw: 50, power_step: 2 })), NEW);
  assert.equal(r.sent.length, 0);                                          // the same watts: nothing to write
});

test('the table and the bulk edit', () => {
  const c = chan({ watts_dw: 50, power_step: 6 });
  assert.equal(C.powerValue(c, NEW), 'w50'); assert.equal(C.powerValue(c, OLD), '6');
  assert.deepEqual(C.powerOptions(NEW, 30).length, 1 + 46 + 30);
  assert.ok(C.powerOptions(NEW, 30).some(([t, v]) => t === '0.5 W' && v === 'w5'));
  C.setPower(c, 's7', NEW); assert.deepEqual([c.watts_dw, c.power_step], [0, 7]);
  C.setPower(c, 'w150', NEW); assert.deepEqual([c.watts_dw, c.power_step], [150, undefined]);
  assert.deepEqual(C.bulkPower('5', NEW, 30), { watts_dw: 50, power_step: undefined });
  assert.deepEqual(C.bulkPower('step 12', NEW, 30), { watts_dw: 0, power_step: 12 });
  assert.deepEqual(C.bulkPower('0', NEW, 30), { watts_dw: 0, power_step: 0 });
  for (const v of ['25', '', 'x', 'step 31', '0.04x']) assert.ok(C.bulkPower(v, NEW, 30).error, v);
  assert.deepEqual(C.bulkPower('5', OLD, 25), { power_step: 5 });
});

test('CSV: watts there and back, a file without the column, and an older radio', () => {
  const work = [chan({ watts_dw: 50, power_step: 6 }), chan({ index: 4, power_step: 9, watts_dw: 0 }), chan({ index: 5, watts_dw: 150 })];
  const csv = C.exportCsv(work), back = C.parseCsv(csv, NEW).map(r => r.chan);
  assert.deepEqual(back.map(c => [c.watts_dw || 0, c.power_step]), [[50, 6], [0, 9], [150, 1]]);   // 1: less, for an app that reads steps only
  assert.deepEqual(C.parseCsv(csv, OLD).map(r => [r.chan.watts_dw, r.chan.power_step]), [[undefined, 6], [undefined, 9], [undefined, 1]]);
  const old = 'Channel,Name,RX MHz,TX MHz,Mode,Power step\r\n3,A,14.2,14.2,USB,6\r\n';
  assert.equal(C.parseCsv(old, NEW)[0].chan.watts_dw, undefined); assert.equal(C.parseCsv(old, NEW)[0].chan.power_step, 6);
  const only = 'Channel,Name,RX MHz,TX MHz,Mode,Power W\r\n3,A,14.2,14.2,USB,2.3\r\n';
  assert.equal(C.parseCsv(only, NEW)[0].chan.watts_dw, 20);
  assert.match(C.parseCsv(only, OLD)[0].error, /power as a step/);
  assert.match(C.parseCsv(only.replace('2.3', '50'), NEW)[0].error, /0\.1 to 20/);
  assert.match(C.parseCsv(only.replace('2.3', 'x'), NEW)[0].error, /0\.1 to 20/);
});

test('the demo radio lists neither power tag: its channels keep one of four levels', async () => {
  const { DemoRadio } = require('../demo.js'), out = [], d = new O.Decoder(), r = new DemoRadio();
  r.connect(b => out.push(...d.feed(b)));
  r.receive(O.encode(T.HELLO, 1, { major: O.VERSION.major, minor: O.VERSION.minor, max_payload: 1024, name: 'x' }), 0);
  r.receive(O.encode(T.CHAN_INFO_GET, 2, {}), 0);
  const info = O.decodePayload(T.CHAN_INFO, out.find(f => f.type === T.CHAN_INFO).payload);
  assert.equal(C.watts(info), false); assert.equal(C.steps(info), false); assert.equal(info.power_dw.length, 4);
});

test('CHIRP: watts out and in on a radio that keeps them, none on an older one', () => {
  const text = C.exportChirp([chan({ mode: 5, watts_dw: 50, power_step: 6 })], NEW).text;
  assert.match(text, /5\.0W/);
  assert.equal(C.parseCsv(text, NEW)[0].chan.watts_dw, 50);
  assert.equal(C.parseCsv(text, OLD)[0].chan.watts_dw, undefined);
  assert.equal(C.parseCsv(text.replace('5.0W', '50W'), NEW)[0].chan.watts_dw, undefined);
});

test('a backup: watts restored, an older file as before, and to an older radio the step', () => {
  const R = { model: 6, variant: 2 }, blank = [0, 1, 2, 3].map(i => ({ index: i, rx_hz: 0 }));
  const text = C.backup([blank[0], blank[1], blank[2], chan({ watts_dw: 50, power_step: 6 })], R);
  let p = C.restorePlan(text, blank, R, NEW);
  assert.equal(p.refused.length, 0); assert.equal(p[0].after.watts_dw, 50);
  p = C.restorePlan(text, blank, R, OLD);
  assert.equal(p[0].after.watts_dw, undefined); assert.equal(p[0].after.power_step, 6);
  const old = C.backup([blank[0], blank[1], blank[2], chan({ power_step: 6 })], R);
  p = C.restorePlan(old, [blank[0], blank[1], blank[2], chan({ watts_dw: 50, power_step: 6 })], R, NEW);
  assert.equal(p[0].after.watts_dw, 0); assert.equal(p[0].after.power_step, 6);
  assert.match(C.changeText(chan({ watts_dw: 50, power_step: 6 }), p[0].after, NEW), /power in watts 5 W to by step/);
  p = C.restorePlan(old, [blank[0], blank[1], blank[2], chan({ watts_dw: 0, power_step: 6 })], R, NEW);
  assert.equal(p.length, 0);                                               // nothing differs
});

test('a figure the power box can\'t send: the power in use goes back in the box, the reason beside it', async () => {
  const app = require('fs').readFileSync(require('path').join(__dirname, '..', 'app.js'), 'utf8');
  const set = app.match(/ {2}let stepDown = 0;[^]*?\n {2}}\n/)[0], box = app.match(/ {2}let arrows = false;[^]*?\n {2}};\n/)[0];
  const note = app.match(/ {4}if \(pn\) \{ pn\.textContent = [^\n]*\n/)[0];
  const st = { mode: 1, power_dw: 50, power_step: 9, drive_dw: 50, top_dw: 145, step_top: 30, step_fm_top: 25 };
  const page = (state, watts) => {
    const sent = [], pn = {}, ui = { power: { value: '', addEventListener() {} } };
    const session = { setState: async f => { sent.push(f); return Object.assign({}, state, f); } };
    // showState leaves the box alone, as it does while the box has the focus
    const type = new Function('O', 'ui', 'session', 'state', 'pn', 'control', 'sayPower', 'say', 'watts',
      'let wanted = null, busy = false, powerSteps = true;' + set + box + 'powerWatts = watts;'
      + 'function showState() { const view = watts ? O.wattsView(state, false, state.mode === 5) : null;\n' + note + '}'
      + 'return async v => { ui.power.value = v; ui.power.onchange(); await new Promise(r => setTimeout(r, 5)); };')(O, ui, session, state, pn, () => true, () => {}, assert.fail, watts);
    return { sent, pn, ui, type };
  };
  let p = page(st, true);
  for (const v of ['25', '20.1', '0', '0.04', '-1', '']) {
    await p.type(v);
    assert.deepEqual([v, p.sent.length, p.ui.power.value, p.pn.textContent, p.pn.hidden], [v, 0, '5', 'Not sent: the power is 0.1 to 20 W.', false]);
  }
  await p.type('10');
  assert.deepEqual(p.sent, [{ power_dw: 100 }]); assert.equal(p.pn.textContent, ''); assert.equal(p.pn.hidden, true);
  p = page(Object.assign({}, st, { power_dw: 0, drive_dw: 32 }), true);      // a step set: its watts, and both lines
  await p.type('25');
  assert.equal(p.ui.power.value, '3.2'); assert.equal(p.pn.textContent, 'Not sent: the power is 0.1 to 20 W. Step 9 is set, about 3.2 W.');
  p = page(st, false);
  await p.type('31');
  assert.deepEqual([p.sent.length, p.ui.power.value, p.pn.textContent], [0, '9', 'Not sent: the step here is 1 to 30.']);
  await p.type('30');
  assert.deepEqual(p.sent, [{ power_step: 30 }]); assert.equal(p.pn.textContent, '');
  p = page(Object.assign({}, st, { mode: 5 }), false);                       // FM's own top
  await p.type('26');
  assert.deepEqual([p.sent.length, p.ui.power.value, p.pn.textContent], [0, '9', 'Not sent: the step here is 1 to 25.']);
});

test('vu-watts: 2 m and 70 cm: the band\'s own most, the least said, and an older radio as before', () => {
  const s = { tx_hz: 146520000, flags: 0x40, power_step: 20, power_dw: 25, drive_dw: 25, top_dw: 35 };
  assert.equal(O.wattsView(s, false, true).max, 3.5);
  assert.equal(O.wattsView(s, false, true).value, '2.5');
  assert.match(O.wattsView({ ...s, power_dw: 150, drive_dw: 35 }, false, true).note, /^This band gives about 3\.5 W at most\.$/);
  assert.equal(O.wattsView({ ...s, power_dw: 10, drive_dw: 20 }, false, true).note, 'The least here is about 2 W.');
  assert.equal(O.wattsView({ ...s, drive_dw: 0, top_dw: 0 }, false, true).max, 20); // an older radio: no top there
  assert.equal(O.wattsView({ ...s, tx_hz: 14200000, top_dw: 180 }, false, true).max, 20); // HF as it was
});
