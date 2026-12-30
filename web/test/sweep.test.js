'use strict';
const test = require('node:test');
const assert = require('node:assert/strict');
const fs = require('node:fs');
const path = require('node:path');
const S = require('../sweep.js');

// A pass as the radio holds it: U not read, INF reflected at or above forward (firmware/test/test_sweepcalc.c's names)
const U = S.UNREAD, INF = S.INF;
const calc = (lo, hi, arr) => S.calc(S.fromRadio(lo, hi, arr));
const edge = (e, state, hz, what) => assert.deepEqual(e, { state, hz }, what);
const near = (a, b, what) => assert.ok(Math.abs(a - b) < 0.01, what + ': ' + a + ', want ' + b);
function mem() { const m = {}; return { m, getItem: k => (k in m ? m[k] : null), setItem: (k, v) => { m[k] = String(v); } }; }

test('return loss: #160\'s values, SWR 1.00 capped, infinite 0 dB, not read and under 1.00 not known', () => {
  for (const [s, db] of [[150, 13.979], [200, 9.542], [300, 6.021], [220, 8.519], [101, 46.064]]) {
    const r = S.returnLoss(s); assert.equal(r.state, 'ok'); near(r.db, db, String(s));
  }
  assert.ok(S.returnLoss(101).db < S.RL_CAP_DB);
  assert.deepEqual(S.returnLoss(100), { state: 'capped', db: 50 });
  assert.deepEqual(S.returnLoss(Infinity), { state: 'ok', db: 0 });
  assert.deepEqual(S.returnLoss(null), { state: 'unknown', db: null });
  assert.deepEqual(S.returnLoss(99), { state: 'unknown', db: null });
  assert.equal(S.rlText(S.returnLoss(100)), 'over 46 dB');
});

test('SWR from forward and reflected power, as the firmware works it out', () => {
  assert.equal(S.swrX100(10, 0), 100);
  assert.equal(S.swrX100(10, -1), 100);
  assert.equal(S.swrX100(10, 0.4), 150);
  assert.equal(S.swrX100(10, 10), Infinity);
  assert.equal(S.swrX100(10, 12), Infinity);
  assert.equal(S.swrX100(0.2, 0), null, 'under 0.25 W forward: not read');
  assert.equal(S.swrX100(NaN, 0), null);
});

test('#160 both edges found: the lowest point, its return loss, the 2:1 and 1.5:1 bands', () => {
  const r = calc(7000000, 7300000, [300, 220, 160, 120, 140, 180, 250]);
  assert.ok(r.known);
  assert.deepEqual([r.best.idx, r.best.swr, r.best.hz], [3, 120, 7150000]);
  assert.equal(r.best.rl.state, 'ok'); near(r.best.rl.db, 20.828, 'best rl');
  assert.ok(r.band21.found);
  edge(r.band21.lo, 'found', 7066667, '2:1 lo'); edge(r.band21.hi, 'found', 7264286, '2:1 hi');
  assert.ok(r.band21.bwKnown); assert.equal(r.band21.bwHz, 197619);
  edge(r.band15.lo, 'found', 7112500, '1.5 lo'); edge(r.band15.hi, 'found', 7212500, '1.5 hi');
  assert.equal(r.band15.bwHz, 100000);
  assert.equal(S.bandText(r.band21), '197.6 kHz, 7.066667 MHz to 7.264286 MHz');
});

test('#160 open edge: the band runs past the sweep\'s end, so its width is not known', () => {
  const r = calc(14000000, 14400000, [250, 190, 150, 120, 110]);
  assert.deepEqual([r.best.idx, r.best.hz], [4, 14400000]);
  edge(r.band21.lo, 'found', 14083333, '2:1 lo'); edge(r.band21.hi, 'open', 14400000, '2:1 hi');
  assert.ok(r.band21.found && !r.band21.bwKnown && r.band21.bwHz === 0);
  edge(r.band15.lo, 'found', 14200000, '1.5 lo'); edge(r.band15.hi, 'open', 14400000, '1.5 hi');
  assert.ok(!r.band15.bwKnown);
  assert.match(S.bandText(r.band21), /^at least 316\.7 kHz, .*above the sweep \(past 14\.400 MHz\)$/);
});

test('#160 unread points: never filled in, and a run of them breaks the band', () => {
  const r = calc(3500000, 4000000, [180, U, U, 130, 170, 260]);
  assert.deepEqual([r.best.idx, r.best.swr, r.best.hz, r.unread], [3, 130, 3800000, 2]);
  edge(r.band21.lo, 'unknown', 3800000, '2:1 lo'); edge(r.band21.hi, 'found', 3933333, '2:1 hi');
  assert.ok(!r.band21.bwKnown);
  edge(r.band15.lo, 'unknown', 3800000, '1.5 lo'); edge(r.band15.hi, 'found', 3850000, '1.5 hi');
  const s = S.fromRadio(3500000, 4000000, [180, U, U, 130, 170, 260]);
  assert.deepEqual(s.points.map(p => p.swr), [180, null, null, 130, 170, 260]);
  assert.deepEqual(S.runs(s, 'swr'), [[[3500000, 1.8]], [[3800000, 1.3], [3900000, 1.7], [4000000, 2.6]]], 'a gap where nothing was read');
  assert.equal(S.runs(s, 'rl')[1].length, 3);
});

test('#160 no known point, no band, every point infinite, an infinite neighbour, on the limit, a tie', () => {
  const none = calc(7000000, 7300000, [U, U, U, U]);
  assert.ok(!none.known && none.best === null && none.unread === 4); assert.match(none.why, /No point/);
  let r = calc(28000000, 28200000, [250, 300, 220]);
  assert.deepEqual([r.best.idx, r.best.hz], [2, 28200000]); near(r.best.rl.db, 8.519, 'rl');
  assert.ok(!r.band21.found && !r.band15.found && !r.band21.bwKnown);
  r = calc(28000000, 28200000, [INF, INF]);
  assert.ok(r.known && r.best.idx === 0 && r.best.swr === Infinity && r.best.rl.db === 0 && !r.band21.found);
  r = calc(50000000, 50200000, [INF, 140, 210]);
  assert.equal(r.best.idx, 1);
  edge(r.band21.lo, 'found', 50100000, '2:1 lo'); edge(r.band21.hi, 'found', 50185714, '2:1 hi');
  assert.equal(r.band21.bwHz, 85714);
  r = calc(21000000, 21300000, [300, 200, 110, 200]);
  assert.equal(r.best.idx, 2);
  edge(r.band21.lo, 'found', 21100000, '2:1 lo'); edge(r.band21.hi, 'open', 21300000, '2:1 hi');
  edge(r.band15.lo, 'found', 21155556, '1.5 lo'); edge(r.band15.hi, 'found', 21244444, '1.5 hi');
  assert.equal(r.band15.bwHz, 88888);
  r = calc(1800000, 2000000, [200, 130, 130, 200]);
  assert.deepEqual([r.best.idx, r.best.hz], [1, 1866666], 'the first of a tie; point hz rounded down');
  edge(r.band21.lo, 'open', 1800000, 'open below'); edge(r.band21.hi, 'open', 2000000, 'open above');
});

test('an empty sweep, a one-point sweep, frequencies that don\'t rise, too many points: no result, and why', () => {
  for (const s of [{ points: [] }, { points: [{ hz: 7000000, swr: 150 }] }, null, {}]) {
    const r = S.calc(s); assert.ok(!r.known && r.best === null); assert.match(r.why, /at least 2 points/);
  }
  assert.match(S.calc({ points: [{ hz: 7300000, swr: 150 }, { hz: 7300000, swr: 150 }] }).why, /must rise/);
  const many = Array.from({ length: S.POINTS_MAX + 1 }, (_, i) => ({ hz: 1000000 + i, swr: 150 }));
  assert.match(S.calc({ points: many }).why, /at most/);
  assert.ok(S.calc({ points: many.slice(1) }).known);
});

test('CSV out and back: unread points as empty cells, no match as inf, the return loss beside each', () => {
  const s = S.fromRadio(7000000, 7300000, [300, U, 120, INF, 100], 'Dipole', Date.UTC(2026, 11, 19, 14, 5));
  const csv = S.toCsv(s);
  assert.equal(csv, 'frequency_hz,swr,return_loss_db\r\n7000000,3.00,6.02\r\n7075000,,\r\n7150000,1.20,20.83\r\n'
    + '7225000,inf,0.00\r\n7300000,1.00,50.00\r\n');
  assert.equal(S.csvName(s), 'swr-Dipole-20261219-1405.csv');
  const back = S.parseCsv(csv, 'Dipole', s.at);
  assert.ok(!back.error, back.error);
  assert.deepEqual(back.sweep, s);
});

test('CSV in: MHz, semicolons, forward and reflected power, and plain errors', () => {
  let got = S.parseCsv('Freq (MHz);SWR\n7.000;1.8\n7.100;-\n7.2;1.15\n');
  assert.deepEqual(got.sweep.points, [{ hz: 7000000, swr: 180 }, { hz: 7100000, swr: null }, { hz: 7200000, swr: 115 }]);
  got = S.parseCsv('# from a bench run\nfrequency_khz,forward_w,reflected_w\n7000,10,0.4\n7100,0.1,0\n7200,10,10\n');
  assert.deepEqual(got.sweep.points.map(p => p.swr), [150, null, Infinity]);
  const err = t => S.parseCsv(t).error;
  assert.match(err(''), /empty/);
  assert.match(err('frequency,swr\n7000000,1.5\n7100000,1.6\n'), /unit/);
  assert.match(err('frequency_hz,power\n7000000,5\n7100000,6\n'), /No SWR column/);
  assert.match(err('frequency_hz,swr\n7000000,0.9\n7100000,1.6\n'), /Row 2: the SWR/);
  assert.match(err('frequency_hz,swr\nabc,1.2\n7100000,1.6\n'), /Row 2: the frequency/);
  assert.match(err('frequency_hz,swr\n7100000,1.2\n7000000,1.6\n'), /must rise/);
  assert.match(err('frequency_hz,swr\n7100000,1.2\n'), /at least 2 points/);
});

test('saved sweeps: save, list, load, delete; the limit; storage off or broken keeps nothing', () => {
  const m = mem(), st = S.store(m);
  assert.deepEqual(st.list(), []);
  const a = S.fromRadio(7000000, 7300000, [300, U, 120, INF], 'Dipole', 1000), b = S.standIn(2000);
  assert.deepEqual(st.save(a), { id: 1 }); assert.deepEqual(st.save(b), { id: 2 });
  assert.deepEqual(JSON.parse(m.m[S.KEY])[0].swr, [300, 0, 120, 65535], 'kept as the radio keeps it');
  assert.deepEqual(st.get(1), Object.assign({ id: 1 }, a));
  assert.deepEqual(st.list().map(s => s.name), ['Dipole', 'Stand-in (made up)']);
  assert.deepEqual(S.store(m).get(2).points, b.points, 'a new page load reads them back');
  assert.ok(st.remove(1)); assert.ok(!st.remove(1)); assert.equal(st.get(1), null);
  assert.deepEqual(st.save(a), { id: 3 });
  assert.match(st.save({ points: [] }).error, /at least 2/);
  for (let i = st.list().length; i < S.SAVED_MAX; i++) st.save(a);
  assert.match(st.save(a).error, /Delete one first/);
  assert.match(S.store(null).save(a).error, /keeps nothing/);
  assert.deepEqual(S.store(null).list(), []);
  const full = { getItem: () => null, setItem: () => { throw new Error('quota'); } };
  assert.match(S.store(full).save(a).error, /storage is full or off/);
  const bad = mem(); bad.setItem(S.KEY, '{not json'); assert.deepEqual(S.store(bad).list(), []);
});

test('the stand-in: 59 points over 7.000 to 7.300 MHz, one not read, a 2:1 band inside the sweep', () => {
  const s = S.standIn(0), r = S.calc(s);
  assert.equal(s.points.length, 59); assert.equal(r.unread, 1);
  assert.deepEqual([s.points[0].hz, s.points[58].hz], [7000000, 7300000]);
  assert.ok(r.known && r.best.swr === 115 && r.band21.bwKnown && r.band15.bwKnown);
});

test('a made-up sweep stays marked: renamed, saved, loaded, CSV out and back; real ones are not marked', () => {
  const s = Object.assign(S.standIn(Date.UTC(2026, 11, 19)), { name: 'Dipole, 10 m up' });
  assert.equal(s.madeUp, true);
  const m = mem(), st = S.store(m), real = S.fromRadio(7000000, 7300000, [300, U, 120], 'Real', 1);
  assert.equal(real.madeUp, false);
  st.save(s); st.save(real);
  assert.deepEqual(S.store(m).list().map(x => [x.name, x.madeUp]), [['Dipole, 10 m up', true], ['Real', false]], 'a new page load');
  assert.deepEqual(S.store(m).get(1), Object.assign({ id: 1 }, s));
  const csv = S.toCsv(s);
  assert.ok(csv.startsWith(S.MADE_UP + '\r\nfrequency_hz,swr,return_loss_db\r\n'), 'the CSV says made up');
  assert.deepEqual(S.parseCsv(csv, s.name, s.at).sweep, s, 'and reads back marked');
  assert.ok(!S.toCsv(real).includes('#'));
  assert.equal(S.parseCsv(S.toCsv(real)).sweep.madeUp, false);
  assert.equal(S.parseCsv('# from a bench run\nfrequency_hz,swr\n1,2\n2,3\n').sweep.madeUp, false, 'another comment is not the mark');
  const old = mem(); old.setItem(S.KEY, JSON.stringify([{ v: 1, id: 1, name: 'Old', at: 0, hz: [1, 2], swr: [150, 160] }]));
  assert.equal(S.store(old).get(1).madeUp, false, 'a sweep saved before the mark');
});

test('the sweep page sends the radio SWEEP and nothing else, a start only from its key', () => {
  const [code, ui] = ['sweep.js', 'sweep-ui.js'].map(f => fs.readFileSync(path.join(__dirname, '..', f), 'utf8').replace(/\/\*[\s\S]*?\*\//g, '').replace(/\/\/.*$/gm, ''));
  assert.deepEqual(code.match(/\.s\.\w+\([^)]*\)/g).filter(x => !/has2/.test(x)), ['.s.send(this.O.T.SWEEP, { op })'], 'one way out');
  assert.equal(code.match(/SweepOp\.START/g).length, 1);
  assert.match(code, /press\(\) \{[^}]*\}?[\s\S]{0,400}?SweepOp\.START/);
  assert.ok(!/\.send\(|request\(|SweepOp|T\.PTT/.test(ui), 'the view sends nothing by itself');
  assert.equal(ui.match(/run\.press\(\)/g).length, 1);
});

test('the sweep page loads its code before its view', () => {
  const html = fs.readFileSync(path.join(__dirname, '..', 'index.html'), 'utf8');
  assert.ok(html.indexOf('<script src="sweep.js">') < html.indexOf('<script src="sweep-ui.js">'));
});
