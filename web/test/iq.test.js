'use strict';
// The app's own spectrum (web/iq.js) on made-up samples: where a carrier, a dot and noise land, at each zoom; gaps; the
// picture worked out again after a zoom; the hub that owns stream 7; and the worker's source, run by itself.
const test = require('node:test'), assert = require('node:assert/strict'), vm = require('node:vm');
const IQ = require('../iq.js'), { Sharp, Hub, plan, fft, FS, MSG } = IQ;

let a0 = 1, b0 = 2, c0 = 3, d0 = 4; const rnd = () => { const t = (a0 + b0 | 0) + d0 | 0; d0 = d0 + 1 | 0; a0 = b0 ^ b0 >>> 9; b0 = c0 + (c0 << 3) | 0; c0 = (c0 << 21 | c0 >>> 11) + t | 0; return (t >>> 0) / 4294967296; };
const gauss = () => Math.sqrt(-2 * Math.log(1 - rnd())) * Math.cos(2 * Math.PI * rnd());
const LO = 14091000;
function bodies(secs, f, from = 0, centre = LO) {   // f(t s, sample) gives [i, q], 1 full scale; every block with the shift the radio would take
  const out = [], n = Math.floor(secs * FS / MSG); for (let m = 0; m < n; m++) {
    const body = new Uint8Array(904), v = new DataView(body.buffer), s = []; for (let i = 0; i < MSG; i++) s.push(f((m * MSG + i) / FS, m * MSG + i));
    for (let b = 0; b < 7; b++) { let top = 1e-9; for (let i = 0; i < 32; i++) top = Math.max(top, Math.abs(s[b * 32 + i][0]), Math.abs(s[b * 32 + i][1])); let k = 0; while (k < 8 && top * 2 ** (k + 1) < 0.999) k++; body[b] = k; for (let i = 0; i < 32; i++) for (let j = 0; j < 2; j++) v.setInt16(8 + (b * 32 + i) * 4 + 2 * j, Math.round(s[b * 32 + i][j] * 32767 * 2 ** k), true); }
    out.push({ counter: (from + m) & 0xFFFF, format: 1, centre_hz: centre, body });
  } return out;
}
const tone = (hz, amp, w = 0.001) => (t => [amp * Math.cos(2 * Math.PI * hz * t) + gauss() * w, amp * Math.sin(2 * Math.PI * hz * t) + gauss() * w]);
function draw(msgs, v) {   // all lines by their number
  const lines = new Map(), order = []; let mixed = 0; const s = new Sharp(l => { order.push([l.q, l.live]); for (let r = 0; r < l.rows; r++) lines.set(l.q + r, { px: l.db.slice(r * l.n, (r + 1) * l.n), l }); });
  for (const m of msgs) s.iq(m); s.view(Object.assign({ key: 1, v: 60, h: 100 }, v)); while (s.run(1e9)); return { lines, order, s, mixed };
}
const at = (mid, span, w) => { const per = span / w; return { per, a: Math.round(mid / per - w / 2), n: w }; };

test('the transform is the plain sum, for odd and even powers of two', () => {
  for (const n of [512, 1024]) {
    const p = plan(n), x = Array.from({ length: n }, () => [gauss(), gauss()]), re = new Float64Array(n), im = new Float64Array(n); x.forEach((v, i) => { re[p.rev[i]] = v[0]; im[p.rev[i]] = v[1]; }); fft(p, re, im);
    for (const k of [0, 1, 7, n / 2 - 1, n / 2, n - 3]) { let u = 0, w = 0; x.forEach(([a, b], i) => { const t = -2 * Math.PI * (k * i % n) / n; u += a * Math.cos(t) - b * Math.sin(t); w += a * Math.sin(t) + b * Math.cos(t); }); assert.ok(Math.hypot(re[k] - u, im[k] - w) < 1e-8, n + ' bin ' + k); }
  }
});

test('a carrier is one or two pixels wide and where it belongs, at every zoom and with the axis turned', () => {
  const hz = 10123.4, msgs = bodies(2, tone(hz, 0.05));
  for (const [span, most] of [[48000, 2], [24000, 2], [12000, 2], [6000, 3], [3000, 5]]) for (const flip of [false, true]) {
    const mid = (flip ? -1 : 1) * (LO + (span > 40000 ? 0 : hz + span / 7)), v = at(mid, span, 1200), d = draw(msgs, Object.assign({ flip }, v)), px = [...d.lines.values()][20].px, top = Math.max(...px), x = px.indexOf(top), want = ((flip ? -1 : 1) * (LO + hz)) / v.per - v.a - 0.5;
    assert.ok(Math.abs(x - want) <= 0.76, span + ' Hz' + (flip ? ' turned' : '') + ': at ' + x + ', wanted ' + want.toFixed(1));
    const wide = px.filter(p => p > top - 6).length; assert.ok(wide <= most, span + ' Hz: ' + wide + ' pixels within 6 dB of the top');
  }
});

test('a dot of Morse begins and ends within a line of its time', () => {
  const on = t => t % 0.2 < 0.06, msgs = bodies(3, t => { const e = on(t) ? 0.05 : 0; return [e * Math.cos(2 * Math.PI * 9000 * t) + gauss() * 0.001, e * Math.sin(2 * Math.PI * 9000 * t) + gauss() * 0.001]; }), v = at(LO + 9000, 24000, 1200), d = draw(msgs, v); let good = 0, all = 0;
  for (const [q, { px }] of d.lines) { const t0 = q / 60, t1 = (q + 1) / 60, edge = [t0 - 1 / 60, t1 + 1 / 60].some(t => on(t) !== on((t0 + t1) / 2)); if (edge) continue; const lit = Math.max(...px.slice(598, 603)) > -32; all++; if (lit === on((t0 + t1) / 2)) good++; }
  assert.ok(all > 40 && good === all, good + ' of ' + all + ' lines away from an edge are right');
});

test('noise keeps its level at every zoom, and its grain is fine', () => {
  const msgs = bodies(2.4, () => [gauss() * 0.01, gauss() * 0.01]), want = 10 * Math.log10(2 * 0.01 ** 2);
  for (const span of [48000, 24000, 6000]) {
    const d = draw(msgs, at(LO + (span < 40000 ? 9000 : 0), span, 1200)), rows = [...d.lines.entries()].sort((a, b) => a[0] - b[0]).map(e => e[1]).slice(5, 60); let e = 0, k = 0; for (const { px } of rows) for (let i = 100; i < 1100; i++) { e += 10 ** (px[i] / 10); k++; }
    if (span > 10000) assert.ok(Math.abs(10 * Math.log10(e / k) - want) < 1, span + ' Hz: ' + (10 * Math.log10(e / k)).toFixed(1) + ' dB, ' + want.toFixed(1) + ' put in');
    assert.ok(Math.abs(rows[30].l.noise[0] - want) < 1.2, 'told as ' + rows[30].l.noise[0].toFixed(1));
    if (span === 24000) { let m = 0, v = 0, c = 0, n = 0; for (const { px } of rows) for (let i = 100; i < 1100; i++) { m += px[i]; n++; } m /= n; for (const { px } of rows) for (let i = 100; i < 1100; i++) { v += (px[i] - m) ** 2; c += (px[i] - m) * (px[i + 3] - m); } assert.ok(c / v < 0.15, 'three pixels on it is another grain: ' + (c / v).toFixed(2)); }
  }
});

test('a gap in the counter is a gap in time, the same message twice is once, and the oscillator\'s own line goes', () => {
  const f = tone(9000, 0.05), msgs = bodies(3, t => { const [i, q] = f(t); return [i + 0.02, q - 0.01]; }), v = Object.assign({ h: 200 }, at(LO, 48000, 1200)), some = msgs.filter((m, i) => i < 300 || i >= 400); some.splice(50, 0, some[50]);
  const d = draw(some, v), px = q => d.lines.get(q).px, hit = q => Math.max(...px(q).slice(822, 828)); assert.equal(d.s.end, msgs.length * MSG, 'the time goes on');
  assert.ok(hit(Math.floor(200 * MSG / FS * 60)) > -40 && hit(Math.floor(500 * MSG / FS * 60)) > -40, 'the tone before and after'); assert.ok(hit(Math.floor(350 * MSG / FS * 60)) < -45, 'nothing in it');
  const dc = Math.max(...px(150).slice(598, 603)); assert.ok(dc < hit(150) - 25, 'the middle at ' + dc.toFixed(0) + ' dB, the tone at ' + hit(150).toFixed(0));
  const s = d.s; s.iq(Object.assign({}, msgs[0], { counter: 30000 })); assert.equal(s.end, MSG, 'a radio that started again: from the start');
});

test('lost frames: two beside a strong carrier leave no mark, more of them a gap and nothing else', () => {
  const near = (px, a, b) => { let e = 0; for (let i = a; i < b; i++) e += 10 ** (px[i] / 10); return 10 * Math.log10(e / (b - a)); }, live = (msgs, v) => { const L = new Map(), mids = new Set(), s = new Sharp(l => { if (l.live) { L.set(l.q, { px: l.db.slice(), from: l.from, till: l.till, noise: l.noise[0] }); if (l.trace) mids.add(Math.round(l.trace.centre)); } }); s.view(Object.assign({ key: 1, v: 60, h: 100 }, v)); for (const m of msgs) { s.iq(m); while (s.run(1e9)); } return { L, mids }; };
  const msgs = bodies(3, tone(9000, 0.2, 0.0001)), first = 320, q0 = Math.floor(first * MSG / FS * 60);   // 85 dB over the noise of a pixel
  for (const span of [24000, 6000]) for (const lost of [1, 2, 4, 30]) for (const wrap of [0, 65300]) {
    if (wrap && (span < 24000 || lost !== 2)) continue; const v = at(LO + 9000, span, 1200), all = msgs.map((m, i) => Object.assign({}, m, { counter: (i + wrap) & 0xFFFF })), A = live(all, v), B = live(all.filter((m, i) => i < first || i >= first + lost), v), name = lost + ' lost, ' + span + ' Hz: ';
    assert.deepEqual([...B.L.keys()], [...A.L.keys()], name + 'the same lines, in their order'); assert.deepEqual([...B.mids], [...A.mids], name + 'the trace stays where it was');
    for (const [q, b] of B.L) {
      const a = A.L.get(q); assert.ok(b.from === a.from && b.till === a.till, name + 'line ' + q + ' as wide'); if (q > 30) assert.ok(Math.abs(b.noise - a.noise) < 1.5, name + 'line ' + q + ' told noise ' + b.noise.toFixed(1) + ', it is ' + a.noise.toFixed(1));
      if (q < q0 - 8 || q > q0 + lost * 0.28 + 8) continue; const beside = near(b.px, 100, 540) - near(a.px, 100, 540), top = Math.max(...b.px.slice(595, 606)) - Math.max(...a.px.slice(595, 606));
      assert.ok(beside < (lost > 4 ? 10 : 1), name + 'line ' + q + ' beside the carrier ' + beside.toFixed(1) + ' dB up'); if (lost <= 4) assert.ok(Math.abs(top) < 0.5 && beside > (lost > 2 ? -7 : -3), name + 'line ' + q + ' the carrier ' + top.toFixed(1) + ' dB, beside it ' + beside.toFixed(1));
    }
  }
});

test('tuned: samples from another middle stay at their own frequency', () => {
  const one = bodies(1, tone(9000, 0.05)), two = bodies(1, tone(6000, 0.05), one.length, LO + 3000), d = draw([...one, ...two], at(LO + 9000, 12000, 1200));
  for (const [q, { px }] of d.lines) if (q > 5 && q < 110) assert.ok(Math.abs(px.indexOf(Math.max(...px)) - 600) <= 2, 'line ' + q + ' at ' + px.indexOf(Math.max(...px)));
});

test('after a zoom: the whole picture again, the lines that come first, then the newest back', () => {
  const msgs = bodies(4, tone(9000, 0.05)), d = draw(msgs, at(LO + 9000, 24000, 1200)); const firstLive = d.order.findIndex(o => o[1]), old = d.order.filter(o => !o[1]).map(o => o[0]);
  assert.equal(firstLive, 0); assert.ok(old.length > 3 && old.every((q, i) => !i || q < old[i - 1]), 'newest first'); const q = [...d.lines.keys()].sort((a, b) => a - b); assert.equal(q[q.length - 1] - q[0], q.length - 1, 'none missing'); assert.ok(q.length >= 100);
  d.lines.clear(); d.s.view(Object.assign({ key: 2, v: 60, h: 100 }, at(LO + 9000, 6000, 1200))); while (d.s.run(1e9)); assert.ok(d.lines.size >= 100); for (const { l } of d.lines.values()) assert.equal(l.key, 2);
  d.s.view(Object.assign({ key: 3, v: 60, h: 100 }, at(LO + 9000, 6000, 1200))); assert.equal(d.s.run(1e9, 5), true, 'a little at a time');
});

test('the hub: asks while a picture is on the screen, gives the lines to the last one, lets go 2 s after', async () => {
  let t = 5000; const subs = [], got = { a: 0, b: 0 }, h = new Hub({ worker: false, now: () => t, later: f => f(), subscribe: async on => { subs.push(on); return 214; } }), a = { lines: () => got.a++ }, b = { lines: () => got.b++ }, view = Object.assign({ key: 1, v: 60, h: 10 }, at(LO + 9000, 24000, 400));
  const msgs = bodies(3, tone(9000, 0.05)); let k = 0; const run = (n, who) => { for (let i = 0; i < n; i++) { t += 14; if (who) h.want(who, view); for (let j = 0; j < 3; j++) h.iq(msgs[k++]); } };
  h.want(a, view); assert.deepEqual(subs, [true]); run(40, a); assert.ok(got.a > 5 && !got.b); run(40, b); const was = got.a; assert.ok(got.b > 5); run(20, b); assert.equal(got.a, was, 'the other gets none'); assert.deepEqual(subs, [true], 'asked once');
  t += 2100; h.iq(msgs[k++]); assert.deepEqual(subs, [true, false], 'nothing on the screen'); await null;
  const none = new Hub({ worker: false, now: () => t, later: f => f(), subscribe: async () => 0 }); none.want(a, view); await new Promise(r => setImmediate(r)); assert.equal(none.no, true, 'a link that cannot carry it');
});

test('a session has one hub, only where the radio says it has the I/Q', () => {
  const O = require('../oproto.js'), kept = globalThis.Oproto; globalThis.Oproto = O; const on = {}, session = caps => ({ connected: true, has2: c => !!(caps & c), on(k, f) { on[k] = f; return this; }, subscribe: async () => ({ rate: 214 }) });
  try { assert.equal(IQ.link(session(0)), null); assert.equal(IQ.link(null), null); const s = session(O.Cap2.IQ), h = IQ.link(s); assert.ok(h && IQ.link(s) === h); on.close(); assert.notEqual(IQ.link(s), h); } finally { globalThis.Oproto = kept; }
});

test('the worker\'s source stands by itself', async () => {
  const out = [], self = { postMessage: m => out.push(m) }, ports = []; class MessageChannel { constructor() { this.port1 = {}; this.port2 = { postMessage: () => ports.push(this.port1) }; } }
  vm.runInNewContext('(' + IQ.serve + ')(self,(' + IQ.make + ')())', { self, MessageChannel, performance: { now: () => Date.now() } });
  for (const m of bodies(1, tone(9000, 0.05))) self.onmessage({ data: { iq: m } }); self.onmessage({ data: { view: Object.assign({ key: 9, v: 60, h: 20 }, at(LO + 9000, 24000, 400)) } });
  while (ports.length) ports.shift().onmessage(); const l = out.filter(m => m.db); assert.ok(l.length >= 3 && l.every(m => m.key === 9) && l.some(m => m.live) && l.some(m => m.rows === 16)); const px = l[0].db.slice(0, 400); assert.ok(Math.abs(px.indexOf(Math.max(...px)) - 200) <= 1);
});

test('five lost frames: the two soft ends never meet, so the rest of the line beside a strong carrier stays dark', () => {
  const v = Object.assign({ key: 1, v: 60, h: 200 }, at(LO, 24000, 800)), all = bodies(1.6, tone(5000, 0.05, 1e-5));
  const lit = lost => { let most = 0; for (const [q, { px, l }] of draw(all.filter((_, i) => i < 150 || i >= 150 + lost), v).lines) if (q > 20) most = Math.max(most, px.filter(d => d > l.noise[0] + 14).length); return most; };
  const none = lit(0); for (const lost of [4, 5, 6, 7, 9]) assert.ok(lit(lost) < 200, lost + ' lost: ' + lit(lost) + ' of 800 columns over the noise, ' + none + ' with none lost');
});

test('a processor too slow for it: the lines go on, never more than about 2 s old', () => {
  const out = [], s = new Sharp(l => { if (l.live) out.push(s.end / FS - l.q / 60); }); s.view(Object.assign({ key: 1, v: 60, h: 200 }, at(LO, 24000, 800)));
  const all = bodies(1, () => [gauss() * 1e-3, gauss() * 1e-3]); let bank = 0, late = 0, n = 0;
  for (let i = 0; i < 214 * 40; i++) { s.iq(Object.assign({}, all[i % all.length], { counter: i & 0xFFFF })); bank += 0.5 * s.v.looks * 60 * MSG / FS; while (bank >= 1) { bank--; s.run(1e9, 1); } if (i === 214 * 20) { n = out.length; out.length = 0; } }
  for (const a of out) late = Math.max(late, a); assert.ok(n > 100 && out.length > 100, 'lines in the first and the last 20 s: ' + n + ', ' + out.length); assert.ok(late < 2.6, 'the oldest ' + late.toFixed(1) + ' s');
});

test('frames lost in the first moment: the noise level is learned all the same', () => {
  const { Fall } = require('../fall.js'), L = new (require('../fall.js').Level)(); L.to(NaN, -40, 1 / 60); L.to(-90, -40, 1 / 60); L.to(NaN, -40, 1 / 60); L.to(-90, -40, 1 / 60); assert.equal(L.floor, -90); assert.ok(L.top > L.floor && Fall);
});

test('another page on the same link has the I/Q on: a page with no picture on the screen works nothing out', () => {
  let t = 0; const h = new Hub({ subscribe: () => Promise.resolve(214), now: () => t, worker: false, later: () => {} }), f = bodies(0.02, tone(1000, 0.1))[0]; h.want({ lines() {} }, Object.assign({ key: 1, v: 60, h: 100 }, at(LO, 24000, 400)));
  h.iq(f); assert.equal(h.s.end, MSG); t = 3000; h.iq(Object.assign({}, f, { counter: 1 })); for (const c of [2, 3]) h.iq(Object.assign({}, f, { counter: c })); assert.equal(h.on, false); assert.equal(h.s.end, MSG, 'neither the frame that ends it nor the next two');
});
