'use strict';
// rigctl.js: the page's answers to the app's rigctld server (app/src/rigctld.rs), on the demo radio and a stub session.
const test = require('node:test');
const assert = require('node:assert/strict');
const O = require('../oproto.js');
const R = require('../rigctl.js');
const { Session } = require('../link.js');
const { DemoRadio, DemoTransport } = require('../demo.js');

const flush = () => new Promise(r => setImmediate(r));

// The demo radio through a Session, with window.pmrRig's shape: control and the PTT keep-alive as app.js uses them.
async function demo() {
  const clock = { t: 1000 };
  const radio = new DemoRadio();
  const tr = new DemoTransport({ radio, now: () => clock.t, auto: false });
  const s = new Session(tr, { name: 'node test', now: () => clock.t });
  await s.open();
  const rig = {
    session: () => s,
    control: () => s.connected && s.access === O.Access.CONTROL,
    ptt: on => { if (on) s.pttOn(); else s.pttOff(); return s.keep.held === on; },
    stop: () => s.pttStop(),
  };
  return { clock, radio, s, rig };
}
// Runs a request while the demo's clock and frames move.
async function ask(d, req) {
  const p = R.answer(d.rig, req);
  for (let i = 0; i < 20; i++) { d.clock.t += 20; d.radio.tick(d.clock.t); await flush(); }
  return p;
}

test('state, a set that needs control, and meters with their age', async () => {
  const d = await demo();
  const st = (await ask(d, { id: 1, op: 'state' })).answer;
  assert.deepEqual(Object.keys(st).sort(), ['filter_hz', 'flags', 'mode', 'rx_hz', 'tx_hz']);
  assert.deepEqual(await ask(d, { id: 2, op: 'set_state', fields: { rx_hz: 7074000 } }), { error: { why: 'control' } });
  d.s.askControl(); await flush(); d.radio.operatorAccept(); await flush();
  const set = (await ask(d, { id: 3, op: 'set_state', fields: { rx_hz: 7074000, mode: 7 } })).answer;
  assert.equal(set.rx_hz, 7074000);
  assert.equal(set.mode, 7);
  assert.deepEqual(await ask(d, { id: 4, op: 'meters' }), { answer: {} }); // no METERS yet
  await d.s.subscribe(O.Stream.METERS, 5, 0);
  for (let i = 0; i < 20; i++) { d.clock.t += 20; d.radio.tick(d.clock.t); await flush(); }
  const m = (await R.answer(d.rig, { id: 5, op: 'meters' })).answer;
  assert.ok(typeof m.signal_dbm_x10 === 'number' && typeof m.swr_x100 === 'number' && m.age_ms >= 0 && m.age_ms < 1000);
});

test('watts-app: the watts set and what the power gives go to the server, from a radio that says them', async () => {
  const d = await demo(), s = async more => { Object.assign(d.radio.state, more); const a = (await ask(d, { id: 9, op: 'state' })).answer; return [a.power_step, a.power_dw, a.drive_dw]; };
  assert.deepEqual(await s({ power_step: 10, power_dw: 50, step_top: 30, step_fm_top: 25, rit_hz: 0, xit_hz: 0, drive_dw: 48, top_dw: 145 }), [10, 50, 48]);
  assert.deepEqual(await s({ power_dw: 0, drive_dw: 32 }), [10, undefined, 32]);
  assert.deepEqual(await s({ power_dw: 0, drive_dw: 0, top_dw: 0 }), [10, undefined, undefined]);
});

test('PTT keys through the session and waits for the radio', async () => {
  const d = await demo();
  assert.deepEqual(await ask(d, { id: 1, op: 'ptt', on: true }), { error: { why: 'control' } });
  d.s.askControl(); await flush(); d.radio.operatorAccept(); await flush();
  assert.deepEqual(await ask(d, { id: 2, op: 'ptt', on: true }), { answer: { on: true } });
  assert.equal(d.s.keep.held, true);
  assert.deepEqual(await ask(d, { id: 3, op: 'ptt', on: false }), { answer: { on: false } });
  assert.equal(d.s.keep.held, false);
  assert.equal(d.s.handlers.ptt === undefined || d.s.handlers.ptt.length === 0, true, 'no PTT handler left behind');
});

test('a program\'s unkey reaches the radio once, held or not, and only that one does', async () => {
  const d = await demo();
  const sent = [], send = d.s.send.bind(d.s);
  d.s.send = (t, f) => { if (t === O.T.PTT) sent.push(f.on); return send(t, f); };
  assert.deepEqual(await ask(d, { id: 1, op: 'ptt', on: false }), { answer: { on: false } });
  assert.deepEqual(sent, [0], 'listen-only, no key-up held');
  assert.deepEqual(await ask(d, { id: 2, op: 'ptt', on: true }), { error: { why: 'control' } });
  assert.deepEqual(sent, [0], 'a refused key-up sends no unkey: it is no stop by the program');
  d.s.askControl(); await flush(); d.radio.operatorAccept(); await flush();
  sent.length = 0;
  await ask(d, { id: 3, op: 'ptt', on: true });
  await ask(d, { id: 4, op: 'ptt', on: false });
  assert.equal(sent.filter(v => v === 0).length, 1, 'held: one unkey, not two');
  assert.equal(sent[sent.length - 1], 0, 'and nothing after it');
  sent.length = 0;
  await ask(d, { id: 5, op: 'ptt', on: false });
  for (let i = 0; i < 20; i++) { d.clock.t += 60; d.s.pttTick(); d.radio.tick(d.clock.t); await flush(); }
  assert.deepEqual(sent, [0], 'no repeat, and never a key-up');
  // the radio answers an unkey with PTT_STATE off: it is waited for, or the program's next key-up would take it for its refusal
  const on = d.s.on.bind(d.s), late = [];
  let heard = null;
  d.s.on = (e, f) => { if (e === 'ptt') { heard = f; return on(e, p => late.push(() => f(p))); } return on(e, f); };
  let answered = false;
  const p = R.answer(d.rig, { id: 6, op: 'ptt', on: false }).then(r => { answered = true; return r; });
  for (let i = 0; i < 5; i++) { d.clock.t += 20; d.radio.tick(d.clock.t); await flush(); }
  assert.ok(heard && !answered, 'not answered before the radio');
  heard({ on: 1 }); await flush();
  assert.equal(answered, false, 'a PTT_STATE on is not its answer');
  heard({ on: 0 });
  assert.deepEqual(await p, { answer: { on: false } });
  d.s.on = on; d.s.handlers.ptt = [];
  assert.deepEqual(await ask(d, { id: 7, op: 'ptt', on: true }), { answer: { on: true } }, 'a key-up right after it');
  await ask(d, { id: 8, op: 'ptt', on: false });
  assert.equal(d.s.handlers.ptt.length, 0, 'no PTT handler left behind');
  const app = require('fs').readFileSync(require('path').join(__dirname, '..', 'app.js'), 'utf8');
  assert.match(app, /stop: \(\) => \{ const sent = !!session && session\.pttStop\(\); releasePtt\(\); return sent; \}/, 'the page\'s own pmrRig.stop');
  d.s.connected = false;
  assert.equal(d.s.pttStop(), false, 'no link: nothing sent');
});

test('a step a program asks for goes to the page with the step in use, which the program reads back', async () => {
  const st = { rx_hz: 7074000, tx_hz: 7074000, mode: 7, flags: 0, filter_hz: 3000, power_step: 14 };
  const said = [];
  const rig = { session: () => ({ connected: true, setState: async () => st }), control: () => true,
    sayPower: (asked, now) => said.push(O.powerWhy(asked, now)) };
  const a = await R.answer(rig, { id: 1, op: 'set_state', fields: { power_step: 1 } });
  assert.equal(a.answer.power_step, 14);
  assert.equal(said.length, 1);
  assert.match(said[0], /^Power step 14, not 1: /);
});

test('no link, a radio error and an unknown op', async () => {
  assert.deepEqual(await R.answer({ session: () => null }, { id: 1, op: 'state' }), { error: { why: 'link' } });
  const err = new O.OprotoError(7, 'busy');
  const s = { connected: true, getState: () => Promise.reject(err), request: () => Promise.reject(new Error('The radio did not answer SET_GET within 1000 ms.')) };
  const rig = { session: () => s, control: () => true };
  assert.deepEqual(await R.answer(rig, { id: 2, op: 'state' }), { error: { why: 'radio', code: 7 } });
  assert.deepEqual(await R.answer(rig, { id: 3, op: 'get_setting', item: 0x4236 }), { error: { why: 'timeout' } });
  assert.deepEqual(await R.answer(rig, { id: 4, op: 'nonsense' }), { error: { why: 'page' } });
});

// A session stub that answers PTT as told: the TX gate's refusal, or nothing.
function stub(reply) {
  const handlers = {};
  const s = { connected: true, ptt: { on: 0 }, on(ev, fn) { (handlers[ev] = handlers[ev] || []).push(fn); return s; },
    off(ev, fn) { handlers[ev] = (handlers[ev] || []).filter(h => h !== fn); return s; }, handlers };
  const presses = [];
  const rig = { session: () => s, control: () => true,
    ptt: on => { presses.push(on); if (on && reply) setImmediate(() => (handlers.ptt || []).forEach(h => h(reply))); return true; } };
  return { s, rig, presses, handlers };
}

test('a refused key-up says why; one with no answer is let go', async () => {
  const no = stub({ on: 0, reason: 1, txcheck: 2 });
  assert.deepEqual(await R.answer(no.rig, { id: 1, op: 'ptt', on: true }), { error: { why: 'refused', reason: 1 } });
  assert.deepEqual(no.presses, [true, false]);
  assert.equal(no.handlers.ptt.length, 0);
  const quiet = stub(null);
  const t0 = Date.now();
  assert.deepEqual(await R.answer(quiet.rig, { id: 2, op: 'ptt', on: true }), { error: { why: 'timeout' } });
  assert.ok(Date.now() - t0 >= 900);
  assert.deepEqual(quiet.presses, [true, false], 'a key-up the radio never answered is released');
});

test('the setting is off by default and keeps its port', () => {
  const mem = { v: {}, getItem(k) { return this.v[k] || null; }, setItem(k, x) { this.v[k] = x; } };
  assert.deepEqual(R.load(mem), { on: false, port: 4532, quiet: 120 });
  mem.setItem(R.KEY, JSON.stringify({ on: true, port: 4600 }));
  assert.deepEqual(R.load(mem), { on: true, port: 4600, quiet: 120 });
  mem.setItem(R.KEY, 'not json');
  assert.deepEqual(R.load(mem), { on: false, port: 4532, quiet: 120 });
});

test('the quiet time is 2 min by default, keeps each choice and Off, and drops a value not offered', () => {
  const mem = { v: {}, getItem(k) { return this.v[k] || null; }, setItem(k, x) { this.v[k] = x; } };
  assert.deepEqual(R.QUIET, [120, 300, 600, 1800, 0]);
  for (const q of R.QUIET) {
    mem.setItem(R.KEY, JSON.stringify({ on: true, port: 4532, quiet: q }));
    assert.equal(R.load(mem).quiet, q);
  }
  for (const q of [45, -1, '300', null]) {
    mem.setItem(R.KEY, JSON.stringify({ on: true, port: 4532, quiet: q }));
    assert.equal(R.load(mem).quiet, 120, JSON.stringify(q));
  }
});

test('the server starts with the kept quiet time, and a change reaches it without a restart', async () => {
  const el = id => ({ id, value: '', checked: false, hidden: true, textContent: '', on: {}, addEventListener(ev, f) { this.on[ev] = f; } });
  const els = { rigctld: el('rigctld'), 'rigctld-on': el('rigctld-on'), 'rigctld-port': el('rigctld-port'),
    'rigctld-text': el('rigctld-text'), 'rigctld-quiet': el('rigctld-quiet') };
  const doc = { getElementById: id => els[id] || null };
  const calls = [];
  const core = { Channel: function () {}, invoke: (cmd, args) => { calls.push([cmd, args]); return Promise.resolve(4532); } };
  const mem = { v: {}, getItem(k) { return this.v[k] || null; }, setItem(k, x) { this.v[k] = x; } };
  mem.setItem(R.KEY, JSON.stringify({ on: true, port: 4532, quiet: 0 }));
  R.setup(doc, core, {}, mem);
  await new Promise(r => setImmediate(r));
  assert.equal(els['rigctld-quiet'].value, '0');
  assert.deepEqual(calls.map(c => [c[0], c[1].quiet]), [['rigctld_start', 0]]);
  els['rigctld-quiet'].value = '1800';
  els['rigctld-quiet'].on.change();
  await new Promise(r => setImmediate(r));
  assert.deepEqual(calls.slice(1), [['rigctld_quiet', { quiet: 1800 }]], 'a change restarted the server or was lost');
  assert.equal(JSON.parse(mem.getItem(R.KEY)).quiet, 1800);
});
