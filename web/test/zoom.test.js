'use strict';
// Hands on the picture (web/zoom.js), and the waterfall's fine lines and zoom (web/fall.js) on a clock of the test's own.
const test = require('node:test'), assert = require('node:assert/strict'), fs = require('node:fs'), path = require('node:path');
const { Hand, centreFor, inside } = require('../zoom.js'), { Fall } = require('../fall.js'), { LOOKS } = require('../look.js');

function hand() { const did = [], o = { span: () => 24000, width: () => 400, hz: x => 14e6 + (x - 200) * 60, zoom: (s, x, hz) => did.push(['zoom', Math.round(s), x, hz]), drag: (hz, done) => did.push(['drag', Math.round(hz), done]), tap: x => did.push(['tap', x]) }; return { h: new Hand(o), did }; }

test('a tap tunes, a finger dragged sideways tunes as it goes, and the click after it is none', () => {
  const { h, did } = hand(); h.down(1, 100, 50); h.move(1, 104, 52); h.up(1); h.tap(104); assert.deepEqual(did, [['tap', 104]]);
  did.length = 0; h.down(1, 100, 50); assert.equal(h.move(1, 106, 50), false); assert.equal(h.move(1, 110, 50), true); h.move(1, 130, 50); h.up(1); h.tap(130);
  assert.deepEqual(did.map(d => d[0]), ['drag', 'drag', 'drag']); assert.deepEqual(did[1], ['drag', -1200, false], '20 pixels to the right from where it began to count: 1200 Hz down'); assert.equal(did[2][2], true);
  did.length = 0; h.down(1, 100, 50); h.move(1, 104, 90); h.up(1); assert.deepEqual(did, [], 'up and down is the page\'s');
});

test('two fingers zoom about what is between them, and never tune', () => {
  const { h, did } = hand(); h.down(1, 100, 50); h.down(2, 200, 50); h.move(2, 300, 50); assert.deepEqual(did, [['zoom', 12000, 200, 14e6 - 3000]], 'twice as far apart: half as wide, the frequency that was in the middle');
  h.up(2); did.length = 0; h.move(1, 20, 50); h.up(1); h.tap(20); assert.deepEqual(did, [], 'the finger that is left does nothing');
  h.down(1, 10, 10); h.up(1); h.tap(10); assert.deepEqual(did, [['tap', 10]], 'and the next tap counts');
});

test('the wheel zooms about the pointer; the view stays inside what there is', () => {
  const { h, did } = hand(); h.wheel(-100, 300); assert.equal(did[0][0], 'zoom'); assert.ok(did[0][1] < 20000 && did[0][1] > 18000); assert.deepEqual(did[0].slice(2), [300, 14006000]);
  assert.equal(centreFor(14006000, 300, 400, 12000), 14003000); assert.equal(inside(14003000, 12000, 14e6, 24000), 14003000); assert.equal(inside(14030000, 12000, 14e6, 24000), 14018000); assert.equal(inside(1, 48000, 14e6, 24000), 14e6);
});

function canvas(w, h) { const calls = [], g = new Proxy({ calls }, { get: (t, k) => (k in t ? t[k] : k === 'createImageData' ? (a, b) => ({ data: new Uint8ClampedArray(a * b * 4) }) : k === 'createLinearGradient' ? () => ({ addColorStop() {} }) : (...a) => { calls.push([k, ...a]); }), set: (t, k, v) => { t[k] = v; return true; } }); return { clientWidth: w, clientHeight: h, width: 0, height: 0, getContext: () => g, calls }; }
function rig(o) {   // a hub of the test's own: a line for each 1/60 s, a tone at 14.005 MHz 40 dB over the noise
  const r = { t: 5000, q: 100, asked: null, asks: 0, falls: canvas(400, 100), trace: canvas(400, 60) }; r.hub = { want(f, v) { r.asked = v; r.asks++; } };
  r.fall = new Fall(Object.assign({ falls: r.falls, trace: r.trace, ring: canvas(1, 1), look: LOOKS.night.fall, dpr: 2, still: false, speed: 24, now: () => r.t, raf: f => { r.next = f; }, fine: () => r.hub }, o));
  r.make = (q, live, rows = 1) => { const v = r.asked, db = new Float32Array(v.n * rows).fill(-60); for (let k = 0; k < rows; k++) { const c = Math.floor(14005000 / v.per) - v.a; if (c >= 0 && c < v.n) db[k * v.n + c] = -15; } return { key: v.key, q, rows, a: v.a, n: v.n, from: v.a, till: v.a + v.n, db, noise: new Float32Array(rows).fill(-60), peak: new Float32Array(rows).fill(-15), live, trace: live ? { centre: (v.a + v.n / 2) * v.per, span: v.n * v.per, db: Float32Array.from({ length: 300 }, (_, i) => -100 + (i & 1)) } : undefined }; };
  r.frame = () => { r.t += 1000 / 60; const f = r.next; r.next = null; if (f) f(); }; r.row = () => r.fall.push({ centre: 14e6, span: 48000, db: Float32Array.from({ length: 512 }, (_, i) => -120 + (i & 3)) });
  r.run = n => { for (let i = 0; i < n; i++) { if (r.asked) r.fall.lines(r.make(r.q++, true)); r.frame(); } }; r.fall.view(14e6, 24000, true); r.row(); r.frame(); return r;
}

test('fine lines: each on its own row of real pixels, whole pixels a frame, nothing smoothed', () => {
  const r = rig(); assert.equal(r.asked.v, 60, '24 a second and 2 pixels each: 60 lines, one a frame'); assert.equal(r.asked.n, 1200); r.run(30); r.falls.calls.length = 0; const ps = []; for (let i = 0; i < 60; i++) { r.run(1); ps.push(r.fall.p); }
  assert.ok(ps.every((p, i) => !i || p - ps[i - 1] === 1), 'one line each frame'); const draws = r.falls.calls.filter(c => c[0] === 'drawImage'); assert.ok(draws.length >= 60 && draws.every(c => c.slice(2).every(Number.isInteger)), 'whole pixels'); assert.equal(r.falls.getContext().imageSmoothingEnabled, false);
  const y = (r.fall.H - r.fall.p % r.fall.H + 5) % r.fall.H, c = Math.floor(14005000 / r.fall.per), row = r.fall.lev.subarray(y * r.fall.W, (y + 1) * r.fall.W); assert.equal(row[c % r.fall.W], 255); assert.ok(row[(c + 1) % r.fall.W] < 30 && row[(c - 1) % r.fall.W] < 30, 'one pixel wide'); assert.ok(r.fall.heard(14005000) > 0.95);
});

test('the radio\'s own points come back when the fine lines stop, and set the dB while they run', () => {
  const r = rig(); r.run(30); r.row(); r.run(60); for (let i = 0; i < 20; i++) { r.row(); r.run(3); } assert.ok(Math.abs(r.fall.gain) > 5, 'the scale is the radio\'s: ' + r.fall.gain.toFixed(1)); assert.ok(r.fall.f);
  for (let i = 0; i < 40; i++) { if (i % 3 === 0) r.row(); r.frame(); } assert.equal(r.fall.f, null); const p = r.fall.p; for (let i = 0; i < 60; i++) { if (i % 3 === 0) r.row(); r.frame(); } assert.ok(r.fall.p > p + 40, 'and it moves on');
});

test('a zoom: what is under the pointer stays there; the old picture first, then new lines for the new width', () => {
  const r = rig(); r.run(90); const x = r.fall.x(14005000), key = r.fall.key; r.fall.view(centreFor(14005000, x, 400, 6000), 6000);
  for (let i = 0; i < 25; i++) { r.run(1); assert.ok(Math.abs(r.fall.x(14005000) - x) < 0.6, 'frame ' + i + ': ' + r.fall.x(14005000).toFixed(1) + ', from ' + x.toFixed(1)); }
  assert.ok(r.fall.key > key && r.asked.key === r.fall.key); assert.ok(Math.abs(r.asked.per - 6000 / 800) < 1e-9, 'asked for at the new width'); assert.ok(r.fall.f, 'without a stop');
  const lev = q => { const y = ((-q % r.fall.H) + r.fall.H) % r.fall.H; const c = Math.floor(14005000 / r.fall.per); return Math.max(...[-3, -2, -1, 0, 1, 2, 3].map(i => r.fall.lev[y * r.fall.W + (c + i) % r.fall.W])); }; assert.ok(lev(r.fall.p - 60) > 150, 'the old lines, stretched');
  r.fall.lev.fill(0); const f = r.fall.f; r.fall.lines(r.make(r.fall.p - 40 - f.zero, false, 16)); assert.equal(lev(r.fall.p - 40), 255, 'an old line, worked out again, in its place'); const wrong = r.make(r.q, true); wrong.key--; const was = f.q; r.fall.lines(wrong); assert.equal(r.fall.f.q, was, 'a line for the last width is dropped');
});

test('the page loads them in order, and no other page draws a spectrum of its own', () => {
  const html = fs.readFileSync(path.join(__dirname, '..', 'index.html'), 'utf8'), at = f => html.indexOf('<script src="' + f + '"'); assert.ok(at('iq.js') > 0 && at('oproto.js') > 0 && at('iq.js') < at('fall.js') && at('fall.js') < at('app.js') && at('zoom.js') < at('app.js'));
  assert.match(html, /worker-src 'self' blob:/); assert.match(html, /#spectrum, #waterfall \{[^}]*touch-action: pan-y/);
});

test('dragging tunes from where the finger went down; when control goes during it, that drag is over and the next starts from the dial', () => {
  const app = fs.readFileSync(path.join(__dirname, '..', 'app.js'), 'utf8'), i = app.indexOf('  function dragBy('), sent = [], r = { state: { rx_hz: 14074000 }, ok: true }; assert.ok(i > 0);
  const drag = new Function('r', 'sent', 'performance', `let dragFrom = null, wanted = null, tunedAt = 0, sameFor = 0; const O = { By: { DIAL: 2 } }, seen = { off: 0 }, offMiddle = 0, fall = { span: 24000, view() {} }, control = () => r.ok, nearest = (hz, s) => Math.round(hz / s) * s, setState = f => { sent.push(f.rx_hz); r.state.rx_hz = f.rx_hz; };
    const state = r.state;` + app.slice(i, app.indexOf('\n  }\n', i) + 5) + 'return dragBy;')(r, sent, { now: () => 0 });
  drag(1000, false); drag(2000, false); assert.deepEqual(sent, [14075000, 14076000]); r.ok = false; drag(3000, false); r.ok = true; drag(4000, false); drag(5000, true); assert.equal(sent.length, 2, 'the rest of it tunes nothing');
  r.state.rx_hz = 7074000; drag(1000, false); drag(1000, true); assert.deepEqual(sent.slice(2), [7075000], 'from the dial as it is now'); r.ok = false; drag(500, false); drag(500, true); r.ok = true; r.state.rx_hz = 3573000; drag(-1000, false); assert.equal(sent.at(-1), 3572000);
});
