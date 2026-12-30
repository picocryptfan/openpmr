'use strict';
// A stop from anywhere ends everything the page still holds: the CW words it hands the radio one by one, a form's pieces,
// what waits in the session's queue. The radio here keys as firmware/cwtext does and says no more than that firmware does:
// how full its queue is, twice a second and as it empties. It names nobody who stopped it.
const test = require('node:test');
const assert = require('node:assert/strict');
const fs = require('node:fs'), path = require('node:path');
const O = require('../oproto.js'), Cw = require('../cw.js'), N = require('../nbems.js');
const { Session } = require('../link.js');
const T = O.T, flush = () => new Promise(r => setImmediate(r));
const app = fs.readFileSync(path.join(__dirname, '..', 'app.js'), 'utf8');

// The keyer: chars leave the queue as they begin; the air ends a break after the last one. Each word of it reaches the page
// `late` ms later, and each word of the page's reaches it `late` ms later.
class Keyer {
  constructor(o) { Object.assign(this, { wpm: 20, late: 20, t: 0, q: '', at: 0, off: 0, on: false, toldAt: -1e9, had: false, wire: [], keyed: [], took: false, seq: 0 }, o); this.tm = Cw.times(this.wpm); }
  later(fn) { this.last = Math.max(this.last || 0, this.t + (typeof this.late === 'function' ? this.late() : this.late)); this.wire.push([this.last, fn]); }   // a port keeps the order
  say(seq) { const f = { target: 1, wpm: this.wpm, queued: this.q.length, room: 128 - this.q.length, seq }; this.later(() => this.onText(f)); }
  air(on) { if (this.on !== on) { this.on = on; this.later(() => this.onAir(on)); } }
  give(w) { const seq = ++this.seq; this.later(() => { this.q += w; this.say(seq); }); return seq; }
  ask() { this.later(() => this.say(++this.seq)); }
  clear() { const seq = ++this.seq; this.later(() => { this.q = ''; this.say(seq); this.drop(); }); }
  drop() { this.q = ''; this.at = this.t; this.off = 0; this.air(false); }
  step(ms) {
    this.t += ms;
    const now = this.wire.filter(x => x[0] <= this.t); this.wire = this.wire.filter(x => x[0] > this.t);
    now.sort((a, b) => a[0] - b[0]).forEach(x => x[1]());
    if (this.took) this.q = '';
    while (this.q && this.t >= this.at) {
      const c = this.q[0]; this.q = this.q.slice(1); this.air(true);
      this.at = Math.max(this.at, this.t - ms) + (c === ' ' ? this.tm.word - this.tm.char : Cw.duration(c, this.tm));
      this.keyed.push([this.t, c]); this.off = this.at + 300;
    }
    if (this.q && this.t - this.toldAt >= 500) { this.toldAt = this.t; this.had = true; this.say(0); } else if (!this.q && this.had) { this.had = false; this.say(0); }
    if (this.on && !this.q && this.t >= this.off) this.air(false);
  }
}
// app.js's wiring in small: what the radio says goes to the sender, and a cut clears both
function rig(o, text) {
  const k = new Keyer(o), s = new Cw.Sender(w => k.give(w), () => k.ask()), r = { k, s, cuts: 0 };
  const cut = yes => { if (yes) { r.cuts++; s.clear(); k.clear(); } };
  k.onText = f => cut(s.radio(f, k.t)); k.onAir = on => { if (!on) cut(s.offAir(k.t)); };
  s.radio({ queued: 0, room: 128, wpm: k.wpm }, 0);
  if (text) s.add(text);
  let next = 0;
  r.run = (ms, tick) => { for (const end = k.t + ms; k.t < end;) { k.step(10); if (k.t >= next) { next = k.t + (tick || 50); s.tick(k.t); } } };
  return r;
}
const TEXT = 'CQ CQ CQ DE X1TEST X1TEST E E T PARIS 5NN 73 E E K THE QUICK BROWN FOX';

test('a text the radio dropped, whoever stopped it, is not sent on: any moment, any speed', () => {
  let tried = 0;
  for (const wpm of [8, 13, 20, 30, 45]) for (let at = 200; at < 9000; at += 130) {
    const r = rig({ wpm }, TEXT);
    r.run(at);
    if (!r.s.words.length) continue;
    tried++;
    r.k.drop(); const t0 = r.k.t, n = r.k.keyed.length;
    r.run(15000);
    const after = r.k.keyed.slice(n);
    assert.ok(!r.s.words.length && !r.k.q && after.every(([t]) => t - t0 < 400), `${wpm} wpm, stopped at ${at} ms: "${after.map(x => x[1]).join('')}" went out up to ${after.length && after[after.length - 1][0] - t0} ms later`);
  }
  assert.ok(tried > 200, String(tried));
});

test("the radio's own key held down: what comes meanwhile is swallowed, and nothing follows the release", () => {
  for (const wpm of [13, 20, 30]) for (const held of [100, 1000, 3000]) for (let at = 300; at < 4000; at += 410) {
    const r = rig({ wpm }, TEXT);
    r.run(at); r.k.took = true; r.k.drop(); const n = r.k.keyed.length;
    r.run(held); r.k.took = false; r.run(15000);
    assert.ok(r.k.keyed.length - n <= 5 && !r.s.words.length, `${wpm} wpm, ${at} ms, held ${held}: ${r.k.keyed.length - n} more`);
  }
});

test('a text nobody stops goes out whole: a slow page, a slow line, a word that is late', () => {
  let x = 7; const rnd = n => (x = (x * 48271) % 2147483647) % n;
  for (const wpm of [5, 13, 20, 30, 50]) for (const [late, tick] of [[20, 50], [150, 50], [() => 5 + rnd(250), 50], [20, 1000], [200, 1000], [20, 4000]]) {
    const r = rig({ wpm, late }, TEXT);
    r.run(240000, tick);
    assert.equal(r.k.keyed.map(k => k[1]).join('').trim(), TEXT, `${wpm} wpm, tick ${tick}`);
    assert.equal(r.cuts, 0, `${wpm} wpm, tick ${tick}`);
  }
});

test('after a stop of its own the next text waits for the old one to be gone, then goes out whole', () => {
  for (const gap of [0, 30, 200, 1000]) {
    const r = rig({}, TEXT);
    r.run(2500); r.s.clear(); r.k.clear(); r.run(gap);
    const n = r.k.keyed.length; r.s.add('TU 73');
    r.run(20000);
    assert.equal(r.k.keyed.slice(n).map(k => k[1]).join('').trim(), 'TU 73');
    assert.equal(r.cuts, 0);
  }
});

test('a radio that never says how full it is: off the air in the middle of a word ends the text', () => {
  const sent = [], s = new Cw.Sender(w => { sent.push(w); return true; });
  s.setSpeed(20); s.add('PARIS PARIS PARIS'); s.tick(0);
  assert.equal(s.offAir(500), true);
  assert.equal(s.offAir(2900), false);   // its own end of the word
});

// ---- the session: what tells it
function session() {
  const out = [], t = { open: async () => {}, close: async () => {}, write(b) { const d = new O.Decoder(); for (const f of d.feed(b, 0)) out.push([f.type, O.decodePayload(f.type, f.payload), f.seq]); } };
  const s = new Session(t, { name: 'test' });
  s.t.onData = b => s.feed(b); s.connected = true; s.radio = {}; s.access = O.Access.CONTROL; s.halts = 0;
  s.on('halt', () => s.halts++);
  return { s, out, from: (type, f, seq) => s.feed(O.encode(type, seq || 0, f)) };
}

test("another program's stop, a trip, the timer, the operator: the session says halt and takes back what waits", async () => {
  const stops = [[T.TEXT_SEND, { target: 1, flags: O.TS.CLEAR, text: '' }], [T.FT8_SEND, { action: 0, parity: 0, hz: 0, text: '' }], [T.JS8_SEND, { action: 0, value: 0, text: '' }],
    [T.SSTV_SEND, { action: 0, mode: 0 }], [T.WSPR_CTL, { action: 0, every: 0, hours: 0, dw: 0, tone: 0 }],
    [T.SETTING, { item: 16553, flags: 3, value: 1, min: 0, max: 1, text: '' }], [T.PTT_STATE, { on: 0, reason: 1, txcheck: 34 }], [T.PTT_STATE, { on: 0, reason: 1, txcheck: 33 }], [T.PTT_STATE, { on: 0, reason: 6, txcheck: 0 }], [T.PTT_STATE, { on: 0, reason: 3, txcheck: 0 }]];
  for (const [type, f] of stops) {
    const { s, out, from } = session();
    const first = s.request(T.TEXT_SEND, { target: 3, flags: 1, text: 'ON ITS WAY' }, [T.TEXT_STATE]).catch(e => e), second = s.request(T.FT8_SEND, { action: 1, parity: 0, hz: 0, text: 'CQ' }, [T.FT8_TX]).catch(e => e);
    await flush();
    from(type, f);
    assert.equal(s.halts, 1, O.NAMES[type]);
    assert.ok((await second).takenBack, 'the start that waited is never sent');
    assert.deepEqual(out.map(x => [x[0], x[1].flags]), [[T.TEXT_SEND, 1], [T.TEXT_SEND, O.TS.CLEAR]], "and the one on the wire has its stop behind it");
    clearTimeout(s.pending.timer); first.then(() => {});
  }
  // these end nothing: a key-up as asked, one refused as another has the key or for want of control, a cut message
  for (const f of [{ on: 0, reason: 0, txcheck: 0 }, { on: 0, reason: 4, txcheck: 0 }, { on: 0, reason: 2, txcheck: 0 }, { on: 0, reason: 1, txcheck: 51 }, { on: 1, reason: 0, txcheck: 0 }]) {
    const { s, from } = session(); from(T.PTT_STATE, f); assert.equal(s.halts, 0, JSON.stringify(f));
  }
});

// ---- the page's own code for it, cut out of app.js
function page() {
  const cut = (a, b) => { const i = app.indexOf(a), j = app.indexOf(b, i); assert.ok(i > 0 && j > i, a); return app.slice(i, j); };
  const { s, out, from } = session();
  let t = 0; const timers = [];
  s.has = () => true;
  const els = {}, el = id => (els[id] = els[id] || { textContent: '', value: '', disabled: false, addEventListener() {}, min: 0, max: 99 });
  const wire = [...app.matchAll(/^ +(?:session)?\.on\('(?:textstate|halt|state|error)', .*cw.*$/gm)].map(m => m[0].trim().replace(/^session/, '').replace(/;$/, ''));
  assert.equal(wire.length, 4, wire.join('\n'));
  const f = new Function('O', 'Cw', 'session', '$', 'performance', 'setInterval', 'clearInterval', 'window', 'txHub', 'control', 'localStorage', `
    const CW_KEY = 'x', demo = null; let state = null; const retuned = () => {}, showState = () => {};
    ${cut('const cwDefaults =', '  // The presets (A-CALL')}
    session${wire.join('\n      ')};
    return { cwSender, cwQueue, cwHalt };`);
  const p = f(O, Cw, s, el, { now: () => t }, fn => { timers.push(fn); return 1; }, () => { timers.length = 0; }, {}, { report() {}, again() {}, source() {} }, () => true, { getItem: () => null, setItem() {} });
  const texts = () => out.filter(x => x[0] === T.TEXT_SEND);
  return { ...p, s, out, from, texts, els, tick(ms) { t += ms; timers.forEach(fn => fn()); }, clears: () => texts().filter(x => x[1].flags === O.TS.CLEAR).length };
}

test("app.js: each of them empties the page's CW queue and sends the clear behind it, once", () => {
  const ways = {
    'the hub hands on a stop': p => p.from(T.TEXT_SEND, { target: 1, flags: O.TS.CLEAR, text: '' }),
    'the TX timer': p => p.from(T.PTT_STATE, { on: 0, reason: 1, txcheck: 34 }),
    'its queue is empty too soon': p => { p.tick(300); p.from(T.TEXT_STATE, { target: 1, wpm: 20, queued: 0, room: 128 }, 0); },
    'off the air in the middle of a word': p => { p.from(T.STATE, { rx_hz: 7e6, tx_hz: 7e6, mode: 3, flags: 1, filter_hz: 500, power_dw: 10 }); p.tick(900); p.from(T.STATE, { rx_hz: 7e6, tx_hz: 7e6, mode: 3, flags: 0, filter_hz: 500, power_dw: 10 }); },
  };
  for (const [name, stop] of Object.entries(ways)) {
    const p = page();
    p.from(T.TEXT_STATE, { target: 1, wpm: 20, queued: 0, room: 128 }, 0);
    assert.ok(p.cwQueue('PARISPARIS PARIS PARIS PARIS'));
    const w = p.texts()[0];
    assert.equal(w[1].text, 'PARISPARIS ');
    p.from(T.TEXT_STATE, { target: 1, wpm: 20, queued: 10, room: 118 }, w[2]);
    p.tick(100); assert.equal(p.texts().length, 1, 'the radio has enough');
    stop(p);
    assert.equal(p.cwSender.queued, '', name);
    assert.equal(p.clears(), 1, name);
    p.tick(3000); p.tick(3000);
    assert.equal(p.texts().length, 2, name + ': nothing after it');
    assert.match(p.els['cw-why'].textContent, /^The sending was stopped: 3 words were not sent\.$/, name);
  }
});

// ---- a form, given to the radio in pieces
test('a form stopped while pieces are left ends there, with the clear behind it', async () => {
  let t = 0; const sent = []; let answer;
  const mk = () => { sent.length = 0; return new N.Feeder((target, text) => { sent.push(text); return new Promise(r => { answer = r; }); }, () => t); };
  const form = 'x'.repeat(400);
  let f = mk(); f.start(3, form, 0); answer({ queued: 126, room: 0 }); await flush();
  t += 500; f.state({ target: 3, queued: 0, room: 126 }); await flush();
  assert.deepEqual([f.active, f.error, sent.length], [false, 'ended', 1], 'empty with room: a stop dropped it');
  f = mk(); f.start(3, form, 0); answer({ queued: 126, room: 0 }); await flush();
  t += 500; f.state({ target: 3, queued: 116, room: 10 }); await flush(); assert.equal(sent.length, 2);
  f.state({ target: 3, queued: 0, room: 126 }); answer({ queued: 10, room: 116 }); await flush();
  assert.deepEqual([f.active, f.error, sent.length], [false, 'ended', 2], 'with a piece on its way');
  f = mk(); f.start(3, form, 0); answer({ queued: 126, room: 0 }); await flush();
  t += 500; f.state({ target: 3, queued: 116, room: 10 }); await flush(); t += 100; answer({ queued: 10, room: 116 }); await flush();
  assert.deepEqual([f.active, f.error, sent.length], [false, 'ended', 2], 'the piece came just behind the stop, and nothing else said so');
  f = mk(); f.start(3, form, 0); answer({ queued: 126, room: 0 }); await flush();
  for (let q = 126; f.active;) { t += 500; q -= 15; f.state({ target: 3, queued: q, room: 126 - q }); await flush(); q += sent[sent.length - 1].length; answer({ queued: q, room: 126 - q }); await flush(); }
  assert.deepEqual([f.error, f.sent, sent.join('').length], [null, 400, 400], 'PSK125 at 30 characters a second goes on to its end');
  const ui = fs.readFileSync(path.join(__dirname, '..', 'nbems-ui.js'), 'utf8');
  assert.match(ui, /feed\.error === 'ended'\) \{ clear\(\);/);
  assert.match(ui, /\.on\('halt', \(\) => \{ if \(feed\.active\) \{ feed\.fail\('ended'\); finished\(\); \} \}\)/);
});
