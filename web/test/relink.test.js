'use strict';
// relink.js after a restart: the radio takes about 2.5 s to answer HELLO; the page waits quietly and says nothing
// unless it never answers (app-fixes, 7 Dec 2026).
const test = require('node:test');
const assert = require('node:assert/strict');
const R = require('../relink.js');

// a fake page: connect(port, opts) says its failure unless opts.quiet, like app.js; the radio answers from answerAt
function page(answerAt) {
  let t = 0, up = false;
  const said = [], port = { vid: 0x0483, pid: 0x5740, serial: 'A1' };
  const connect = async (p, opts = {}) => {
    if (!opts.quiet) said.push('Connecting...');
    if (t >= answerAt) { up = true; return; }
    t += 1000; // HELLO's wait for a reply
    if (!opts.quiet) said.push('The radio did not answer HELLO within 1000 ms.');
  };
  const reconnect = () => R.reconnect({ last: port, ports: async () => [port], session: () => (up ? { connected: true } : null), connect });
  return { said, reconnect, open: () => up, now: () => t, sleep: async ms => { t += ms; }, at: () => t };
}

test('a radio that answers HELLO 2.5 s after its restart: connected, nothing said before', async () => {
  const p = page(2500);
  assert.equal(await R.comeBack({ reconnect: p.reconnect, open: p.open, now: p.now, sleep: p.sleep }), true);
  assert.deepEqual(p.said, []);
});

test('a radio that never answers: tried quietly for at least 10 s, then false for the caller to say so', async () => {
  const p = page(Infinity);
  let tries = 0;
  const reconnect = () => { tries++; return p.reconnect(); };
  assert.equal(await R.comeBack({ reconnect, open: p.open, capMs: 3000, now: p.now, sleep: p.sleep }), false);
  assert.ok(p.at() >= R.RESTART_MS && R.RESTART_MS >= 10000, 'gave up after ' + p.at() + ' ms');
  assert.ok(tries > 3);
  assert.deepEqual(p.said, []);
});

test('comeBack: already up, nothing tried', async () => {
  let tries = 0;
  assert.equal(await R.comeBack({ reconnect: async () => { tries++; return true; }, open: () => true }), true);
  assert.equal(tries, 0);
});

// after a restart the page comes back by itself and never asks for control, even if it held it (#95 review)
function held(answerAt, access = 0) {
  const p = page(answerAt), asked = [];
  let s = null;
  const reconnect = async () => { const ok = await p.reconnect(); if (ok) s = { connected: true, access, askControl: async () => asked.push(1) }; return ok; };
  return { p, asked, o: { reconnect, open: () => !!(s && s.connected), session: () => s, now: p.now, sleep: p.sleep } };
}
test('rejoin: held control, the link lost: back and control asked again', async () => {
  const h = held(2500);
  assert.equal(await R.rejoin({ ...h.o, had: true, why: 'lost' }), 'asked');
  assert.equal(h.asked.length, 1);
});
test('rejoin: no control held: back by itself, control not asked (app-replug)', async () => {
  const h = held(2500);
  assert.equal(await R.rejoin({ ...h.o, had: false, why: 'lost' }), 'back');
  assert.equal(h.asked.length, 0);
});
test('rejoin: the page closed it: nothing tried', async () => {
  const h = held(2500);
  assert.equal(await R.rejoin({ ...h.o, had: true, why: 'closed' }), 'none');
});
test('rejoin: the radio never back: gone, nothing asked', async () => {
  const h = held(1e9);
  assert.equal(await R.rejoin({ ...h.o, had: true, why: 'lost', capMs: 3000 }), 'gone');
  assert.equal(h.asked.length, 0);
});
test('rejoin: control already given back by the radio: not asked twice', async () => {
  const h = held(2500, 2);
  assert.equal(await R.rejoin({ ...h.o, had: true, why: 'lost' }), 'asked');
  assert.equal(h.asked.length, 0);
});

// app-replug (#82): the cable pulled, plugged back in later; the user's Disconnect stops the tries
const O = require('../oproto.js');
const { Session } = require('../link.js');
const { DemoRadio, DemoTransport } = require('../demo.js');
function cable(plugAt, o = {}) {
  let t = 0, up = false, plugged = false, tries = 0;
  const port = { vid: 0x5680, pid: 0x5740, serial: 'A2A' }, other = { vid: 0x5680, pid: 0x5740, serial: 'B07' };
  const connect = async () => { tries++; if (o.dead) { t += 1000; return; } up = true; };
  const ports = async () => (plugged ? [other, port] : [other]);
  const reconnect = R.once(() => R.reconnect({ last: port, ports, session: () => (up ? { connected: true } : null), connect }));
  const sleep = async ms => { t += ms; plugged = t >= plugAt && (o.unplugAt === undefined || t < o.unplugAt || t >= o.replugAt); if (o.at) o.at(t); };
  return { o: { why: 'lost', had: false, last: port, ports, reconnect, open: () => up, session: () => null, capMs: 60000, now: () => t, sleep },
    tries: () => tries, at: () => t };
}
test('replug: unplugged for 5 minutes, then back: reconnected by itself', async () => {
  const c = cable(300000);
  assert.equal(await R.rejoin(c.o), 'back');
  assert.equal(c.tries(), 1);
  assert.ok(c.at() >= 300000);
});
test('replug: the user pressed Disconnect, then plugged it back: nothing tried', async () => {
  const c = cable(1000);
  assert.equal(await R.rejoin({ ...c.o, why: 'closed' }), 'none');
  assert.equal(c.tries(), 0);
});
test('replug: Disconnect pressed while it waits: no try after it, even once the radio is back', async () => {
  let off = false;
  const c = cable(200000);
  const o = { ...c.o, stop: () => off };
  const run = R.rejoin({ ...o, sleep: async ms => { await c.o.sleep(ms); if (c.at() >= 90000) off = true; } });
  assert.equal(await run, 'stopped');
  assert.equal(c.tries(), 0);
});
test('replug: a port that stays but never answers: tried for the first minute, then only after it goes and comes back', async () => {
  let at90 = null;
  const c = cable(0, { dead: true, unplugAt: 120000, replugAt: 150000 });
  let off = false;
  const sleep = async ms => { await c.o.sleep(ms); if (c.at() >= 90000 && at90 === null) at90 = c.tries(); if (c.at() >= 400000) off = true; };
  assert.equal(await R.rejoin({ ...c.o, sleep, stop: () => off }), 'stopped');
  const after = c.tries() - at90;
  assert.ok(at90 > 10, 'tries in the first minute: ' + at90);
  assert.ok(after > 0 && after < 20, 'tries after the first minute, only for the replug: ' + after);
});
test('once: two reconnects at the same time share one try', async () => {
  let runs = 0, done;
  const f = R.once(() => { runs++; return new Promise(r => { done = r; }); });
  const a = f(), b = f();
  await new Promise(r => setImmediate(r));
  done(true);
  assert.deepEqual(await Promise.all([a, b]), [true, true]);
  assert.equal(runs, 1);
  f(); await new Promise(r => setImmediate(r)); assert.equal(runs, 2);
  done(true);
});
test('replug with a real session: the reconnect sends only the usual start-up (HELLO, the state read), never PTT or control', async () => {
  const radio = new DemoRadio(), types = [];
  const h = radio.handle.bind(radio);
  radio.handle = (fr, now) => { types.push(fr.type); return h(fr, now); };
  const port = { vid: 0x5680, pid: 0x5740, serial: 'A2A' };
  let s = null, tr = null, plugged = true, t = 0;
  const connect = async () => {   // app.js connect(): HELLO, then its start-up's state read and state stream
    tr = new DemoTransport({ radio, auto: false });
    s = new Session(tr, { name: 'node test' });
    try {
      await s.open();
      await s.getState();
      if (s.has(O.Cap.STATE)) await s.subscribe(O.Stream.STATE, 10, 0);
    } catch (e) { await s.close().catch(() => {}); }
  };
  const reconnect = R.once(() => R.reconnect({ last: port, session: () => s, connect, ports: async () => (plugged ? [port] : []) }));
  await connect();
  assert.ok(s.connected);
  const first = new Set(types);
  types.length = 0;
  tr.pull();
  plugged = false;
  assert.equal(s.connected, false);
  const r = await R.rejoin({ why: 'lost', had: false, last: port, ports: async () => (plugged ? [port] : []), reconnect,
    session: () => s, open: () => !!(s && s.connected), capMs: 60000, now: () => t,
    sleep: async ms => { t += ms; plugged = t >= 120000; } });
  assert.equal(r, 'back');
  assert.ok(s.connected);
  assert.ok(types.length > 0);
  for (const ty of types) assert.ok(first.has(ty), 'sent on reconnect but not on the first connect: ' + ty);
  for (const ty of [O.T.PTT, O.T.CONTROL, O.T.STATE_SET, O.T.TEXT_SEND]) assert.ok(!types.includes(ty), 'sent ' + ty);
  await s.close();
});

// #95 review: Connect, Disconnect or Demo pressed while an automatic try waits for HELLO. A stand-in port that opens
// once at a time, like a serial port, and a radio whose HELLO comes when the test says; the page as app.js: one
// session, the button through R.userTakes.
function bench() {
  const port = { vid: 0x5680, pid: 0x5740, serial: 'A2A', holder: null };
  const hellos = [], sessions = [];
  let session = null;
  class StandIn {
    constructor(p) { this.port = p; this.connected = false; sessions.push(this); }
    async open() {
      if (this.port) { if (this.port.holder) throw new Error('The port is already open.'); this.port.holder = this; }
      const ok = this.port ? await new Promise(r => hellos.push(r)) : true;   // HELLO's answer, when the test gives it
      if (!ok) throw new Error('The radio did not answer HELLO.');
      this.connected = true;
    }
    async close() { this.connected = false; if (this.port && this.port.holder === this) this.port.holder = null; }
  }
  const connect = async p => {   // app.js connect(): the new session replaces the page's, a failed open closes it
    const s = session = new StandIn(p);
    try { await s.open(); } catch (e) { await s.close(); }
  };
  const reconnect = R.once(() => R.reconnect({ last: port, ports: async () => [port], session: () => session, connect }));
  let stopped = false;
  const press = act => R.userTakes({ stop: () => { stopped = true; }, reconnect, session: () => session, act });
  const tick = () => new Promise(r => setImmediate(r));
  const answer = async (ok = true) => { await tick(); hellos.shift()(ok); await tick(); };
  const live = () => sessions.filter(x => x.connected);
  return { port, hellos, reconnect, connect, press, tick, answer, live, sessions, session: () => session, stopped: () => stopped };
}
test('userTakes: Connect during an automatic try that then answers: one session, on the port, the try\'s closed', async () => {
  const b = bench();
  const auto = b.reconnect();
  await b.tick();
  const pressed = b.press(() => b.connect(b.port));   // the user picks the same port in the picker
  await b.answer();                                   // the automatic try's HELLO comes
  assert.equal(await auto, true);
  await b.answer();                                   // the user's HELLO
  await pressed;
  assert.ok(b.stopped());
  assert.equal(b.sessions.length, 2);
  assert.deepEqual(b.live(), [b.session()]);
  assert.equal(b.port.holder, b.session());
});
test('userTakes: Disconnect during an automatic try that then answers: no session live, the port closed', async () => {
  const b = bench();
  const auto = b.reconnect();
  await b.tick();
  const pressed = b.press();
  await b.answer();
  await Promise.all([auto, pressed]);
  assert.ok(b.stopped());
  assert.deepEqual(b.live(), []);
  assert.equal(b.port.holder, null);
});
test('userTakes: Demo during an automatic try that then answers: only the demo live, the port closed', async () => {
  const b = bench();
  const auto = b.reconnect();
  await b.tick();
  const pressed = b.press(() => b.connect(null));   // the demo radio: no port
  await b.answer();
  await Promise.all([auto, pressed]);
  assert.deepEqual(b.live(), [b.session()]);
  assert.equal(b.session().port, null);
  assert.equal(b.port.holder, null);
});
test('userTakes: Connect during the update\'s tries after its restart: none opens the port while the picker is up', async () => {
  const b = bench();
  let t = 0, picked;
  const picker = new Promise(r => { picked = r; });
  const back = R.comeBack({ reconnect: b.reconnect, open: () => !!(b.session() && b.session().connected),
    now: () => t, sleep: async ms => { t += ms; await b.tick(); } });
  await b.tick();
  await b.answer(false);                  // the radio still restarting: the first try fails
  const pressed = b.press(async () => { await picker; await b.connect(b.port); });
  for (let i = 0; i < 10; i++) await b.tick();
  assert.equal(b.hellos.length, 0, 'a try opened the port while the picker was up');
  assert.equal(b.port.holder, null);
  picked();
  await b.answer();
  await pressed;
  assert.equal(await back, true);
  assert.deepEqual(b.live(), [b.session()]);
  assert.equal(b.port.holder, b.session());
});

// ---- fix-358-2: a restart learned from the link's drop ----
test('restarted: the radio started again between two looks at its uptime', () => {
  const was = { at: 1000000, up: 500000 };
  assert.equal(R.restarted(was, { at: 1060000, up: 560000 }), false);   // the same start
  assert.equal(R.restarted(was, { at: 1060000, up: 558500 }), false);   // a slow answer
  assert.equal(R.restarted(was, { at: 1012000, up: 4000 }), true);
  assert.equal(R.restarted({ at: 1000000, up: 3000 }, { at: 1010000, up: 4000 }), true);   // a radio just started
  assert.equal(R.restarted({ at: 0, up: 4294960000 }, { at: 10000, up: 2704 }), false);   // the u32 of ms wrapped
  assert.equal(R.restarted(was, { at: 1000000 + 86400000, up: 500000 + 86400000 - 4000 }), false);   // a day: the clocks drift
  assert.equal(R.restarted(null, was), false);
  assert.equal(R.restarted(was, null), false);
});
test('startLook: the uptime from DIAG_GET section 0; null when the radio has none or doesn\'t answer', async () => {
  const O = require('../oproto.js');
  const s = { has2: c => c === O.Cap2.DIAG, async request(type, f, replies) {
    assert.deepEqual([type, f, replies], [O.T.DIAG_GET, { section: 0, arg: 0 }, [O.T.DIAG]]);
    return { section: 0, arg: 0, data: Uint8Array.of(0, 0, 0, 1, 0x10, 0x27, 0, 0) };
  } };
  assert.deepEqual(await R.startLook(s, () => 77), { at: 77, up: 10000 });
  assert.equal(await R.startLook({ has2: () => false, request() { throw new Error('asked an old radio'); } }), null);
  assert.equal(await R.startLook({ has2: () => true, async request() { throw new Error('no answer'); } }), null);
  assert.equal(await R.startLook({ has2: () => true, async request() { return { data: Uint8Array.of(1) }; } }), null);
});
test('dropText: Bluetooth names a restart and the prompt; no promise to reconnect without the port\'s USB ids', () => {
  const usb = { usbVendorId: 0x5680, usbProductId: 0x5740 }, bt = { bluetoothServiceClassId: '00001101-0000-1000-8000-00805f9b34fb' };
  assert.equal(R.findable(usb), true);
  assert.equal(R.findable({ vid: 1, pid: 2, serial: null }), true);
  assert.equal(R.findable(bt), false);
  assert.equal(R.findable({}), false);
  assert.equal(R.findable(null), false);
  assert.match(R.dropText(usb, true), /reconnects by itself/);
  assert.match(R.dropText(bt, false), /Bluetooth.*restarts.*Transmit was stopped.*Connect.*radio.s screen/);
  assert.doesNotMatch(R.dropText(bt, false), /by itself/);
  assert.match(R.dropText({}, false), /Connect again/);
  for (const [p, a] of [[usb, true], [bt, false], [{}, false]]) assert.match(R.dropText(p, a), /Transmit was stopped/);
});

// fix-361-2 (review-361-2 M1): the rescue's own start, counted on the page
test('a rescue is shown with its count, until an update begins or the link goes', async () => {
  let t = 0, tick = null, shown = null, on = null;
  const sent = [];
  const s = { connected: true, on: (n, f) => { if (n === 'updstate') on = f; },
    request: async (type, f) => { sent.push([type, f]); on({ state: 0, next: 300 }); return { state: 0, next: 300 }; } };
  await R.watchRescue({ session: s, show: x => { shown = x; }, now: () => t, every: f => { tick = f; return 1; }, stop: () => { tick = null; } });
  assert.equal(shown, 'The radio is in rescue: update it, or it tries to start in 300 s.');
  t = 10500; tick();
  assert.match(shown, /in 290 s/);
  assert.equal(sent.length, 1, 'the count runs here: the page keeps asking nothing');
  on({ state: 2, next: 300 });                       // refused: the count starts over
  assert.match(shown, /in 300 s/);
  on({ state: 3, next: 0 });                         // an update began
  assert.equal(shown, ''); assert.equal(tick, null);
  on({ state: 0, next: 5 }); assert.match(shown, /in 5 s/);
  s.connected = false; tick();
  assert.equal(shown, ''); assert.equal(tick, null);
  on({ state: 0, next: 0 }); assert.equal(shown, '', 'an update\'s writer, no rescue');
  s.connected = true;
  await R.startNow(s);
  assert.deepEqual(sent[1], [require('../oproto.js').T.RESTART, { how: 1 }]);
});
