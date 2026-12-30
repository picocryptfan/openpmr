'use strict';
// The waterfall (web/fall.js) on a clock and canvases of the test's own: what it draws where, how evenly it moves, and
// when it does nothing. How it looks is judged by eye.
const test = require('node:test'), assert = require('node:assert/strict'), fs = require('node:fs'), path = require('node:path');
const { Fall, AudioFall, Clock, Level, Ear } = require('../fall.js');
const { LOOKS } = require('../look.js');

let seed = 7; const rnd = () => { seed = Math.imul(seed, 1664525) + 1013904223 | 0; return (seed >>> 0) / 4294967296; };
const noise = () => -115 + 10 * Math.log10(-Math.log(rnd() + 1e-9) + 1e-3);   // one look at noise: 5.6 dB either way
function canvas(w, h) {
  const calls = [], g = new Proxy({ calls }, { get: (t, k) => (k in t ? t[k] : k === 'createImageData' ? (a, b) => ({ data: new Uint8ClampedArray(a * b * 4) }) : k === 'createLinearGradient' ? () => ({ addColorStop() {} }) : (...a) => { calls.push([k, ...a]); }), set: (t, k, v) => { t[k] = v; return true; } });
  return { clientWidth: w, clientHeight: h, width: 0, height: 0, getContext: () => g, calls };
}
function rig(o) {
  const r = { t: 5000, asked: 0, falls: canvas(400, 100), trace: canvas(400, 60) };
  r.fall = new Fall(Object.assign({ falls: r.falls, trace: r.trace, ring: canvas(1, 1), look: LOOKS.night.fall, dpr: 1, still: false, now: () => r.t, raf: f => { r.next = f; r.asked++; }, nap: (f, ms) => { r.due = r.t + ms; r.alarm = f; return 0; } }, o));
  r.frame = () => { const f = r.next; r.next = null; r.t += 1000 / 60; if (f) f(); if (r.alarm && r.t >= r.due - 1e-6) { const a = r.alarm; r.alarm = null; a(); } };
  r.push = (centre, tone, span = 48000, n = 512) => { const db = Float32Array.from({ length: n }, noise); if (tone !== undefined) { const i = Math.floor((tone - centre + span / 2) / span * n); db[i] = -70; } r.fall.push({ centre, span, db }); };
  r.run = (secs, centre, tone, each) => { let due = r.t, k = 0; const late = [0, 14, -12, 9, 18, -17, 3, -6], end = r.t + secs * 1000; while (r.t < end) { while (r.t >= due + late[k % 8]) { r.push(centre, tone); due += 50; k++; } r.frame(); if (each) each(); } };
  return r;
}

test('time: rows that come early and late are spaced evenly, and a stop is not a gap', () => {
  const c = new Clock(1 / 20), late = [0, 0.02, -0.02, 0.015, -0.01]; let t = 10, was = 0; const steps = [];
  for (let i = 0; i < 200; i++) { t += 0.05; const s = c.stamp(t + late[i % 5]); if (i > 60) steps.push(s - was); was = s; }
  assert.ok(Math.min(...steps) > 0.042 && Math.max(...steps) < 0.058, 'steps ' + Math.min(...steps).toFixed(3) + ' to ' + Math.max(...steps).toFixed(3) + ' s');
  assert.ok(c.stamp(t + 6) - was < 0.07, 'the link stopped for 6 s: the next line follows on');
});

test('the floor follows the noise slowly, a burst does not pump it, another band is taken quickly', () => {
  const l = new Level(), row = (up, burst) => Float32Array.from({ length: 512 }, (_, i) => noise() + up + (burst && i > 200 && i < 330 ? 40 : 0));
  for (let i = 0; i < 40; i++) l.follow(row(0), 0, 512, 0.05); const quiet = l.floor;
  for (let i = 0; i < 40; i++) l.follow(row(0, true), 0, 512, 0.05);
  assert.ok(Math.abs(l.floor - quiet) < 3, 'a loud signal over a quarter of the picture for 2 s: ' + (l.floor - quiet).toFixed(1) + ' dB');
  assert.ok(l.top - l.floor <= 50, 'the strongest signal does not squeeze the weak ones out');
  for (let i = 0; i < 40; i++) l.follow(row(20), 0, 512, 0.05);
  assert.ok(Math.abs(l.floor - quiet - 20) < 3, 'noise 20 dB up is taken within 2 s: ' + (l.floor - quiet).toFixed(1));
});

test('the picture moves by the clock: a line at a time, evenly, however the rows come', () => {
  const r = rig(); let at = []; r.run(4, 14e6, 14005000, () => { if (at.length && at[at.length - 1][1] === r.fall.p) return; at.push([r.t, r.fall.p]); }); at = at.slice(30);
  assert.ok(at.length > 50 && at.slice(1).every((v, i) => v[1] === at[i][1] + 1), 'no line skipped');
  const gaps = at.slice(1).map((v, i) => v[0] - at[i][0]); assert.ok(gaps.every(g => g > 24 && g < 60), 'gaps ' + Math.min(...gaps).toFixed(0) + ' to ' + Math.max(...gaps).toFixed(0) + ' ms, 42 wanted');
  const dy = r.falls.calls.filter(c => c[0] === 'drawImage').map(c => c[7]); assert.ok(dy.length && dy.every(v => v % 1 === 0), 'and lands on whole pixels: sharp');
});

test('between two lines nothing is drawn: a copy of the waterfall a line, no frame asked for that stays empty', () => {
  const r = rig(); r.run(3, 14e6, 14005000); let empty = 0; const tick = r.fall.tick; r.fall.tick = function () { const a = r.trace.calls.length; tick.call(this); if (r.trace.calls.length === a) empty++; }; const n = (c, k) => c.calls.filter(x => x[0] === k).length, p = r.fall.p, a = n(r.falls, 'drawImage'), t = n(r.trace, 'stroke'); let copies = 0, was = a;
  r.run(2, 14e6, 14005000, () => { const now = n(r.falls, 'drawImage'); if (now > was) copies++; was = now; }); const lines = r.fall.p - p;
  assert.ok(lines >= 45 && lines <= 51, lines + ' lines in 2 s'); assert.ok(copies <= lines, copies + ' copies for ' + lines + ' lines'); const drawn = (n(r.trace, 'stroke') - t) / 2; assert.ok(drawn > 40 && drawn <= 61, drawn + ' traces in 2 s'); assert.equal(empty, 0, 'a frame that drew nothing');
  const before = n(r.falls, 'drawImage'); r.fall.look(LOOKS.trim.fall); r.frame(); assert.ok(n(r.falls, 'drawImage') > before, 'another look shows at once');
  const moved = n(r.falls, 'drawImage'); r.fall.view(14001000); r.frame(); r.frame(); assert.ok(n(r.falls, 'drawImage') >= moved + 2, 'and a move at each frame');
});

test('a tone stands at its frequency; tuning moves the picture and keeps it', () => {
  const r = rig(); r.run(4, 14e6, 14005000);
  assert.ok(r.fall.heard(14005000) > 0.85, 'the tone'); assert.ok(r.fall.heard(13990000) < 0.35, 'the noise is dark');
  const x = r.fall.x(14005000); assert.ok(Math.abs(x - (0.5 + 5000 / 48000) * 400) < 0.6);
  const y = (r.fall.H - r.fall.p % r.fall.H) % r.fall.H, col = Math.floor(14005000 / r.fall.per) % r.fall.W, was = r.fall.lev[((y + 20) % r.fall.H) * r.fall.W + col];
  r.fall.view(14010000); r.frame(); const half = r.fall.x(14005000); assert.ok(half < x && half > x - 10000 / 48000 * 400, 'on its way, not there at once');
  for (let i = 0; i < 40; i++) r.frame();
  assert.ok(Math.abs(r.fall.x(14005000) - (x - 10000 / 48000 * 400)) < 0.6, 'it moved with the band');
  assert.ok(was > 200 && r.fall.lev[((y + 20) % r.fall.H) * r.fall.W + col] === was, 'the line 20 down is still there');
  r.fall.view(28e6); r.frame(); assert.ok(r.fall.lev.every(v => v === 0), 'another band starts clean');
});

test('another size keeps the picture; another look colours it again', () => {
  const r = rig(); r.run(4, 14e6, 14005000); Object.assign(r.falls, { clientWidth: 600, clientHeight: 140 }); r.run(0.1, 14e6, 14005000);
  const y = r.fall.H - r.fall.p % r.fall.H + 30, col = Math.floor(14005000 / r.fall.per) % r.fall.W;
  assert.ok(Math.max(...r.fall.lev.subarray((y % r.fall.H) * r.fall.W + col - 2, (y % r.fall.H) * r.fall.W + col + 3)) > 200, 'the tone 30 lines down');
  const was = r.fall.lut[200]; r.fall.look(LOOKS.trim.fall); assert.notEqual(r.fall.lut[200], was);
});

test('nothing is drawn off the screen, and the loop ends when the rows do', () => {
  const r = rig(); r.falls.clientWidth = 0; r.push(14e6); r.frame(); assert.equal(r.next, null, 'hidden: no next frame'); assert.equal(r.falls.calls.length, 0);
  r.falls.clientWidth = 400; r.run(2, 14e6); let n = 0; while ((r.next || r.alarm) && n < 1200) { r.frame(); n++; }
  assert.ok(n < 1200, 'at rest ' + (n / 60).toFixed(1) + ' s after the last row');
  const s = rig({ still: true }); let drawn = 0, was = 0; s.run(1, 14e6, undefined, () => { const n = s.falls.calls.filter(c => c[0] === 'drawImage').length; if (n > was) drawn++; was = n; }); assert.ok(drawn >= 3 && drawn <= 5, 'less motion asked for: ' + drawn + ' pictures in a second');
});

test('the audio: a tone in its bin, silence is no row, many rows go into one line', () => {
  const rows = [], e = new Ear({}, db => rows.push(db)), tone = Float32Array.from({ length: 12000 }, (_, i) => Math.sin(2 * Math.PI * 1500 * i / 12000) * 0.3 + (rnd() - 0.5) * 0.01);
  assert.equal(e.push(tone), true); assert.equal(rows.length, 21, 'the first after 2048 samples, then one each 480');
  assert.equal(rows[5].length, 512); assert.equal(rows[5].indexOf(Math.max(...rows[5])), 256, '1500 Hz of 3000');
  const n = rows.length; const q = new Ear({}, () => assert.fail('a row from silence')); assert.equal(q.push(new Float32Array(4800)), false); assert.equal(rows.length, n);
  const r = rig({ span: 3000, speed: 5, rate: 25, trace: null }); for (let i = 0; i < 100; i++) { r.t += 40; r.fall.push({ centre: 1500, span: 3000, db: rows[5] }); r.frame(); }
  assert.ok(r.fall.rows.length < 20, '100 looks, ' + r.fall.rows.length + ' rows kept'); assert.ok(r.fall.heard(1500) > 0.85 && r.fall.heard(600) < 0.35);
});

test('the audio pages: the receive audio asked for while one is on the screen, and let go after', async () => {
  const O = require('../oproto.js'), cv = canvas(300, 80), g = globalThis, kept = [g.document, g.Oproto]; g.document = { getElementById: () => cv, createElement: () => canvas(1, 1), documentElement: {} }; g.Oproto = O;
  try {
    const on = {}, subs = [], st = { rx_hz: 14074000, mode: 1 }, s = { connected: true, state: st, has: c => c === O.Cap.AUDIO, on(k, f) { on[k] = f; return s; }, subscribe: async (...a) => { subs.push(a); return { rate: a[1] ? 50 : 0 }; } };
    const wf = new AudioFall('x', { look: LOOKS.night.fall, dpr: 1, ring: canvas(1, 1) }); let t = 1000; wf.fall.now = () => t; wf.fall.raf = () => 0;
    const spec = tone => { t += 50; on.spectrum({ centre_hz: st.rx_hz, span_hz: 48000, floor_dbm_x10: -1300, step_x10: 5, points: Uint8Array.from({ length: 512 }, (_, i) => (i === tone ? 150 : 30 + rnd() * 6)) }); };
    wf.connected(s, () => st); for (let i = 0; i < 20; i++) spec(256 + 16);
    assert.deepEqual(subs, [[O.Stream.AUDIO, 1, 0]], 'asked once'); wf.fall.tick(); assert.ok(wf.fall.heard(14074000 + 1550) > 0.8, 'until it comes, the spectrum');
    const pcm = new Uint8Array(480), dv = new DataView(pcm.buffer); let k = 0;
    for (let i = 0; i < 200; i++) { t += 20; for (let j = 0; j < 240; j++) dv.setInt16(2 * j, 6000 * Math.sin(2 * Math.PI * 700 * k++ / 12000) + (rnd() - 0.5) * 300, true); on.audio({ format: 2, samples: pcm }); }
    wf.fall.tick(); assert.ok(wf.fall.heard(14074700) > 0.8, 'the 700 Hz tone, from the audio'); assert.equal(wf.from, 'audio');
    st.mode = 0; for (let i = 0; i < 100; i++) { t += 20; on.audio({ format: 2, samples: pcm }); } assert.equal(wf.fall.to, -14074000 + 1500, 'lower sideband: the audio runs the other way');
    cv.clientWidth = 0; for (let i = 0; i < 60; i++) spec(); assert.deepEqual(subs[1], [O.Stream.AUDIO, 0, 0], 'off the screen: let go'); assert.equal(subs.length, 2);
  } finally { [g.document, g.Oproto] = kept; }
});

test('the audio pages with the I/Q: it is asked for first, the receive audio only if it does not come, and let go once it does', () => {
  const O = require('../oproto.js'), IQ = require('../iq.js'), cv = canvas(300, 80), g = globalThis, kept = [g.document, g.Oproto, g.PmrIq]; Object.assign(g, { document: { getElementById: () => cv, createElement: () => canvas(1, 1), documentElement: {} }, Oproto: O });
  try {
    const on = {}, subs = [], st = { rx_hz: 14074000, mode: 0 }, s = { connected: true, state: st, has: () => true, on(k, f) { on[k] = f; return s; }, subscribe: async (...a) => { subs.push(a[0] + ':' + a[1]); return { rate: 50 }; } }, hub = { asks: 0, want(f, v) { this.asks++; this.v = v; } }; g.PmrIq = { link: () => hub };
    const wf = new AudioFall('x', { look: LOOKS.night.fall, dpr: 1, ring: canvas(1, 1) }); let t = 1000; wf.fall.now = () => t; wf.fall.raf = () => 0;
    const spec = n => { for (let i = 0; i < n; i++) { t += 50; on.spectrum({ centre_hz: st.rx_hz + 47, span_hz: 48000, floor_dbm_x10: -1300, step_x10: 5, points: new Uint8Array(512).fill(30) }); wf.fall.tick(); } };
    wf.connected(s, () => st); spec(30); assert.ok(hub.asks > 20); assert.deepEqual(subs, [], 'no audio in the first 1.5 s'); assert.equal(hub.v.flip, true, 'lower sideband'); assert.equal(hub.v.size, 8192);
    spec(20); assert.deepEqual(subs, [O.Stream.AUDIO + ':1']); const v = hub.v; wf.fall.lines({ key: v.key, q: 50, rows: 1, a: v.a, n: v.n, from: v.a, till: v.a + v.n, db: new Float32Array(v.n).fill(-60), noise: [-60], peak: [-50], live: true }); spec(1); assert.deepEqual(subs, [O.Stream.AUDIO + ':1', O.Stream.AUDIO + ':0'], 'the I/Q is here'); assert.ok(IQ.link);
  } finally { [g.document, g.Oproto, g.PmrIq] = kept; }
});

test('the I/Q held up for 120 ms: the picture waits, goes on a little faster and never jumps or goes back', () => {
  const r = rig({ trace: undefined, fine: () => ({ want(f, v) { r.v = v; } }) }), at = []; let q = 0, held = false; for (let i = 0; i < 3; i++) { r.push(14e6); r.frame(); } const t0 = r.t;
  const lines = () => { for (const end = Math.floor((r.t - t0) / 1000 * r.v.v); q <= end; q++) r.fall.lines({ key: r.v.key, q, rows: 1, a: r.v.a, n: r.v.n, from: r.v.a, till: r.v.a + r.v.n, db: new Float32Array(r.v.n).fill(-60 - q % 7), noise: [-90], peak: [-50], live: true }); };
  for (let i = 0; i < 300; i++) { held = i >= 150 && i < 157; if (!held) lines(); r.frame(); at.push(r.fall.p); }
  const step = r.v.v / 60, steps = at.slice(1).map((p, i) => p - at[i]); assert.ok(r.fall.f, 'the fine lines are on'); assert.ok(steps.slice(60).every(s => s >= 0 && s <= step + 2), 'steps ' + [...new Set(steps.slice(60))].join(' ') + ', ' + step + ' wanted'); assert.ok(steps.slice(200).every(s => Math.abs(s - step) <= 1), 'even again');
});

test('a radio at home over the line: no I/Q offered, none asked for, no sound either, and the 512 points are drawn', () => {
  const O = require('../oproto.js'), IQ = require('../iq.js'), cv = canvas(300, 80), g = globalThis, kept = [g.document, g.Oproto, g.PmrIq]; Object.assign(g, { document: { getElementById: () => cv, createElement: () => canvas(1, 1), documentElement: {} }, Oproto: O, PmrIq: IQ });
  try {
    for (const far of [true, false]) {   // the hub at home takes the I/Q's bit out (app/link/src/hub.rs remote_caps); on the cable the same page asks
      const on = {}, subs = [], st = { rx_hz: 14074000, mode: 1 }, s = { t: { far }, connected: true, state: st, has: () => true, has2: c => c === O.Cap2.HAND, on(k, f) { on[k] = f; return s; }, subscribe: async (...a) => { subs.push(a[0]); throw new Error('refused'); } };
      const wf = new AudioFall('x', { look: LOOKS.night.fall, dpr: 1, ring: canvas(1, 1) }); let t = 1000; wf.fall.now = () => t; wf.fall.raf = () => 0; wf.connected(s, () => st);
      for (let i = 0; i < 1200; i++) { t += 50; on.spectrum({ centre_hz: st.rx_hz, span_hz: 48000, floor_dbm_x10: -1300, step_x10: 5, points: Uint8Array.from({ length: 512 }, (_, k) => (k === 272 ? 150 : 30 + rnd() * 6)) }); wf.fall.tick(); }
      assert.equal(wf.from, 'spectrum'); assert.ok(wf.fall.heard(14074000 + 1550) > 0.8, 'the signal, from the points'); assert.ok(!subs.includes(O.Stream.IQ)); assert.equal(subs.length, far ? 0 : 6, 'a minute: ' + subs);
    }
  } finally { [g.document, g.Oproto, g.PmrIq] = kept; }
});

test('the pages: one drawing for all, loaded before them, and no copy of the old one left', () => {
  const read = f => fs.readFileSync(path.join(__dirname, '..', f), 'utf8'), html = read('index.html'), at = f => html.indexOf('src="' + f + '"');
  for (const f of ['app.js', 'ft8-ui.js', 'js8-ui.js', 'text-ui.js', 'dash-line.js']) { assert.ok(at('look.js') > 0 && at('look.js') < at('fall.js') && at('fall.js') < at(f), f); assert.ok(read(f).includes('PmrFall') && !/createImageData/.test(read(f)), f); }
});
