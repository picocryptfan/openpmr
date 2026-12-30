'use strict';
// A settings copy on a channel with levels of its own (Channel levels): it holds the radio's own, and put back it sets the
// radio's own. The radio here does as pmr171_chanui_glue.c: while such a channel is in use the rows are the channel's,
// a save keeps what the radio had before, and the setting off brings that back at once.
const test = require('node:test');
const assert = require('node:assert/strict');
const O = require('../oproto.js');
const S = require('../settings.js');
const Table = require('../settings-table.js');

const ON = 0x4000 + 510, SQL = 0x4000 + 534;
const NAMES = ['Volume', 'Handset volume', 'FM squelch', 'RF gain', 'Preamp', 'AGC', 'AGC threshold', 'RX bass', 'RX treble', 'Mic gain'];
const rows = Table.rows.filter(r => NAMES.includes(r[4]) || r[0] === ON || r[0] === SQL);
const OWN = { Volume: 12, 'Handset volume': 60, 'FM squelch': 4, 'RF gain': 70, Preamp: 0, AGC: 2, 'AGC threshold': 30, 'RX bass': 2, 'RX treble': 0, 'Mic gain': 40 };
const CHAN = { Volume: 20, 'Handset volume': 80, 'FM squelch': 9, 'RF gain': 40, Preamp: 1, AGC: 4, 'AGC threshold': 0, 'RX bass': -10, 'RX treble': 12, 'Mic gain': 55 };
const by = v => new Map(rows.filter(r => NAMES.includes(r[4])).map(r => [r[0], v[r[4]]]));

async function radio(onChannel, on = 1, opt = {}) {
  const r = { own: by(OWN), live: by(OWN), on, sql: 3, in: false, sets: [] };
  const follow = () => {
    if (r.on && onChannel && !r.in) { r.own = new Map(r.live); r.live = by(CHAN); r.in = true; }
    if (!r.on && r.in) { r.live = new Map(r.own); r.in = false; }
  };
  follow();
  r.stored = () => (r.in ? r.own : r.live);            // what a save writes, and what leaving the channel brings back
  const session = { stops: 0, request: async (type, f) => {
    if (type === O.T.SET_VALUE) {
      if (opt.refuse && opt.refuse(f)) throw Object.assign(new Error('no'), { code: 4 });
      r.sets.push(f.item);
      if (f.item === ON) { r.on = f.value; follow(); } else if (f.item === SQL) r.sql = f.value; else r.live.set(f.item, f.value);
    }
    const [, , , , , min, max] = rows.find(x => x[0] === f.item), value = f.item === ON ? r.on : f.item === SQL ? r.sql : r.live.get(f.item);
    return { item: f.item, flags: O.SF.NUMBER, value, min, max, text: String(value) };
  } };
  const st = new S.Settings();
  st.items = rows.map(([item, , kind, flags, label]) => ({ item, parent: 0, kind, label, flags: O.MF.ON, on: true, tx: !!(flags & 2), restart: false, value: null }));
  st.byId = new Map(st.items.map(i => [i.item, i]));
  for (const i of st.items) await st.refresh(session, i.item);
  r.sets = [];
  return { r, st, session };
}
const named = m => Object.fromEntries(rows.filter(x => m.has(x[0])).map(x => [x[4], m.get(x[0])]));
const levels = list => Object.fromEntries(list.filter(s => NAMES.includes(s.label)).map(s => [s.label, s.value]));

test('the table still has the ten rows', () => assert.equal(rows.length, NAMES.length + 2));

test('a copy taken on such a channel holds the radio\'s own levels, and the channel\'s are back after', async () => {
  const { r, st, session } = await radio(true);
  assert.deepEqual(levels(st.backup()), CHAN, 'what the rows show there');
  const c = await st.copy(session, true);
  assert.deepEqual(levels(c.list), OWN);
  assert.equal(c.note, '');
  assert.equal(c.list.find(s => s.item === ON).value, 1, 'the setting itself as the user has it');
  assert.equal(r.on, 1);
  assert.deepEqual(named(r.live), CHAN);
  assert.deepEqual(JSON.parse(S.backup(st, { model: 6, variant: 0 }, null, c.list)).settings, c.list);
});

test('with no control, or a refusal, the copy is taken as it is and says what it holds; with the setting off nothing is sent', async () => {
  const a = await radio(true);
  assert.match((await a.st.copy(a.session, false)).note, /not the VFO's/);
  assert.deepEqual(a.r.sets, []);
  const b = await radio(true, 1, { refuse: f => f.item === ON });
  assert.match((await b.st.copy(b.session, true)).note, /not the VFO's/);
  const c = await radio(true, 0);
  assert.deepEqual(levels((await c.st.copy(c.session, true)).list), OWN);
  assert.deepEqual(c.r.sets, []);
  let left = 0;                                        // off, then not on again: said
  const d = await radio(true, 1, { refuse: f => f.item === ON && f.value === 1 && ++left });
  assert.match((await d.st.copy(d.session, true)).note, /could not be turned on again/);
});

test('a copy put back on such a channel sets the radio\'s own levels, all of them, and leaves the channel its', async () => {
  const saved = { Volume: 8, 'Handset volume': 70, 'FM squelch': 6, 'RF gain': 90, Preamp: 0, AGC: 4, 'AGC threshold': 10, 'RX bass': -10, 'RX treble': 5, 'Mic gain': 33 };   // AGC and RX bass as the channel's
  const { r, st, session } = await radio(true);
  const file = [...rows.filter(x => NAMES.includes(x[4])).map(x => ({ item: x[0], label: x[4], value: saved[x[4]], text: String(saved[x[4]]) })), { item: SQL, label: 'Squelch, not FM', value: 7, text: '7' }];
  const plan = st.plan(file);
  assert.equal(plan.changes.length, 11);
  assert.deepEqual(plan.changes.filter(c => !c.vfo).map(c => c.item), [SQL]);
  const got = await st.restore(session, plan, true);
  assert.deepEqual([got.done, got.errors, got.held], [11, [], []]);
  assert.deepEqual(named(r.stored()), saved);
  assert.deepEqual(named(r.live), CHAN);
  assert.deepEqual([r.on, r.sql], [1, 7]);
});

test('the mic gain waits for its tick, and a file that turns the setting on or off does so last', async () => {
  const mic = rows.find(x => x[4] === 'Mic gain')[0], vol = rows.find(x => x[4] === 'Volume')[0];
  const a = await radio(true);
  const file = [{ item: ON, label: 'Channel levels', value: 0, text: '0' }, { item: vol, label: 'Volume', value: 8, text: '8' }, { item: mic, label: 'Mic gain', value: 33, text: '33' }];
  const got = await a.st.restore(a.session, a.st.plan(file), false);
  assert.deepEqual([got.done, got.skipped, a.r.on], [2, 1, 0]);
  assert.deepEqual([a.r.live.get(vol), a.r.live.get(mic)], [8, 40]);
  const b = await radio(true, 0);
  file[0].value = 1; file[0].text = '1';
  await b.st.restore(b.session, b.st.plan(file), true);
  assert.deepEqual([b.r.on, b.r.stored().get(vol), b.r.stored().get(mic)], [1, 8, 33]);
});

test('when the setting can\'t be turned off no level is set, and each is named', async () => {
  const { r, st, session } = await radio(true, 1, { refuse: f => f.item === ON });
  const vol = rows.find(x => x[4] === 'Volume')[0];
  const got = await st.restore(session, st.plan([{ item: vol, label: 'Volume', value: 8, text: '8' }]), true);
  assert.deepEqual([got.done, got.errors.map(e => e.label)], [0, ['Volume']]);
  assert.deepEqual(named(r.stored()), OWN);
});
