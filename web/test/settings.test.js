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
