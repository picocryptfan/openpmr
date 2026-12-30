// SPDX-License-Identifier: GPL-3.0-or-later
// The radio's own SWR sweep from the page: sweep.js Run over a real session and the pretend radio, on a clock of its own.
'use strict';
const test = require('node:test'), assert = require('node:assert/strict');
const O = require('../oproto.js'), S = require('../sweep.js');
const { Session } = require('../link.js'), { DemoRadio, DemoTransport } = require('../demo.js');

const flush = async () => { for (let i = 0; i < 8; i++) await new Promise(r => setImmediate(r)); };
async function rig(opts = {}) {
  let now = 1000;
  const radio = new DemoRadio(opts.radio || {}), transport = new DemoTransport({ radio, now: () => now, auto: false });
  const session = new Session(transport, { now: () => now });
  const open = session.open('test'); await flush(); await open;
  const said = [], hub = { log: [], report(id, on) { assert.equal(id, 'sweep'); this.log.push(on); }, drop() { this.log.push('drop'); } };
  const run = new S.Run(session, { hub, say: t => said.push(t), timer: null });
  session.on('sweep', f => run.frame(f, session.sweepSeq));
  session.on('error', f => run.error(f));
  if (session.sweep) run.frame(session.sweep, -1);
  if (opts.control !== false) { session.access = O.Access.CONTROL; radio.access = O.Access.CONTROL; }
  radio.state.rx_hz = radio.state.tx_hz = opts.hz || 7100000;
  const pass = async ms => { for (let t = 0; t < ms; t += 30) { now += 30; radio.tick(now); await flush(); } };
  const sent = [], send = session.send.bind(session);
  session.send = (type, f) => { if (type === O.T.SWEEP) sent.push(f.op); return send(type, f); };
  return { radio, session, run, said, hub, pass, sent, transport };
}

test('one press draws the band point by point, edge to edge; the end says nothing', async () => {
  const r = await rig();
  assert.ok(r.run.can() && !r.run.busy() && r.run.sweep() === null);
  assert.equal(r.run.press(), true); await flush();
  assert.ok(r.run.runs());
  assert.deepEqual(r.run.sweep().points, [], 'begun, no point read yet');
  assert.deepEqual(r.run.sweep().span, [7001563, 7298437], 'the whole band from the start');
  await r.pass(1000);
  const half = r.run.sweep().points.length;
  assert.ok(half > 5 && half < 20 && r.run.runs(), 'drawn as they are read: ' + half);
  await r.pass(2000);
  const s = r.run.sweep(5, true);
  assert.ok(!r.run.busy() && s.points.length === 25 && s.madeUp);
  assert.deepEqual([s.points[0].hz, s.points[24].hz], s.span);
  assert.equal(S.calc(s).best.swr, 118);
  assert.deepEqual(r.sent, [O.SweepOp.START], 'one message, nothing asked for again');
  assert.equal(r.said[r.said.length - 1], '', 'no verdict in words');
  assert.ok(r.hub.log.includes(true) && r.hub.log[r.hub.log.length - 1] === false, 'the bar shows it, and its end');
});

test('a second press stops; so does the page leaving, and PTT at the radio in its own words', async () => {
  const r = await rig();
  r.run.press(); await r.pass(600);
  assert.equal(r.run.press(), true); await flush();
  assert.ok(!r.run.busy() && r.radio.sweep.run === 2);
  assert.equal(r.said.pop(), 'Sweep stopped');
  assert.deepEqual(r.sent, [O.SweepOp.START, O.SweepOp.STOP]);
  assert.equal(r.run.leave(), false, 'nothing of this page runs');
  r.run.press(); await r.pass(300);
  assert.equal(r.run.leave(), true); await flush();
  assert.equal(r.radio.sweep.run, 2);
  r.run.press(); await r.pass(300);
  r.radio.sweepEnd(3, 'Stopped by PTT: sweep ended'); await flush();
  assert.equal(r.said.pop(), 'Stopped by PTT: sweep ended');
});

test('refusals: the radio\'s words, nothing begun', async () => {
  const r = await rig({ hz: 9000000 });
  r.run.press(); await flush();
  assert.equal(r.said.pop(), 'No sweep here: tune to a band first');
  assert.ok(!r.run.busy() && r.radio.sweep.run === 0 && r.hub.log.pop() === 'drop');
  const listen = await rig({ control: false });
  assert.equal(listen.run.press(), false);
  assert.equal(listen.said.pop(), 'Ask for control first: a sweep transmits.');
  assert.deepEqual(listen.sent, []);
  // control lost on the way: the radio's ERROR has no words of its own
  const late = await rig(); late.radio.access = O.Access.LISTEN;
  late.run.press(); await flush();
  assert.equal(late.said.pop(), 'Ask for control first: a sweep transmits.');
  assert.ok(!late.run.busy());
});

test('an older radio: never asked for a sweep', async () => {
  const r = await rig({ radio: { caps2: O.Cap2.WSPR } });
  assert.ok(!r.run.can() && r.run.press() === false && r.run.stop() === false);
  assert.deepEqual(r.sent, []);
});

test('a page that comes late, or missed a frame, asks once and has every point', async () => {
  const r = await rig();
  r.run.press(); await r.pass(600);
  const late = new S.Run(r.session, { hub: { report() {}, drop() {} }, timer: null });
  r.session.on('sweep', f => late.frame(f, r.session.sweepSeq));
  late.frame(r.radio.sweepState(), -1); await flush();
  assert.equal(late.count(), r.radio.sweep.done, 'all it had by then');
  delete r.run.rows[3];
  await r.pass(2500);
  assert.equal(r.run.count(), 25); assert.equal(late.count(), 25);
  assert.equal(r.sent.filter(x => x === O.SweepOp.ASK).length, 2);
});

test('the marks: over the scale, not read, not trusted; a point of another sweep is left out', () => {
  const said = [], s = { connected: true, has2: () => true, access: 2, send: () => 1 };
  const run = new S.Run(s, { hub: { report() {}, drop() {} }, say: t => said.push(t), O, timer: null });
  const st = { op: 3, run: 1, end: 0, flags: 1, id: 9, done: 0, total: 3, lo_hz: 7000000, hi_hz: 7300000, watts: 5, text: '' };
  run.frame(st, -1);
  run.frame({ op: 4, id: 8, first: 0, points: [[1, 1]] }, -1);
  assert.equal(run.count(), 0, "another sweep's point is not drawn");
  run.frame({ op: 4, id: 9, first: 0, points: [[7000000, 0xFFFF], [7150000, 0], [7300000, 1200]] }, -1);
  assert.deepEqual(run.sweep().points.map(p => p.swr), [Infinity, null, 1200]);
  run.frame(Object.assign({}, st, { run: 2, end: 1, flags: 3, done: 3, text: "SWR doesn't change: curve not trusted" }), -1);
  assert.equal(said.pop(), "SWR doesn't change: curve not trusted");
});

test('no answer: Stop goes out, and the page says so', () => {
  let fire = null; const sent = [], said = [];
  const s = { connected: true, has2: () => true, access: O.Access.CONTROL, send: (t, f) => sent.push(f.op) };
  const run = new S.Run(s, { hub: { report() {}, drop() {} }, say: t => said.push(t), O, timer: fn => { fire = fn; } });
  run.press(); fire();
  assert.deepEqual(sent, [1, 0]); assert.match(said.pop(), /Stop was sent/); assert.ok(!run.busy());
});
