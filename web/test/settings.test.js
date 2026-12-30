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
  const radio = new DemoRadio({ tree: require('./fixtures/old-tree.js') });   // with UHSDR's old menu under the table
  if (caps !== undefined) radio.caps = caps;
  const s = new Session(new DemoTransport({ radio, now: () => clock.t, auto: false }), { name: 'node test', now: () => clock.t });
  await s.open();
  return { radio, s };
}
async function control(radio, s) { s.askControl(); await flush(); radio.operatorAccept(); await flush(); assert.equal(s.access, O.Access.CONTROL); }
const S = require('../settings.js');
const Table = require('../settings-table.js');
const { Sender } = require('../cw.js');

test('the menu read, a step and a set, a refused value', async () => {
  const { radio, s } = await connected();
  const st = new S.Settings();
  await st.read(s);
  assert.equal(st.items.length, 47 + Table.groups.length + Table.rows.length);   // app-settings-rows: UHSDR's 47 under "UHSDR menu", then every group and row of settings.c // app-strip: the Mode row (0x1031) in its group // apps-fix-2: Broadcast FM's group and its 2 rows // acall-2: A-CALL's group, its 8 slot on and 8 slot text rows // settings-move-9: Modes and its text row, the FT8 station // and the settings table's 5 groups, 9 rows and "UHSDR menu" (settings-link) // with DECODER (send-web), the DSP group's 7 items (noise-tools-4) and the Crypt and hop group's 5 (demo-caps)
  assert.equal(st.groups().length, 7);
  assert.deepEqual([...new Set(st.items.map(i => i.kind))].sort(), [0, 1, 2, 3, 4, 5, 6]);
  assert.ok(st.items.some(i => i.tx) && st.items.some(i => i.restart) && st.items.some(i => !i.on));
  assert.equal(st.byId.get(11).value.text, '50%');
  assert.equal(st.byId.get(50).value.flags & O.SF.NUMBER, 0);
  await assert.rejects(st.step(s, 11, 1), e => e.code === O.Err.LISTEN_ONLY);
  await control(radio, s);
  assert.equal((await st.step(s, 11, 3)).value.text, '53%');
  assert.equal((await st.step(s, 11, 100)).value.value, 100, 'a step stops at the end');
  assert.equal((await st.set(s, 10, 0)).value.text, 'off');
  await assert.rejects(st.set(s, 11, 101), e => e.code === O.Err.BAD_VALUE);
  await assert.rejects(st.step(s, 50, 1), e => e.code === O.Err.BAD_VALUE, 'info is read only');
  await assert.rejects(st.set(s, 999, 1), e => e.code === O.Err.BAD_VALUE);
  assert.equal(radio.menu.find(m => m.item === 11).value, 100, 'the refused set changed nothing');
  const gain = st.search('tx gain');   // app-settings-rows: the table's TX gain rows too
  assert.ok(gain.some(i => i.item === 20) && gain.every(i => /tx/i.test(st.path(i) + ' ' + i.value.text) && /gain/i.test(st.path(i) + ' ' + i.value.text)));
});

test('a power row refused with a reason shows the reason (fix-66-4, Q10)', async () => {
  const st = new S.Settings();
  const refuse = detail => ({ request: () => Promise.reject(Object.assign(new O.OprotoError(3, 'The radio refused SET_VALUE.'), { detail })) });
  await assert.rejects(st.set(refuse(1), 0x1010, 300), e => S.errorText(e) === 'the power in watts is over the watt protection');
  await assert.rejects(st.step(refuse(2), 0x1011, -1), e => S.errorText(e) === 'the watt protection is under the power in watts');
  await assert.rejects(st.set(refuse(0), 0x1010, 5), e => S.errorText(e) === 'bad value', 'no reason: the code\'s text');
});

test('a text row: set by SET_TEXT, refused past its length or on a row that isn\'t text (settings-move-9)', async () => {
  const { radio, s } = await connected();
  const st = new S.Settings();
  await st.read(s);
  const id = 0x4000 + 525;
  assert.equal(st.byId.get(id).kind, 6);
  assert.equal(st.byId.get(id).value.text, 'X1DEMO FN00');
  await control(radio, s);
  assert.equal((await st.setText(s, id, 'X2TEST FN01')).value.text, 'X2TEST FN01');
  await assert.rejects(st.setText(s, id, 'X'.repeat(17)), e => e.code === O.Err.BAD_VALUE, 'longer than the row holds');
  await assert.rejects(st.setText(s, 11, 'A'), e => e.code === O.Err.BAD_VALUE, 'not a text row');
  assert.equal(radio.menu.find(m => m.item === id).value, 'X2TEST FN01', 'the refused texts changed nothing');
});

test('a TX setting is busy while keyed, and a change on the radio is pushed', async () => {
  const { radio, s } = await connected();
  const st = new S.Settings();
  await st.read(s);
  await control(radio, s);
  radio.keyed = true;
  await assert.rejects(st.step(s, 20, 1), e => e.code === O.Err.BUSY);
  radio.keyed = false;
  const seen = [];
  s.on('setting', f => seen.push(st.apply(f)));
  radio.operatorSet(32, 650);
  await flush();
  assert.equal(seen.length, 1);
  assert.equal(st.byId.get(32).value.text, '650 Hz');
});

test('a key press and hold: refused while listen-only, accepted with control', async () => {
  const { radio, s } = await connected();
  const p = new S.Panel(s);
  await assert.rejects(p.press('MODE'), e => e.code === O.Err.LISTEN_ONLY);
  await assert.rejects(p.hold('UP'), e => e.code === O.Err.LISTEN_ONLY);
  assert.equal(radio.keysDone.length, 0);
  await control(radio, s);
  const mode = radio.state.mode;
  assert.deepEqual(await p.press('MODE'), { key: O.KEYS.MODE, action: O.KeyAction.PRESS });
  assert.equal(radio.state.mode, (mode + 1) % 8);
  await p.hold('UP');
  assert.deepEqual([...p.held], ['UP']);
  await p.releaseAll();
  const rx = radio.state.rx_hz;
  await p.turn(-2);
  assert.equal(radio.state.rx_hz, rx - 200);
  assert.deepEqual(radio.keysDone.slice(1), [[O.KEYS.UP, 1], [O.KEYS.UP, 2], [O.KEYS.ENCODER, 3]]);
  await assert.rejects(p.press('NOPE'));
});

test('settings back up beside the channels and restore with the list of changes', async () => {
  const { radio, s } = await connected();
  const st = new S.Settings();
  await st.read(s);
  const file = S.backup(st, s.radio, C.backup([], s.radio));
  assert.equal(JSON.parse(file).format, 'pmr171-channels');
  await control(radio, s);
  await st.set(s, 11, 80); await st.set(s, 20, 0); await st.set(s, 42, 0);
  const plan = st.plan(S.readBackup(file, s.radio));
  assert.deepEqual(plan.changes.map(c => [c.label, c.before, c.after, c.tx]),
    [['Receive / RF gain', '80%', '50%', false], ['Transmit / TX audio gain', '0 dB', '-12 dB', true], ['Display / S-meter in dBm', 'off', 'on', false]]);
  const r = await st.restore(s, plan, false);
  assert.deepEqual([r.done, r.skipped, r.errors.length], [2, 1, 0]);
  assert.equal(radio.menu.find(m => m.item === 20).value, 0, 'TX settings stay unless asked');
  await st.restore(s, st.plan(S.readBackup(file, s.radio)), true);
  assert.equal(st.plan(S.readBackup(file, s.radio)).changes.length, 0);
  const bad = JSON.parse(file); bad.settings[0].value = 1;
  assert.throws(() => S.readBackup(JSON.stringify(bad), s.radio), /checksum/);
  assert.throws(() => S.readBackup(file, { model: 99 }), /model/);
});

test('text rows (JS8 INFO text) go in the backup and come back', async () => {
  const { radio, s } = await connected();
  const st = new S.Settings(), INFO = 0x4000 + 997;
  await st.read(s);
  await control(radio, s);
  await st.setText(s, INFO, 'QCX 5W DIPOLE');
  const file = S.backup(st, s.radio), row = JSON.parse(file).settings.find(x => x.item === INFO);
  assert.deepEqual([row.text, row.kind], ['QCX 5W DIPOLE', 6]);
  assert.equal(st.plan(S.readBackup(file, s.radio)).changes.length, 0);
  await st.setText(s, INFO, '');
  const plan = st.plan(S.readBackup(file, s.radio));
  assert.deepEqual(plan.changes.map(c => [c.item, c.before, c.after, c.tx]), [[INFO, 'empty', 'QCX 5W DIPOLE', false]]);
  const r = await st.restore(s, plan, false);
  assert.deepEqual([r.done, r.skipped, r.errors.length], [1, 0, 0]);
  assert.equal(st.byId.get(INFO).value.text, 'QCX 5W DIPOLE');
  // an empty one in the file empties the radio's; an older file has none and leaves it; a number never lands on a text row
  const empty = st.plan([{ item: INFO, label: 'Modes / JS8 INFO text', value: 0, text: '', kind: 6 }]);
  assert.deepEqual((await st.restore(s, empty, false)).done, 1);
  assert.equal(st.byId.get(INFO).value.text, 'factory', 'the word the radio shows for none');
  assert.equal(JSON.parse(S.backup(st, s.radio)).settings.find(x => x.item === INFO).text, '', 'which is never saved as the text');
  assert.deepEqual([st.plan([]).changes.length, st.plan([{ item: INFO, label: 'x', value: 0, text: '0' }]).missing.length], [0, 1]);
});

test('a version 1 backup finds the table rows its UHSDR items went to (V1)', () => {
  const st = new S.Settings();
  const row = (key, label, min, max, value) =>
    ({ kind: 1, item: 0x4000 + key, parent: 0xD004, label, value: { item: 0x4000 + key, min, max, value, text: String(value) } });
  st.items = [{ kind: 0, item: 0xD004, parent: 0, label: 'Receive' }, row(497, 'Brightness', 0, 5, 0), row(375, 'AGC', 0, 5, 2),
    row(648, 'Notch width', 10, 600, 100), row(506, 'VOX', 0, 1, 0)];
  st.byId = new Map(st.items.map(i => [i.item, i]));
  const { changes, missing } = st.plan([
    { item: 0x123, label: 'Display / BACKLIGHT', value: 4, text: '4' },
    { item: 0x124, label: 'Base / AGC WDSP Mode', value: 4, text: 'FAST' },
    { item: 0x125, label: 'Base / DSP Notch Width', value: 200, text: '200Hz' },
    { item: 0x126, label: 'Base / VOX_EN', value: 1, text: 'ON' },
    { item: 0x127, label: 'Base / Not a setting', value: 1, text: '1' }]);
  assert.deepEqual(changes.map(c => [c.item - 0x4000, c.value]), [[497, 1], [375, 4], [648, 200], [506, 1]]);
  assert.deepEqual(missing.map(m => m.item), [0x127]);
});

test('a restore turns VOX on only with the TX settings (review-353-2 M2)', async () => {
  const make = (vox, level) => {
    const st = new S.Settings(), sent = [];
    const row = (key, label, max, value) =>
      ({ kind: 1, item: 0x4000 + key, parent: 0xD003, label, tx: false, value: { item: 0x4000 + key, min: 0, max, value, text: String(value) } });
    st.items = [{ kind: 0, item: 0xD003, parent: 0, label: 'Transmit' }, row(506, 'VOX', 1, vox), row(507, 'VOX level', 100, level)];
    st.byId = new Map(st.items.map(i => [i.item, i]));
    st.set = async (session, item, value) => { sent.push([item - 0x4000, value]); };
    return { st, sent };
  };
  const file = (vox, level) => [{ item: 0x4000 + 506, label: 'Transmit / VOX', value: vox, text: '' }, { item: 0x4000 + 507, label: 'Transmit / VOX level', value: level, text: '' }];
  for (const [had, want, withTx, sets] of [
    [[0, 10], [1, 10], false, []], [[0, 10], [1, 10], true, [[506, 1]]],   // on: only with the tick
    [[1, 0], [1, 10], false, []], [[1, 0], [1, 10], true, [[507, 10]]],    // the level up from 0 turns it on too
    [[1, 10], [0, 10], false, [[506, 0]]], [[1, 10], [1, 0], false, [[507, 0]]],   // off never waits
    [[1, 10], [1, 20], false, [[507, 20]]]]) {
    const { st, sent } = make(...had);
    await st.restore(null, st.plan(file(...want)), withTx);
    assert.deepEqual(sent, sets, had + ' to ' + want + (withTx ? ', ticked' : ''));
  }
  // a version 1 file, by its old label
  for (const [to, tx] of [[1, true], [49, true], [60, false], [0, false]]) {   // review-353-3 L3: a lower level hears more
    const c = make(1, 50).st.plan(file(1, to)).changes;
    assert.deepEqual(c.map(x => [x.value, !!x.tx]), [[to, tx]], 'level 50 to ' + to);
  }
  const { st, sent } = make(0, 10), old = [{ item: 0x126, label: 'Base / VOX_EN', value: 1, text: 'ON' }];
  const r = await st.restore(null, st.plan(old), false);
  assert.deepEqual([sent, r.skipped], [[], 1]);
});

test('watts-app: watts under 1 W in a file are left out on a radio that would store them and refuse to key', () => {
  const st = new S.Settings(), item = 0x4000 + 989, pct = 0x4000 + 1014;
  const row = (i, label, value, max) => ({ kind: 2, item: i, parent: 0xD004, label, tx: true, value: { item: i, min: 0, max, value, text: String(value) } });
  const plan = (rows, value) => {
    st.items = [{ kind: 0, item: 0xD004, parent: 0, label: 'TX' }, ...rows]; st.byId = new Map(st.items.map(i => [i.item, i]));
    const p = st.plan([{ item, label: 'TX / Power in watts', value, text: String(value) }]);
    return [p.changes.map(c => c.value), p.missing.length];
  };
  const old = [row(item, 'Power in watts', 50, 200)], now = [...old, row(pct, '100 % means 20 W', 0, 1)];
  assert.deepEqual([plan(old, 5), plan(old, 10), plan(old, 0)], [[[], 1], [[10], 0], [[0], 0]]);
  assert.deepEqual([plan(now, 5), plan(now, 1)], [[[5], 0], [[1], 0]]);
});

test('fix-214-lo-2: a restored value outside the live range is sent clamped and reported as clamped, not missing', () => {
  const st = new S.Settings();
  const row = (key, label, min, max, value) =>
    ({ kind: 1, item: 0x4000 + key, parent: 0xD004, label, value: { item: 0x4000 + key, min, max, value, text: String(value) } });
  // Tune power in FM: the radio keeps 5 to 30
  st.items = [{ kind: 0, item: 0xD004, parent: 0, label: 'TX' }, row(700, 'Tune power', 5, 30, 10), row(701, 'Point step', 0, 25, 5),
    row(702, 'Mic gain', 0, 50, 0)];
  st.byId = new Map(st.items.map(i => [i.item, i]));
  const p = st.plan([
    { item: 0x4000 + 700, label: 'TX / Tune power', value: 0, text: '0' },
    { item: 0x4000 + 701, label: 'TX / Point step', value: 30, text: '30' },
    { item: 0x4000 + 702, label: 'TX / Mic gain', value: -3, text: '-3' },
    { item: 0x4000 + 702, label: 'TX / Mic gain', value: 'loud', text: 'loud' }]);
  assert.deepEqual(p.changes.map(c => [c.item - 0x4000, c.value, c.clamped]), [[700, 5, '5'], [701, 25, '25']]);
  assert.deepEqual(p.clamped.map(c => [c.item - 0x4000, c.saved, c.to, c.change]), [[700, '0', '5', true], [701, '30', '25', true], [702, '-3', '0', false]]);
  assert.deepEqual(p.missing.map(m => m.text), ['loud']);
  // in range: sent as saved, nothing clamped
  const q = st.plan([{ item: 0x4000 + 700, label: 'TX / Tune power', value: 20, text: '20' }]);
  assert.deepEqual([q.changes.map(c => [c.value, c.clamped]), q.clamped.length], [[[20, null]], 0]);
});

test('a stored value outside the live range stays as it is (Tune power 30, stored as 0, in FM on a top-30 board)', () => {
  const st = new S.Settings(), item = 0x4000 + 313;
  st.items = [{ kind: 0, item: 0xD004, parent: 0, label: 'TX' },
    { kind: 1, item, parent: 0xD004, label: 'Tune power', tx: true, value: { item, min: 5, max: 30, value: 0, text: '30' } }];
  st.byId = new Map(st.items.map(i => [i.item, i]));
  const p = st.plan([{ item, label: 'TX / Tune power', value: 0, text: '30' }]);
  assert.deepEqual([p.changes, p.clamped, p.missing], [[], [], []]);
  // another stored value: the file's is still held to the range
  st.byId.get(item).value.value = 12;
  assert.deepEqual(st.plan([{ item, label: 'TX / Tune power', value: 0, text: '30' }]).changes.map(c => c.value), [5]);
});

test('review-n9-c 3: a list\'s field is never blank: a value under its lowest choice shows as that choice', () => {
  const st = new S.Settings(), item = 0x4000 + 313, choices = Array.from({ length: 26 }, (_, n) => String(25 - n));
  const i = { kind: 1, item, label: 'Tune power', tx: true, desc: { choices, step: 1, unit: '', help: '' }, value: { item, min: 5, max: 30, value: 0, text: '30' } };
  const texts = () => st.controlOf(i).options.filter(o => String(o.value) === st.fieldValue(i)).map(o => o.text);
  assert.deepEqual(texts(), ['25']);
  i.value.value = 10; assert.deepEqual(texts(), ['20']);
  i.value.value = 99; assert.deepEqual(texts(), ['0']);
});

test('review-n9-c 5: a restored value the radio takes as another is listed with what it holds, not counted as set', async () => {
  const st = new S.Settings(), item = 0x4000 + 313;
  const row = (id, label, min) => ({ kind: 1, item: id, parent: 0xD004, label, value: { item: id, min, max: 30, value: 10, text: '20' } });
  st.items = [{ kind: 0, item: 0xD004, parent: 0, label: 'TX' }, row(item, 'Tune power', 0), row(item + 1, 'Other', 0)];
  st.byId = new Map(st.items.map(i => [i.item, i]));
  const plan = st.plan([{ item, label: 'TX / Tune power', value: 2, text: '28' }, { item: item + 1, label: 'TX / Other', value: 3, text: '27' }]);
  // FM since the plan: the radio's range starts at 5 for the first row
  const session = { request: async (t, m) => { const v = m.item === item ? Math.max(5, m.value) : m.value; return { item: m.item, min: 5, max: 30, value: v, text: String(30 - v) }; } };
  const r = await st.restore(session, plan, true);
  assert.deepEqual([r.done, r.held, r.errors], [1, [{ label: 'TX / Tune power', text: '25' }], []]);
});

test('a choice the radio\'s list hasn\'t got is left out, never turned into the list\'s last one', () => {
  const item = 0x4000 + 675, st = new S.Settings();
  const plan = (choices, now, v, text) => {
    st.items = [{ kind: 0, item: 0xD00C, parent: 0, label: 'A-CALL' },
      { kind: 1, item, parent: 0xD00C, label: 'A-CALL mode', tx: true, desc: { choices, step: 1, unit: '', help: '' }, value: { item, min: 0, max: choices.length - 1, value: now, text: choices[now] } }];
    st.byId = new Map(st.items.map(i => [i.item, i]));
    const p = st.plan([{ item, label: 'A-CALL / A-CALL mode', value: v, text }]);
    return [p.changes.map(c => c.value), p.clamped.length, p.missing.map(m => m.text)];
  };
  const old = ['CW', 'RTTY', 'PSK31'];
  for (const now of [0, 1, 2]) assert.deepEqual(plan(old, now, 3, 'Feld Hell'), [[], 0, ['Feld Hell']], 'an older radio on ' + old[now]);
  assert.deepEqual(plan([...old, 'Feld Hell'], 0, 3, 'Feld Hell'), [[3], 0, []]);
  assert.deepEqual(plan(old, 0, 2, 'PSK31'), [[2], 0, []]);
});

test('review-n9-c 6: a TX timer above the row\'s top is left out, never clamped to off', () => {
  const st = new S.Settings(), item = 0x4000 + 437;
  st.items = [{ kind: 0, item: 0xD003, parent: 0, label: 'Transmit' },
    { kind: 2, item, parent: 0xD003, label: 'TX timer', tx: true, value: { item, min: 40, max: 61, value: 60, text: '60 s' } }];
  st.byId = new Map(st.items.map(i => [i.item, i]));
  const p = v => { const q = st.plan([{ item, label: 'Transmit / TX timer', value: v, text: v + ' s' }]); return [q.changes.map(c => c.value), q.missing.length]; };
  assert.deepEqual([p(120), p(62), p(61), p(45), p(10)], [[[], 1], [[], 1], [[61], 0], [[45], 0], [[40], 0]]);
  // tx-timer-long: a file's words, onto a radio to test.14 and onto one with the longer choices
  const w = (v, text) => { const q = st.plan([{ item, label: 'Transmit / TX timer', value: v, text }]); return [q.changes.map(c => [c.value, c.after]), q.missing.length, (q.refused || []).length]; };
  assert.deepEqual([w(64, '5 min'), w(61, 'off'), w(45, '45 s')], [[[], 1, 0], [[[61, 'off']], 0, 0], [[[45, '45 s']], 0, 0]]);
  const choices = [...Array.from({ length: 21 }, (_, n) => 40 + n + ' s'), 'off', '2 min', '3 min', '5 min', '10 min'];
  st.items[1] = { kind: 1, item, parent: 0xD003, label: 'TX timer', tx: true, desc: { choices, step: 1, unit: '', help: '' }, value: { item, min: 40, max: 65, value: 60, text: '60 s' } };
  st.byId = new Map(st.items.map(i => [i.item, i]));
  assert.deepEqual([w(64, '5 min'), w(61, 'off'), w(45, '45 s'), w(66, '20 min')], [[[[64, '5 min']], 0, 0], [[[61, 'off']], 0, 0], [[[45, '45 s']], 0, 0], [[], 1, 0]]);
});

test('a lost SET_DESC reply after a range change: the choices are read again, never old names on the new range', async () => {
  const st = new S.Settings(), item = 0x4000 + 313, name = v => String(30 - v);
  const names = lo => Array.from({ length: 31 - lo }, (_, n) => name(lo + n));
  let lo = 0, lose = false;
  st.items = [{ kind: 0, item: 0xD004, parent: 0, label: 'TX' },
    { kind: 1, item, parent: 0xD004, label: 'Tune power', tx: true, live: true, bound: '0/30', desc: { choices: names(0), step: 1, unit: '', help: '' },
      value: { item, min: 0, max: 30, value: 10, text: '20' } }];
  st.byId = new Map(st.items.map(i => [i.item, i]));
  st.desc = async (s, i) => { if (lose) { lose = false; throw new Error('no reply'); } i.desc = { choices: names(lo), step: 1, unit: '', help: '' }; };
  const session = { request: async () => ({ item, min: lo, max: 30, value: 10, text: '20' }) };
  st.boundWant = 'FM'; st.boundAt = 'USB';
  lo = 5; lose = true;
  await assert.rejects(st.reboundPass(session));
  await st.reboundPass(session);
  const c = st.controlOf(st.byId.get(item));
  assert.equal(c.options.find(o => o.text === '20').value, 10);
  assert.equal(c.options[0].value, 5);
});

test('fix-344-3: Tune power\'s choices start at the reported lowest; each sends its own value and names its own', async () => {
  // the radio's names: value v is "30 - v", 30 "as TX power"; SET_DESC sends those of the live range, lowest first
  const name = v => v === 30 ? 'as TX power' : String(30 - v);
  for (const lo of [5, 0]) {   // in FM on a top-30 board, and outside FM
    const st = new S.Settings(), item = 0x4000 + 313, names = [];
    for (let v = lo; v <= 30; v++) names.push(name(v));
    st.items = [{ kind: 0, item: 0xD004, parent: 0, label: 'TX' },
      { kind: 1, item, parent: 0xD004, label: 'Tune power', tx: true, desc: { choices: names, step: 1, unit: '', help: '' },
        value: { item, min: lo, max: 30, value: 10, text: name(10) } }];
    st.byId = new Map(st.items.map(i => [i.item, i]));
    const c = st.controlOf(st.byId.get(item));
    assert.equal(c.kind, 'select');
    assert.deepEqual(c.options.map(o => [o.value, o.text]), names.map((t, n) => [lo + n, name(lo + n)]), `lowest ${lo}: each choice its own value`);
    assert.equal(c.options.find(o => o.value === 10).text, '20', `lowest ${lo}: a stored 10 shows as 20`);
    const sent = [];
    const session = { request: async (t, f) => { if (t === O.T.SET_VALUE) sent.push(f.value); throw { code: O.Err.BAD_VALUE }; } };
    for (const o of c.options) {
      const r = await st.change(session, item, o.value, 'set');
      assert.ok(r.sent, `lowest ${lo}: ${o.text} sent`);
      assert.equal(name(sent[sent.length - 1]), o.text, `lowest ${lo}: picking ${o.text} sends its own value`);
    }
    const p = st.plan([{ item, label: 'TX / Tune power', value: 0, text: '0' }]);
    assert.deepEqual(p.clamped.map(x => x.to), lo === 5 ? ['25'] : [], `lowest ${lo}: a saved 0 is clamped to ${name(lo)}`);
  }
});

test('fix-344-5: a mode change reads only the live rows (Tune power, Point step) and Tune power\'s choices again; FM to USB and back, each choice sends its own value', async () => {
  // a radio whose Tune power keeps 5-30 in FM (mode 5) and 0-30 outside it; Mic gain's range never moves, nor here Point step's
  const name = v => (v === 30 ? 'as TX power' : String(30 - v)), tp = 0x4000 + 313, mic = 0x4000 + 78, pt = 0x1038;
  assert.deepEqual(Table.live.slice().sort(), [pt, tp].sort(), 'the table marks Tune power and Point step live');
  const radio = { mode: 5, tp: 10 }, lo = () => (radio.mode === 5 ? 5 : 0), gets = [];
  const enc = new TextEncoder(), raw = list => { const out = []; for (const t of list) { const b = enc.encode(t); out.push(b.length, ...b); } return Uint8Array.from(out); };
  const setting = item => (item === tp ? { item, min: lo(), max: 30, value: radio.tp, text: name(radio.tp) } : { item, min: 2, max: 99, value: 40, text: '40' });
  const session = {
    state: { mode: 5, step_top: 30, step_fm_top: 25 },
    request: async (t, f) => {
      if (t === O.T.MENU_READ) return { items: [{ kind: 0, item: 0xD003, parent: 0, label: 'Transmit', flags: 0 },
        { kind: 1, item: tp, parent: 0xD003, label: 'Tune power', flags: O.MF.ON | O.MF.TX }, { kind: 2, item: mic, parent: 0xD003, label: 'Mic gain', flags: O.MF.ON },
        { kind: 2, item: pt, parent: 0xD003, label: 'Point step', flags: O.MF.ON | O.MF.TX }] };
      if (t === O.T.SET_GET) { gets.push(f.item); return setting(f.item); }
      if (t === O.T.SET_DESC) {
        const names = [];
        if (f.item === tp) for (let v = lo(); v <= 30; v++) names.push(name(v));
        return { item: f.item, from: 0, count: names.length, step: 1, raw: raw(['', '', ...names]) };
      }
      if (t === O.T.SET_VALUE) { radio.tp = Math.min(30, Math.max(lo(), f.value)); return setting(f.item); }
      throw new Error('not in this test');
    } };
  const st = new S.Settings();
  await st.read(session);
  const pick = async when => {
    const c = st.controlOf(st.byId.get(tp));
    assert.deepEqual(c.options.map(o => o.text), Array.from({ length: 31 - lo() }, (_, n) => name(lo() + n)), `${when}: the live range's choices`);
    for (const o of c.options) {
      const r = await st.change(session, tp, o.value, 'set');
      assert.ok(r.ok, `${when}: ${o.text} set`);
      assert.equal(name(radio.tp), o.text, `${when}: picking ${o.text} sends its own value`);
      assert.equal(st.byId.get(tp).value.text, o.text, `${when}: the radio holds ${o.text}`);
    }
  };
  await pick('FM');
  radio.mode = 1; gets.length = 0;
  let moved = await st.rebound(session, { mode: 1, step_top: 30, step_fm_top: 25 });
  assert.deepEqual([moved.map(i => i.item), gets], [[tp], [tp, pt]], 'a mode change reads only the live rows; Tune power moved');
  await pick('USB');
  radio.mode = 5; gets.length = 0;
  moved = await st.rebound(session, { mode: 5, step_top: 30, step_fm_top: 25 });
  assert.deepEqual([moved.map(i => i.item), gets], [[tp], [tp, pt]], 'back to FM: the live rows again, never Mic gain');
  await pick('FM again');
  gets.length = 0;
  moved = await st.rebound(session, { mode: 5, step_top: 30, step_fm_top: 25, rx_hz: 7074000 });
  assert.deepEqual([moved, gets], [[], []], 'the same mode and tops read nothing');
});

test('CW paces by the radio\'s queue, and clear cancels it', async () => {
  const sent = [];
  const q = new Sender(w => { sent.push(w); return true; });
  q.radio({ queued: 0, room: 20, wpm: 25 });
  q.add('cq cq de x1test');
  assert.equal(q.tick(0), 'cq ');
  assert.equal(q.tick(0), 'cq ');
  assert.equal(q.tick(0), 'de ', 'six characters held: under the low mark');
  assert.equal(q.tick(0), null, 'nine held: waits for the radio');
  q.radio({ queued: 2, room: 18, wpm: 25 });
  assert.equal(q.tick(0), 'x1test ');
  assert.ok(q.sending(0));
  q.radio({ queued: 0, room: 20, wpm: 25 });
  assert.ok(!q.sending(0));
  const { radio, s } = await connected();
  await control(radio, s);
  const states = [];
  s.on('textstate', f => states.push(f));
  s.send(O.T.TEXT_SEND, { target: 1, flags: 0, text: 'TEST TEST' });
  await flush();
  assert.equal(states.at(-1).queued, 9);
  s.send(O.T.TEXT_SEND, { target: 1, flags: O.TS.CLEAR, text: '' });
  await flush();
  assert.deepEqual([states.at(-1).queued, radio.cwq], [0, '']);
});

// apps-fix-2: the table's groups have no fixed count. A-CALL (0xD00C) and Broadcast FM (0xD00D) are table pages on this
// radio, as a later group would be; only the group labelled "UHSDR menu" holds UHSDR's tree, wherever it sits.
test('every table group the radio sends is a page, past 0xD00C too; the UHSDR menu by its label', () => {
  const st = new S.Settings();
  const row = (key, parent, label) => ({ kind: 2, item: 0x4000 + key, parent, label, value: { item: 0x4000 + key, min: 0, max: 15, value: 3, text: '3' } });
  st.items = [{ kind: 0, item: 0xD00B, parent: 0, label: 'System' }, { kind: 0, item: 0xD00C, parent: 0, label: 'A-CALL' },
    row(678, 0xD00C, 'Slot 1 on'), { kind: 0, item: 0xD00D, parent: 0, label: 'Broadcast FM' }, row(514, 0xD00D, 'FM volume'),
    { kind: 0, item: 0xD01F, parent: 0, label: 'Later' }, row(900, 0xD01F, 'Later row'),
    { kind: 0, item: 0xD020, parent: 0, label: 'UHSDR menu' }, { kind: 0, item: 1, parent: 0xD020, label: 'Receive' },
    { kind: 2, item: 10, parent: 1, label: 'RF gain', value: { item: 10, min: 0, max: 100, value: 50, text: '50' } }];
  st.byId = new Map(st.items.map(i => [i.item, i]));
  assert.deepEqual(st.pages().map(p => [p.title, p.rows.map(r => r.item.item)]),
    [['System', []], ['A-CALL', [0x4000 + 678]], ['Broadcast FM', [0x4000 + 514]], ['Later', [0x4000 + 900]]]);
  assert.deepEqual(st.groups().map(g => g.label), ['Receive']);
  assert.equal(st.match({ item: 0x4000 + 514, label: 'Sound / FM volume', value: 5 }), st.byId.get(0x4000 + 514), 'a restore takes FM volume by id');
  const { changes } = st.plan([{ item: 0x4000 + 514, label: 'Sound / FM volume', value: 5, text: '5' }]);
  assert.equal(changes.length, 1);
});

// --- a settings file from someone else: the list shows what is sent, and what can transmit by itself has its own tick ---
const AUTO_ROWS = ['VOX', 'VOX level', 'APRS beacon', 'KISS TNC', 'RS-232 CAT', 'USB control', 'PTT by USB RTS', 'CW beacon', 'Beacon mode', 'A-CALL count', 'CW practice'];
async function demoSettings() {
  const { radio, s } = await connected();
  const st = new S.Settings();
  await st.read(s);
  await control(radio, s);
  const row = label => st.items.find(i => i.label === label && st.inTable(i));
  return { radio, s, st, row };
}

test('an import lists the value that will be sent, never the file\'s own words', async () => {
  const { st, row } = await demoSettings();
  const said = (label, value, text) => {
    const i = row(label), p = st.plan([{ item: i.item, label: 'x', value, text }]);
    return p.changes.length ? p.changes[0].after : p.refused.length ? 'refused' : p.missing.length ? 'missing' : 'none';
  };
  assert.equal(said('APRS beacon', 1, 'every hour or so'), '1 min', 'words this page can\'t read are not repeated');
  assert.equal(said('KISS TNC', 1, undefined), 'on');
  assert.equal(said('Screen sleep', 3, '30 s'), '30 s');
  assert.equal(said('SWR trip', 9, '9:1'), '9:1');
  assert.equal(said('TX timer', 61, 'off'), 'off');
  assert.equal(said('TX range', 2, 'wide open'), 'wide open');
  // a row with no choices or unit to read: its stored value, not the file's words
  assert.equal(st.plan([{ item: 14, label: 'Receive / FM squelch', value: 4, text: 'gentle' }]).changes[0].after, 'stored value 4');
});

test('an import refuses a row whose words and value disagree', async () => {
  const { s, st, row } = await demoSettings();
  const bad = [['APRS beacon', 1, 'off'], ['KISS TNC', 1, 'off'], ['SWR trip', 10, '3:1'], ['TX timer', 61, '60 s'], ['TX timer', 50, 'off'],
    ['Crypt', 1, 'Off'], ['TX range', 2, 'filters'], ['Screen sleep', 3, '3 s'], ['Watt protection', 50, '10 W'], ['Power in watts', 100, '5 W']];
  const list = bad.map(([label, value, text]) => ({ item: row(label).item, label: 'x', value, text }));
  const p = st.plan(list);
  assert.deepEqual(p.refused.map(r => r.item), list.map(x => x.item));
  assert.deepEqual([p.changes.length, p.missing.length], [0, 0]);
  assert.equal((await st.restore(s, p, () => true)).done, 0);
});

test('a radio\'s own backup never disagrees with itself, on every row', async () => {
  const { radio, s, st } = await demoSettings();
  const file = JSON.parse(S.backup(st, s.radio)).settings;
  for (const i of st.items) if (i.value && i.kind >= 1 && i.kind <= 3) i.value.value = i.value.value === i.value.min ? i.value.max : i.value.min;
  for (const i of st.items) if (i.value && i.kind >= 1 && i.kind <= 3) i.value.text = radio.setting({ ...radio.menu.find(m => m.item === i.item), value: i.value.value }, 0).text;
  const p = st.plan(file), rows = file.filter(x => x.kind !== 6);
  assert.deepEqual(p.refused, []);
  assert.ok(p.changes.length > 150, 'most rows are changes: ' + p.changes.length);
  for (const c of p.changes.filter(c => !/^stored value/.test(c.after))) assert.equal(c.after, rows.find(x => x.item === c.item).text, c.label);
});

test('what can transmit by itself, or on another program\'s word, waits for its own tick', async () => {
  const { radio, s, st, row } = await demoSettings();
  const list = AUTO_ROWS.map(label => {
    const i = row(label);
    assert.ok(i, label + ' is in the table');
    i.value = { ...i.value, value: label === 'CW practice' ? 1 : i.value.min };
    if (label === 'VOX level') i.value.value = 0;
    return { item: i.item, label: 'x', value: label === 'CW practice' ? 0 : label === 'A-CALL count' ? 9 : 1, text: '' };
  });
  const p = st.plan(list);
  assert.deepEqual(p.changes.map(c => [c.label.split(' / ').pop(), c.tx, c.auto]), AUTO_ROWS.map(l => [l, true, true]));
  const sent = [];
  st.set = async (_, item) => { sent.push(item); };
  let r = await st.restore(s, p, c => !!c.ticked);
  assert.deepEqual([sent, r.skipped], [[], AUTO_ROWS.length], 'none ticked: none sent');
  p.changes[2].ticked = true;
  r = await st.restore(s, p, c => !!c.ticked);
  assert.deepEqual([sent, r.skipped], [[row('APRS beacon').item], AUTO_ROWS.length - 1]);
  // turning one off is never held up, a longer beacon interval neither
  row('APRS beacon').value.value = 10; row('KISS TNC').value.value = 1;
  const q = st.plan([{ item: row('APRS beacon').item, label: 'x', value: 0, text: 'off' }, { item: row('KISS TNC').item, label: 'x', value: 0, text: 'off' }]);
  assert.deepEqual(q.changes.map(c => [c.tx, c.auto]), [[false, false], [false, false]]);
  assert.deepEqual([30, 5].map(value => st.plan([{ item: row('APRS beacon').item, label: 'x', value, text: '' }]).changes[0].auto), [false, true]);
});

test('Crypt going off, or its key slot changing, waits for its own tick; Crypt coming on does not', async () => {
  const { s, st, row } = await demoSettings();
  const crypt = row('Crypt'), slot = row('Key slot'), c = value => ({ item: crypt.item, label: 'x', value, text: '' }), k = value => ({ item: slot.item, label: 'x', value, text: '' });
  const plan = (on, at, list) => { crypt.value.value = on; slot.value.value = at; return st.plan(list); };
  const of = p => p.changes.map(x => [x.item === crypt.item ? 'Crypt' : 'Key slot', x.tx, x.own, x.auto]);
  assert.deepEqual(of(plan(1, 1, [c(0)])), [['Crypt', true, true, false]], 'off');
  assert.deepEqual(of(plan(0, 1, [c(1)])), [['Crypt', false, false, false]], 'on: none');
  for (const [now, to] of [[1, 2], [3, 1]]) for (const on of [0, 1]) assert.deepEqual(of(plan(on, now, [k(to)])), [['Key slot', true, true, false]], 'slot ' + now + ' to ' + to + ', Crypt ' + on);
  assert.deepEqual(of(plan(0, 1, [c(1), k(2)])), [['Crypt', false, false, false], ['Key slot', true, true, false]], 'on with another slot: the slot\'s tick');
  assert.deepEqual(of(plan(1, 1, [{ item: 0x141, label: 'Crypt and hop / Crypt key', value: 2, text: '2' }])), [['Key slot', true, true, false]], 'an old file\'s name for it');
  assert.deepEqual(of(plan(1, 1, [c(1), k(1)])), [], 'as the radio has them');

  const p = plan(1, 1, [c(0), k(2), { item: row('Key beep').item, label: 'x', value: row('Key beep').value.value ? 0 : 1, text: '' }]), sent = [];
  st.set = async (_, item) => { sent.push(item); };
  let r = await st.restore(s, p, x => !!x.ticked);
  assert.deepEqual([sent, r.done, r.skipped, r.crypt], [[row('Key beep').item], 1, 2, ['Crypt', 'Key slot']], 'not ticked: not sent, and named');
  assert.equal(S.restored(r), 'Set 1; not ticked, so not changed: Crypt, Key slot.');
  sent.length = 0;
  p.changes.find(x => x.item === crypt.item).ticked = true;
  r = await st.restore(s, p, x => !!x.ticked);
  assert.deepEqual([sent.includes(crypt.item), sent.includes(slot.item), r.crypt], [true, false, ['Key slot']]);
});

test('what a restore did, in one line', () => {
  const r = { done: 4, skipped: 0, crypt: [], errors: [], held: [] };
  assert.equal(S.restored(r), 'Set 4.');
  assert.equal(S.restored({ ...r, skipped: 1 }), 'Set 4; left 1 TX setting as it was.');
  assert.equal(S.restored({ ...r, skipped: 3, crypt: ['Crypt'], held: [{ label: 'a', text: '5' }], errors: [{ label: 'b', error: 'busy' }] }),
    'Set 4; left 2 TX settings as they were; not ticked, so not changed: Crypt; the radio holds another value: a 5; refused: b (busy).');
});

test('TX audio from USB, with VOX on or coming on in the same file: the computer\'s sound keys the radio, so its own tick', async () => {
  const { st, row } = await demoSettings();
  const from = row('TX audio from'), vox = row('VOX'), src = value => ({ item: from.item, label: 'x', value, text: '' }), v = value => ({ item: vox.item, label: 'x', value, text: '' });
  const auto = (now, on, list) => { from.value.value = now; vox.value.value = on; const c = st.plan(list).changes.find(x => x.item === from.item); return [c.tx, c.auto]; };
  for (const usb of [3, 4]) for (const now of [0, 1, 2]) {
    assert.deepEqual(auto(now, 1, [src(usb)]), [true, true], 'VOX on now');
    assert.deepEqual(auto(now, 0, [src(usb), v(1)]), [true, true], 'VOX later in the file');
    assert.deepEqual(auto(now, 0, [v(1), src(usb)]), [true, true], 'VOX earlier in the file');
    assert.deepEqual(auto(now, 1, [v(0), src(usb)]), [true, true], 'VOX on now, off in the file: its own tick still');
    assert.deepEqual(auto(now, 0, [src(usb), { item: 0x126, label: 'Base / VOX_EN', value: 1, text: 'ON' }]), [true, true], 'an old file\'s VOX');
    assert.deepEqual(auto(now, 0, [src(usb)]), [true, false], 'VOX off: a TX setting like the others');
    assert.deepEqual(auto(now, 0, [src(usb), v(0)]), [true, false]);
  }
  assert.deepEqual(auto(3, 1, [src(0)]), [true, false], 'away from USB');
  assert.deepEqual(auto(0, 1, [src(2)]), [true, false], 'a line input: VOX doesn\'t hear it');
  for (const line of [1, 2]) assert.deepEqual(auto(line, 1, [src(0)]), [true, true], 'line in to mic: plain DIGI sends the computer\'s sound on mic');
  assert.deepEqual(auto(1, 0, [src(0)]), [true, false], 'VOX off');
});

test('every row of the table that speaks of sending or keying is sorted: by itself, or not', () => {
  // read one by one, 24 Dec 2026: none of these can start a transmission
  const NOT = ['Key labels', 'Key light', 'Meter', 'TX carrier colour', 'TX meter', 'Knobs follow TX', 'Key beep', 'Beep pitch', 'Volume', 'TX bass', 'TX treble',
    'TX EQ 500 Hz', 'TX EQ 1 kHz', 'TX EQ 2 kHz', 'SAM fade leveler', 'Keyer mode', 'Sidetone level', 'Mode', 'JS8 INFO text', 'All JS8 speeds', 'Koch trainer', 'CW on Mode', 'Digital on Mode',
    'USB to the PC', 'Crypt', 'Key slot', 'Hop', 'Hop pattern', 'A-CALL delay', 'Broadcast FM', 'Screen sleep', 'TX compressor', 'CW speed', 'Keyer weight', 'Satellite tracking'];
  const kinds = new Set([1, 2, 3, 6]);
  const left = Table.rows.filter(r => kinds.has(r[2]) && !(r[3] & 2) && /transmit|\bsend|\bsent\b|\bTX\b|\bkey|\bPTT\b|repl(y|ies)|control at once/i.test(r[4] + ' ' + r[12]))
    .map(r => r[4]).filter(l => !AUTO_ROWS.includes(l) && !NOT.includes(l) && !/^Slot [1-8] (on|text)$/.test(l));
  assert.deepEqual(left, [], 'a new row: can it make the radio transmit by itself? Then settings.js STARTS_TX and AUTO_ROWS, else NOT');
});

test('the import page: a tick of its own for each TX row, and no file word in the list', () => {
  const ui = require('node:fs').readFileSync(require('node:path').join(__dirname, '../settings-ui.js'), 'utf8');
  assert.match(ui, /c\.auto \? ' \(TX: can transmit by itself/);
  assert.equal(ui.split('c.tx && !c.own').length, 3, '"Tick the other TX settings too" shows for, and ticks, only rows without a tick of their own');
  assert.match(ui, /settings\.restore\(session, plan, c => !!c\.ticked\)/);
  assert.match(ui, /\$\('set-plan-tx'\)\.checked = false/);
});

// Aram's review of #414: preamp B holds RF gain to 48, so a gain over it, set first or held to the range of the radio's
// present preamp, came back as 48 or not at all
test('a restore sets the preamp before RF gain, and holds the gain to the range the radio gives then', async () => {
  const GAIN = 0x1000 + 59, AMP = 0x1000 + 62;
  for (const narrows of [false, true])                 // the radio's range for the row: 0 to 100 always, or to 48 with preamp B
    for (const [was, saved] of [[[1, 48], [0, 60]], [[1, 20], [0, 60]], [[0, 80], [1, 40]], [[1, 48], [0, 200]]]) {
      const held = { [AMP]: was[0], [GAIN]: was[1] }, asked = [];
      const top = id => (id === AMP ? 1 : narrows && held[AMP] ? 48 : 100);
      const row = id => ({ item: id, flags: O.SF.NUMBER, value: held[id], min: 0, max: top(id), text: id === AMP ? 'AB'[held[id]] : held[id] + '' });
      const session = { stops: 0, request: async (type, f) => {
        if (type === O.T.SET_VALUE) {
          asked.push(f.item);
          assert.ok(f.value <= top(f.item), 'a value past the range is an ERROR');
          held[f.item] = f.value;
          if (held[AMP]) held[GAIN] = Math.min(48, held[GAIN]);
        }
        return row(f.item);
      } };
      const st = new S.Settings();
      st.items = [[GAIN, 'RF gain', 2], [AMP, 'Preamp', 1]].map(([item, label, kind]) => ({ item, parent: 0, kind, label, flags: O.MF.ON, on: true, tx: false, restart: false, value: row(item) }));
      st.byId = new Map(st.items.map(i => [i.item, i]));
      const plan = st.plan([{ item: GAIN, label: 'RF gain', value: saved[1], text: saved[1] + '' }, { item: AMP, label: 'Preamp', value: saved[0], text: 'AB'[saved[0]] }]);
      const r = await st.restore(session, plan, false), what = JSON.stringify([narrows, was, saved]);
      assert.equal(asked[0], AMP, what);
      assert.deepEqual([held[AMP], held[GAIN]], [saved[0], Math.min(100, saved[1])], what);
      assert.deepEqual([r.errors.length, r.held.length], [0, saved[1] > 100 ? 1 : 0], what + ': only a gain past the radio is said to be held');
      assert.equal(st.plan([{ item: GAIN, label: 'RF gain', value: held[GAIN], text: held[GAIN] + '' }]).changes.length, 0, 'and the page knows what it holds');
    }
});
