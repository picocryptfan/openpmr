'use strict';
// A-9: one control per settings row, chosen and handled in settings.js, on the demo radio.
const test = require('node:test');
const assert = require('node:assert/strict');
const O = require('../oproto.js');
const { Session } = require('../link.js');
const { DemoRadio, DemoTransport } = require('../demo.js');
const S = require('../settings.js');
const flush = () => new Promise(r => setImmediate(r));
async function ready() {
  const clock = { t: 1000 }, radio = new DemoRadio({ tree: require('./fixtures/old-tree.js') });
  const s = new Session(new DemoTransport({ radio, now: () => clock.t, auto: false }), { name: 'node test', now: () => clock.t });
  await s.open();
  const st = new S.Settings();
  await st.read(s);
  s.askControl(); await flush(); radio.operatorAccept(); await flush();
  assert.equal(s.access, O.Access.CONTROL);
  return { radio, s, st };
}
const held = (radio, i) => radio.menu.find(m => m.item === i.item).value;
const pick = (st, f) => { const i = st.items.find(f); assert.ok(i, 'the demo has such a row'); return i; };

test('each kind of row gets its control', async () => {
  const { st } = await ready();
  for (const i of st.items.filter(x => x.kind !== 0)) {
    const c = st.controlOf(i);
    if (i.kind === 1 && st.inTable(i)) {
      assert.equal(c.kind, 'select', i.label);
      assert.deepEqual(c.options.map(o => o.text), i.desc.choices.filter(n => n !== '-'));   // freedv-out: a kept number isn't offered
      assert.equal(c.options[0].value, i.value.min);
      assert.ok(c.options.some(o => o.value === i.value.value), 'the radio\'s value is a choice: ' + i.label);
    } else if (i.kind === 2) assert.equal(c.kind, 'number', i.label);
    else if (i.kind === 1 || i.kind === 3) assert.equal(c.kind, 'steps', i.label);
    else if (i.kind === 4) assert.equal(c.kind, 'none', 'info rows stay read-only: ' + i.label);
    if (c.kind === 'select' || c.kind === 'number') assert.equal(c.needsSet, i.tx, i.label);
  }
});

test('a select and a typed value set on change, and show the radio\'s answer', async () => {
  const { radio, s, st } = await ready();
  const list = pick(st, i => st.controlOf(i).kind === 'select' && !i.tx && i.desc.choices.length > 1);
  const to = st.controlOf(list).options.find(o => o.value !== list.value.value);
  const r = await st.change(s, list.item, String(to.value), 'change');
  assert.deepEqual([r.sent, r.ok], [true, true]);
  assert.equal(held(radio, list), to.value);
  assert.equal(list.value.text, to.text);
  const num = st.byId.get(11);   // UHSDR's number row, 0..100
  assert.equal(st.controlOf(num).kind, 'number');
  assert.ok((await st.change(s, 11, ' 42 ', 'change')).ok);
  assert.equal(held(radio, num), 42);
  const row = pick(st, i => st.inTable(i) && i.kind === 2 && !i.tx && i.value.max < 1000);
  const before2 = held(radio, row), c2 = st.controlOf(row);
  const r2 = await st.change(s, row.item, String(c2.max + 5), 'change');
  assert.deepEqual([r2.sent, r2.ok, r2.error], [false, false, 'out of range: ' + c2.min + ' to ' + c2.max + c2.unit], 'refused in the app (#77 round 3)');
  assert.equal(held(radio, row), before2);
});

test('a refused or unreadable value goes back to the radio\'s', async () => {
  const { radio, s, st } = await ready();
  const num = st.byId.get(11), before = held(radio, num);
  const r = await st.change(s, 11, '101', 'change');
  assert.deepEqual([r.sent, r.ok, r.error], [false, false, 'out of range: 0 to 100'], 'out of range: refused in the app, nothing sent (#77 round 3)');
  assert.equal(num.value.value, before);
  for (const bad of ['', '4.5', 'ten']) {
    const b = await st.change(s, 11, bad, 'change');
    assert.deepEqual([b.sent, b.ok], [false, false], JSON.stringify(bad));
  }
  assert.equal(held(radio, num), before);
  const info = pick(st, i => i.kind === 4);
  assert.equal((await st.change(s, info.item, '1', 'set')).sent, false, 'an info row takes no value');
});

test('a TX row waits for Set, and while keyed gets the radio\'s value back', async () => {
  const { radio, s, st } = await ready();
  for (const kind of ['select', 'number']) {
    const i = pick(st, x => x.tx && st.controlOf(x).kind === kind && x.value.max > x.value.min);
    const before = held(radio, i), to = before === i.value.min ? i.value.min + 1 : i.value.min;
    const w = await st.change(s, i.item, String(to), 'change');
    assert.deepEqual([w.sent, w.wait], [false, true], kind + ': nothing sent on change');
    assert.equal(held(radio, i), before);
    radio.keyed = true;
    const k = await st.change(s, i.item, String(to), 'set');
    radio.keyed = false;
    assert.deepEqual([k.sent, k.ok, k.error], [true, false, O.ERRORS[O.Err.BUSY]], kind);
    assert.equal(i.value.value, before, kind + ': the radio\'s value back');
    assert.ok((await st.change(s, i.item, String(to), 'set')).ok);
    assert.equal(held(radio, i), to, kind + ': set by its Set button');
  }
});

test('the mouse wheel never changes a number field', () => {
  let stopped = 0;
  const ev = target => ({ target, preventDefault: () => { stopped++; } });
  const num = { type: 'number' }, sel = { type: 'select-one' };
  assert.equal(S.wheelGuard(ev(num), num), true, 'the field with focus: the wheel is stopped');
  assert.equal(S.wheelGuard(ev(num), null), false, 'without focus the browser leaves it alone, and the page scrolls');
  assert.equal(S.wheelGuard(ev(sel), sel), false);
  assert.equal(stopped, 1);
});

// #77 round 3: a number row with a multiplier takes the value as shown, typed and stepped.
test('a row with a multiplier: typed and stepped as shown, both ways', async () => {
  const { radio, s, st } = await ready();
  const sleep = st.byId.get(16561);   // Screen sleep: stored 0..15, shown x10 s
  const c = st.controlOf(sleep);
  assert.deepEqual([c.min, c.max, c.step, c.unit], [0, 150, 10, ' s']);
  assert.ok((await st.change(s, sleep.item, '20', 'change')).ok);
  assert.equal(held(radio, sleep), 2, 'typed 20 s is stored 2');
  assert.deepEqual([sleep.value.text, st.shownValue(sleep, sleep.value.value)], ['20 s', 20]);
  const r24 = await st.change(s, sleep.item, '24', 'change');
  assert.deepEqual([r24.sent, r24.ok, r24.rounded], [false, false, 20], 'off its steps: shown rounded, not sent');
  let asked = null;
  assert.ok((await st.change(s, sleep.item, '24', 'change', t => { asked = t; return true; })).ok);
  assert.equal(asked, '20 s', 'the rounded value is shown before sending');
  assert.equal(held(radio, sleep), 2, 'rounded to the row\'s step');
  await st.step(s, sleep.item, 1);
  assert.deepEqual([held(radio, sleep), st.shownValue(sleep, sleep.value.value), sleep.value.text], [3, 30, '30 s'], 'a step up is one shown step');
  await st.step(s, sleep.item, -1);
  assert.equal(st.shownValue(sleep, sleep.value.value), 20);
  const fm = st.byId.get(16897);   // FM station: stored 8750..10800 by 10, shown x10 kHz
  assert.deepEqual([st.controlOf(fm).min, st.controlOf(fm).max, st.controlOf(fm).step], [87500, 108000, 100]);
  assert.ok((await st.change(s, fm.item, '100140', 'change', () => true)).ok);
  assert.deepEqual([held(radio, fm), fm.value.text], [10010, '100100 kHz'], 'rounded to the 100 kHz step');
  assert.equal(st.shownValue(fm, 100100, true), 10010);
  const before = held(radio, sleep);
  for (const bad of ['160', '-10']) {
    const r = await st.change(s, sleep.item, bad, 'change');
    assert.deepEqual([r.sent, r.ok, r.error], [false, false, 'out of range: 0 to 150 s'], bad);
  }
  assert.equal(held(radio, sleep), before, 'nothing sent');
});

test('a TX row with a multiplier waits for Set, takes the value as shown, refuses out of range', async () => {
  const { radio, s, st } = await ready();
  const d = st.byId.get(16473);   // TX to RX delay: stored 0..50, shown x40 ms, a TX row
  assert.ok(d.tx);
  const before = held(radio, d), to = before === 5 ? 320 : 200;
  const w = await st.change(s, d.item, String(to), 'change');
  assert.deepEqual([w.sent, w.wait], [false, true]);
  assert.equal(held(radio, d), before);
  assert.ok((await st.change(s, d.item, String(to), 'set')).ok);
  assert.deepEqual([held(radio, d), d.value.text], [to / 40, to + ' ms']);
  const r = await st.change(s, d.item, '2010', 'set');
  assert.deepEqual([r.sent, r.ok, r.error], [false, false, 'out of range: 0 to 2000 ms']);
  assert.equal(held(radio, d), to / 40);
});

test('#77 round 4: a TX row\'s - and + buttons send nothing; a select or number waits for Set, the others ask', async () => {
  const { radio, s, st } = await ready();
  let fields = 0, plain = 0;
  for (const i of st.items.filter(x => x.tx && x.value && x.value.max > x.value.min)) {
    const c = st.controlOf(i), before = held(radio, i), dir = i.value.value === i.value.max ? -1 : 1;
    if (c.kind === 'select' || c.kind === 'number') {
      fields++;
      const r = await st.stepButton(s, i.item, dir, '', () => { throw new Error('no question for a row with a field'); });
      assert.deepEqual([r.sent, r.wait], [false, true], i.label);
      assert.equal(held(radio, i), before, i.label + ': nothing sent');
      const want = c.kind === 'number' ? st.shownValue(i, before + dir * ((i.desc && i.desc.step) || 1)) : before + dir;
      assert.equal(r.shown, want, i.label + ': the field moves one step');
      const again = await st.stepButton(s, i.item, dir, String(r.shown));
      assert.equal(held(radio, i), before, i.label + ': a second press sends nothing either');
      assert.notEqual(again.shown, undefined);
      assert.ok((await st.change(s, i.item, String(r.shown), 'set')).ok, i.label);
      assert.equal(held(radio, i), c.kind === 'number' ? st.shownValue(i, r.shown, true) : r.shown, i.label + ': sent by Set');
    } else if (c.kind === 'steps') {
      plain++;
      let asked = null;
      const no = await st.stepButton(s, i.item, dir, '', t => { asked = t; return false; });
      assert.deepEqual([no.sent, no.declined, asked], [false, true, i.value.text], i.label);
      assert.equal(held(radio, i), before, i.label + ': not stepped when declined');
      assert.equal((await st.stepButton(s, i.item, dir, '')).declined, true, i.label + ': no question, no step');
      assert.ok((await st.stepButton(s, i.item, dir, '', () => true)).sent);
      assert.notEqual(held(radio, i), before, i.label + ': stepped once confirmed');
    }
  }
  assert.ok(fields > 3 && plain > 0, 'TX rows of both sorts: ' + fields + ', ' + plain);
  assert.equal(st.controlOf(st.byId.get(16553)).needsSet, true, 'TX lock asks');
  const b = st.byId.get(16881), b0 = held(radio, b);   // Brightness, not a TX row: steps at once
  // A reversed row (#78) steps up as shown (settings.c, ST_F_REV): its shown top is its stored bottom.
  const rev = !!require('../settings-table.js').rows.find(r => r[0] === b.item)[13];
  assert.ok((await st.stepButton(s, b.item, b0 === (rev ? b.value.min : b.value.max) ? -1 : 1, '')).sent);
  assert.notEqual(held(radio, b), b0);
});

test('#77 round 4: a number row\'s top stays reachable, and a rounded value is shown before it is sent', async () => {
  const { radio, s, st } = await ready();
  const nr = st.byId.get(16545);   // NR strength: 1..200 by 5
  assert.ok((await st.change(s, nr.item, '200', 'change')).ok);
  assert.equal(held(radio, nr), 200, '200 is 200, not 201');
  assert.equal(st.shownValue(nr, 199, true), 200);
  const tz = st.byId.get(17053), tz0 = held(radio, tz);   // Time zone: stored -48..56, shown x15 min
  const r = await st.change(s, tz.item, '100', 'change');
  assert.deepEqual([r.sent, r.ok, r.rounded, r.error], [false, false, 105, 'not one of its steps: the nearest is 105 min']);
  assert.equal(held(radio, tz), tz0, 'nothing sent');
  assert.equal((await st.change(s, tz.item, '100', 'change', () => false)).sent, false, 'declined: not sent');
  assert.ok((await st.change(s, tz.item, '100', 'change', () => true)).ok);
  assert.equal(held(radio, tz), 7);
  assert.ok((await st.change(s, tz.item, '840', 'change')).ok, 'its top, on its steps, sent as typed');
  assert.equal(held(radio, tz), 56);
});
