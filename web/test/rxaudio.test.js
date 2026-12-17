'use strict';
const test = require('node:test');
const assert = require('node:assert/strict');
const O = require('../oproto.js');
const A = require('../rxaudio.js');
const W = require('../rxaudio-worklet.js');

const frameOf = v => new Float32Array(W.FRAME).fill(v);
const maxStep = a => { let m = 0; for (let i = 1; i < a.length; i++) m = Math.max(m, Math.abs(a[i] - a[i - 1])); return m; };
const near = (a, b, m) => assert.ok(Math.abs(a - b) < 1e-6, (m || '') + ' ' + a + ' vs ' + b);
const pullN = (r, n, ratio) => { const out = new Float32Array(n); r.pull(out, ratio); return out; };

test('AUDIO format 2 decodes; other formats are refused; samples are little-endian 16-bit', () => {
  const p = Uint8Array.from([5, 0, 2, 0x00, 0x80, 0xFF, 0x7F, 0x00, 0x40]);
  const m = O.decodePayload(O.T.AUDIO, p);
  assert.equal(m.counter, 5); assert.equal(m.format, 2);
  assert.deepEqual(Array.from(A.pcm16(m.samples)), [-1, 32767 / 32768, 0.5]);
  assert.throws(() => O.decodePayload(O.T.AUDIO, Uint8Array.from([5, 0, 3, 0, 0])));
  assert.equal(O.Cap.AUDIO, 1 << 8); assert.equal(O.Stream.AUDIO, 5);
});

test('playout waits for 80 ms, then plays at the output rate', () => {
  const r = new W.RxRing();
  for (let c = 0; c < 3; c++) r.frame(c, frameOf(0.5));
  assert.ok(pullN(r, 128, 0.25).every(v => v === 0), 'silence before the prefill');
  r.frame(3, frameOf(0.5));                         // 960 samples: it starts, ramping up
  const out = pullN(r, 512, 0.25);
  near(out[0], 0.5 / W.FADE); near(out[100], 0.5);
  assert.ok(maxStep(out) <= 0.5 / W.FADE + 1e-6, 'no step on the start');
  assert.equal(r.buffered, 960 - 128);
});

test('a counter gap plays as silence, with ramps on both sides', () => {
  const r = new W.RxRing({ prefill: 240 });
  r.frame(10, frameOf(0.8)); r.frame(11, frameOf(0.8));
  r.frame(14, frameOf(0.8));                        // frames 12 and 13 lost on the radio
  assert.equal(r.stats.gaps, 1); assert.equal(r.stats.lost, 2);
  assert.equal(r.w, 5 * W.FRAME, 'two frames of silence in their place');
  const out = pullN(r, 4 * 5 * W.FRAME - 8, 0.25);
  assert.ok(maxStep(out) <= 0.8 / W.FADE * 0.25 + 1e-6 + 0.8 / W.FADE, 'no click: ' + maxStep(out));
  assert.equal(out[4 * 3 * W.FRAME], 0, 'the gap is silent');
  r.frame(15, frameOf(0.8)); assert.equal(r.stats.gaps, 1, 'next in order: no gap');
});

test('the counter wraps; a long gap or a step back is a new start, not seconds of silence', () => {
  const r = new W.RxRing();
  r.frame(65535, frameOf(0.1)); r.frame(0, frameOf(0.1));
  assert.equal(r.stats.gaps, 0);
  const w = r.w;
  r.frame(1000, frameOf(0.1));
  assert.equal(r.stats.restarts, 1); assert.equal(r.w - w, W.FADE + W.FRAME);
  r.frame(999, frameOf(0.1));
  assert.equal(r.stats.restarts, 2);
});

test('an underrun ramps down from the last value, then resumes after the prefill without a step', () => {
  const r = new W.RxRing({ prefill: 240 });
  r.frame(0, frameOf(0.6)); r.frame(1, frameOf(0.6));
  const out = pullN(r, 4 * 480 + 200, 0.25);         // more than it holds
  assert.equal(r.stats.underruns, 1);
  assert.ok(maxStep(out) <= 0.6 / W.FADE + 1e-6, 'no click into the underrun');
  assert.equal(out[out.length - 1], 0);
  r.frame(2, frameOf(0.6));
  const more = pullN(r, 400, 0.25);
  near(more[0], 0.6 / W.FADE); assert.ok(maxStep(more) <= 0.6 / W.FADE + 1e-6);
});

test('more than 400 ms buffered: it skips back to the prefill through a ramp', () => {
  const r = new W.RxRing();
  for (let c = 0; c < 4; c++) r.frame(c, frameOf(0.3));
  pullN(r, 64, 0.25);
  for (let c = 4; c < 30; c++) r.frame(c, frameOf(0.3));   // the radio's clock ahead of the browser's
  assert.ok(r.buffered > W.MAX_LATENCY);
  const out = pullN(r, 256, 0.25);
  assert.equal(r.stats.skips, 1);
  assert.ok(r.buffered <= W.PREFILL, 'back near 80 ms: ' + r.buffered);
  assert.ok(maxStep(out) <= 0.3 / W.FADE + 1e-6);
});

function fakes(rate) {
  const posts = [], subs = [], gains = [], handlers = {};
  const ctx = {
    currentTime: 1, suspended: 0, destination: {},
    resume: () => Promise.resolve(), suspend() { this.suspended++; },
    audioWorklet: { addModule: url => { ctx.url = url; return Promise.resolve(); } },
    createGain: () => ({ gain: { setTargetAtTime: v => gains.push(v) }, connect: d => d }),
  };
  const node = { port: { postMessage: (m, t) => posts.push({ m, t }) }, connect: g => g };
  const session = {
    connected: true, has: c => c === O.Cap.AUDIO, on: (ev, fn) => { handlers[ev] = fn; },
    subscribe: (stream, r) => { subs.push([stream, r]); return Promise.resolve({ stream, rate: r ? rate : 0 }); },
  };
  const p = new A.Player({ url: 'rxaudio-worklet.js', context: () => ctx, node: () => node });
  return { p, ctx, posts, subs, gains, handlers, session };
}

test('Play subscribes to stream 5, hands frames to the worklet; volume, mute and Stop', async () => {
  const f = fakes(50), states = [];
  f.p.onstate = (s, note) => states.push([s, note]);
  await f.p.start(f.session);
  assert.equal(f.p.state, 'on'); assert.equal(f.ctx.url, 'rxaudio-worklet.js');
  assert.deepEqual(f.subs, [[O.Stream.AUDIO, 1]]);
  f.handlers.audio({ counter: 7, format: 2, samples: Uint8Array.from([0, 0x40, 0, 0xC0]) });
  const last = f.posts[f.posts.length - 1];
  assert.equal(last.m.counter, 7); assert.deepEqual(Array.from(last.m.pcm), [0.5, -0.5]); assert.equal(last.t[0], last.m.pcm.buffer);
  f.handlers.audio({ counter: 8, format: 1, samples: new Uint8Array(4) });
  assert.equal(f.p.skipped, 1, 'format 1 (48 kHz) is not played');
  f.p.setVolume(50); assert.equal(f.gains[f.gains.length - 1], 0.25);
  f.p.setMuted(true); assert.equal(f.gains[f.gains.length - 1], 0);
  f.p.setMuted(false); f.p.setVolume(250); assert.equal(f.gains[f.gains.length - 1], 1);
  await f.p.stop(f.session);
  assert.equal(f.p.state, 'off'); assert.deepEqual(f.subs[1], [O.Stream.AUDIO, 0]); assert.equal(f.ctx.suspended, 1);
  const n = f.posts.length;
  f.handlers.audio({ counter: 9, format: 2, samples: new Uint8Array(4) });
  assert.equal(f.posts.length, n, 'nothing played after Stop');
  assert.deepEqual(states.map(s => s[0]), ['starting', 'on', 'off']);
});

test('a link that does not carry audio, or a radio without cap bit 8, says so and stays off', async () => {
  const f = fakes(0); let said = '';
  f.p.onstate = (s, n) => { said = n; };
  await f.p.start(f.session);
  assert.equal(f.p.state, 'off'); assert.match(said, /Bluetooth/); assert.equal(f.ctx.suspended, 1);
  const g = fakes(50); let note = '';
  g.p.onstate = (s, n) => { note = n; };
  g.session.has = () => false;
  await g.p.start(g.session);
  assert.equal(g.p.state, 'off'); assert.match(note, /cap bit 8/); assert.equal(g.subs.length, 0);
  near(A.gainOf(70, false), 0.49); assert.equal(A.gainOf('x', false), 0);
});

// Stop pressed while it says "Starting...": each wait in start() held open in turn (Aram's review of #79)
function held() { let open; const p = new Promise(r => { open = r; }); return { p, open }; }
for (const at of ['module', 'resume', 'subscribe']) {
  test('Stop during the ' + at + ' wait stays stopped: off, the radio unsubscribed, no frame played', async () => {
    const f = fakes(50), states = [], h = held();
    f.p.onstate = s => states.push(s);
    if (at === 'module') { const add = f.ctx.audioWorklet.addModule; f.ctx.audioWorklet.addModule = u => h.p.then(() => add(u)); }
    if (at === 'resume') f.ctx.resume = () => h.p;
    if (at === 'subscribe') { const sub = f.session.subscribe; f.session.subscribe = (s, r) => { const sent = sub(s, r); return r ? h.p.then(() => sent) : sent; }; }
    const starting = f.p.start(f.session);
    await Promise.resolve();
    assert.equal(f.p.state, 'starting');
    await f.p.stop(f.session);
    h.open(); await starting;
    assert.equal(f.p.state, 'off', 'Stop is not undone');
    assert.deepEqual(states, ['starting', 'off']);
    const on = f.subs.filter(s => s[1]).length, last = f.subs[f.subs.length - 1];
    assert.ok(!on || f.subs.findIndex(s => s[1]) < f.subs.length - 1, 'no subscribe after the unsubscribe');
    assert.deepEqual(last, [O.Stream.AUDIO, 0]);
    const n = f.posts.length;
    if (f.handlers.audio) f.handlers.audio({ counter: 1, format: 2, samples: new Uint8Array(4) });
    assert.equal(f.posts.length, n, 'no frame handed to the player');
    assert.equal(f.ctx.suspended, 1);
  });
}

test('Stop then Play while the first start still waits: one start wins, on once, nodes made once', async () => {
  const f = fakes(50), states = [], h = held(); let made = 0;
  f.p.env.node = () => { made++; return { port: { postMessage: m => f.posts.push({ m }) }, connect: g => g }; };
  const add = f.ctx.audioWorklet.addModule; let first = true;
  f.ctx.audioWorklet.addModule = u => { if (first) { first = false; return h.p.then(() => add(u)); } return add(u); };
  f.p.onstate = s => states.push(s);
  const a = f.p.start(f.session);
  await f.p.stop(f.session);
  const b = f.p.start(f.session);
  h.open(); await a; await b;
  assert.equal(f.p.state, 'on'); assert.equal(made, 1);
  assert.deepEqual(states, ['starting', 'off', 'starting', 'on']);
  assert.deepEqual(f.subs[f.subs.length - 1], [O.Stream.AUDIO, 1]);
});

test('the link closing during the start leaves it off without an error note', async () => {
  const f = fakes(50), notes = [], h = held();
  f.ctx.resume = () => h.p;
  f.p.onstate = (s, n) => notes.push([s, n]);
  const a = f.p.start(f.session);
  f.p.closed(); f.session.connected = false;
  f.session.subscribe = () => Promise.reject(new Error('link closed'));
  h.open(); await a;
  assert.equal(f.p.state, 'off'); assert.deepEqual(notes, [['starting', 'Starting...'], ['off', '']]);
});

test('ERROR 16 has its own text, not only a code', () => {
  assert.equal(typeof O.ERRORS[16], 'string');
  assert.match(O.ERRORS[16], /too big/);
});
