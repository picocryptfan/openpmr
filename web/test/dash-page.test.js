'use strict';
// The page inside Dashboard (link.js, PageTransport): window.radioPage carries its frames to the connector. The connector
// here is a made-up one; app/connector/tests/run.py ("page") holds the real one to the same words.
const { test } = require('node:test');
const assert = require('node:assert');
const O = require('../oproto.js'), { Session, PageTransport } = require('../link.js');
const T = O.T, tick = ms => new Promise(r => setTimeout(r, ms || 0));

// A door as Dashboard makes it, and a connector behind it that knows HELLO, PING and SUBSCRIBE.
function made(o) {
  const door = { sent: [], onmessage: null, send(m) { this.sent.push(m); setTimeout(() => con.heard(m), 0); } };
  const con = { up: true, home: false, frames: [], answer: true, ...o,
    dec: new O.Decoder(),
    say(m) { if (door.onmessage) door.onmessage(m); },
    frame(type, seq, f) { this.say(Buffer.from(O.encode(type, seq, f)).toString('base64')); },
    heard(m) {
      if (!this.answer) return;
      if (typeof m === 'object') { if (m.open) this.say(this.up ? { up: true, home: this.home, whole: this.whole } : { up: false, why: 'Plug the radio in.' }); return; }
      for (const fr of this.dec.feed(Uint8Array.from(Buffer.from(m, 'base64')), 0)) {
        this.frames.push(fr.type);
        if (fr.type === T.HELLO) this.frame(T.HELLO_ACK, fr.seq, { major: 1, minor: 6, max_payload: 1024, model: 1, variant: 0, caps: 1, access: 2, release: 'sim', caps2: 0 });
        if (fr.type === T.PING) this.frame(T.PONG, fr.seq, { token: 0 });
      }
    } };
  return { door, con };
}
const doc = () => ({ hidden: false, on: [], addEventListener(_, f) { this.on.push(f); }, removeEventListener(_, f) { this.on = this.on.filter(x => x !== f); } });

test('it opens without a picker, and frames go both ways as base64', async () => {
  const { door, con } = made(), s = new Session(new PageTransport(door, doc()));
  const ack = await s.open();
  assert.equal(ack.release, 'sim');
  assert.deepEqual(door.sent[0], { open: true, shown: true });
  assert.equal(typeof door.sent[1], 'string');
  assert.deepEqual(con.frames, [T.HELLO]);
  await s.close();
  await tick();
  assert.deepEqual(con.frames, [T.HELLO, T.BYE]);
});

test('without a radio it waits, says why, and opens when the radio comes', async () => {
  const { door, con } = made({ up: false }), t = new PageTransport(door, doc()), said = [];
  t.onWait = w => said.push(w);
  let open = false;
  const p = t.open().then(() => { open = true; });
  await tick(20);
  assert.deepEqual([open, said], [false, ['Plug the radio in.']]);
  con.up = true; con.say({ up: true, home: true });
  await p;
  assert.equal(t.near, false);
  await t.close();
});

test('a new connector, or a radio that goes, closes the session at once with the reason', async () => {
  const { door, con } = made(), t = new PageTransport(door, doc()), s = new Session(t), closed = [];
  s.on('close', e => closed.push(e.why));
  await s.open();
  con.say({ up: false, why: 'The cable went away.' });
  assert.deepEqual([closed, t.why, s.connected], [['lost'], 'The cable went away.', false]);
  con.say({ up: false, why: 'again' });
  assert.equal(closed.length, 1);
});

test('silence of the connector closes the session; a page that slept does not', async () => {
  const { door } = made(); let now = 0;
  const t = new PageTransport(door, doc(), () => now), s = new Session(t), closed = [];
  s.on('close', e => closed.push(e.why));
  await s.open();
  now = 60000; t.watch();                                        // timers stood still for a minute
  assert.deepEqual(closed, []);
  for (let i = 0; i < 4; i++) { now += 2000; t.watch(); }
  assert.deepEqual(closed, ['lost']);
});

test('it says when it is shown and when not, and no more once it is closed', async () => {
  const { door } = made(), d = doc(), t = new PageTransport(door, d);
  await t.open();
  d.hidden = true; d.on[0]();
  assert.deepEqual(door.sent.at(-1), { shown: false });
  d.hidden = false; d.on[0]();
  assert.deepEqual(door.sent.at(-1), { shown: true });
  await t.close();
  assert.equal(d.on.length, 0);
});

test('a refusal says so in words that fit where the radio is', async () => {
  const { door } = made(), s = new Session(new PageTransport(door, doc()));
  await s.open();
  const no = (code, detail) => s.refusal(T.PTT, { code, detail }).message;
  assert.match(no(O.Err.NOT_ON_LINK, 4), /inside Dashboard/);
  assert.match(no(O.Err.BUSY, 0xE5), /^The radio is sending/);
  s.t.near = false;
  assert.match(no(O.Err.BUSY, 0xE5), /^The radio at home is sending/);
  await s.close();
});

test('on the cable the page is no far end, a stop reaches everything, and a radio at home never counts as the cable', async () => {
  const { door, con } = made({ whole: true }), t = new PageTransport(door, doc()), s = new Session(t), said = [];
  t.onWhole = w => said.push(w);
  await s.open();
  assert.deepEqual([t.whole, t.far, t.held, t.near, said], [true, false, true, true, [true]]);
  con.frames.length = 0;
  assert.equal(s.stopAny(), true);
  await tick(5);
  assert.deepEqual(con.frames, [T.PTT, T.FT8_SEND, T.JS8_SEND, T.SSTV_SEND, T.WSPR_CTL, T.TEXT_SEND, T.TEXT_SEND, T.TEXT_SEND, T.TEXT_SEND, T.TEXT_SEND]);
  let why = null;
  t.onClose = w => { why = w; };
  con.say({ up: true, home: false, whole: false });   // other rights: the page starts over with them
  assert.equal(why, 'lost');
  for (const o of [{ whole: true, home: true }, { whole: undefined }, { whole: 1 }]) {
    const m = made(o), u = new PageTransport(m.door, doc()), z = new Session(u);
    await z.open();
    assert.deepEqual([u.whole, u.far], [false, true]);
    await z.close();
  }
});

test('a change held back by something left on says what it is and what turns it off', async () => {
  const { door, con } = made({ whole: true }), s = new Session(new PageTransport(door, doc())), left = [];
  s.on('left', l => left.push(l));
  await s.open();
  const heard = con.heard;
  let detail = 0xE8;
  con.heard = m => {
    if (typeof m !== 'string') return heard.call(con, m);
    for (const f of new O.Decoder().feed(Uint8Array.from(Buffer.from(m, 'base64')), 0)) if (f.type === T.SET_VALUE) con.frame(T.ERROR, f.seq, { code: O.Err.BUSY, about_type: f.type, about_seq: f.seq, detail });
  };
  const rows = [4127, 16928, 16932, 16890, 16793];   // hub.rs STARTS_TX, in its order
  for (detail = 0xE8; detail <= 0xEC; detail++) await assert.rejects(s.request(T.SET_VALUE, { item: 1, value: 1 }, [T.SETTING]), /on and may transmit by itself, so nothing was changed/);
  assert.deepEqual(left.map(l => [l.item, l.key]), rows.map(r => [r, 'Turn it off']));
  detail = 0xE5;
  await assert.rejects(s.request(T.SET_VALUE, { item: 1, value: 1 }, [T.SETTING]), e => e.held === true && /sending/.test(e.message));   // held: a restore stops at it
  assert.equal(left[5].stop, true);
  detail = 0xE4;
  await assert.rejects(s.request(T.SET_VALUE, { item: 1, value: 1 }, [T.SETTING]), /Not known yet/);
  assert.equal(left[6].key, undefined);
  detail = 0xEB;   // the page's clock goes by itself every 30 s: its refusal is nobody's change, so no line
  const n = left.length;
  con.frame(T.ERROR, 9, { code: O.Err.BUSY, about_type: T.TIME_SET, about_seq: 9, detail });
  assert.equal(left.length, n);
  detail = 0;   // the radio's own "busy" is no such thing
  await assert.rejects(s.request(T.SET_VALUE, { item: 1, value: 1 }, [T.SETTING]), e => !e.held && /The radio refused/.test(e.message));
  assert.equal(left.length, 7);
  await s.close();
});

test('what a page on the cable shows: all but what sends, the update, keys, spots and the connection', () => {
  const had = global.radioPage;
  global.radioPage = { send() {} };
  try {
    const N = require('../nav.js');
    const gone = () => N.VIEWS.map(v => v.addr).filter(N.away).sort(), bar = () => N.kept(N.BAR).map(t => t.addr);
    assert.equal(gone().length, 11);
    assert.ok(bar().includes('settings/app') && !bar().includes('digital/pictures'));
    let told = 0;
    N.onDash(() => told++);
    N.dash(true); N.dash(true);
    assert.equal(told, 1);
    assert.deepEqual(gone(), ['digital/wspr', 'operate/spots', 'radio/connection', 'radio/keys', 'radio/update']);
    assert.ok(bar().includes('settings/radio') && bar().includes('digital/pictures'));
    N.dash(false);
    assert.equal(gone().length, 11);
  } finally { global.radioPage = had; }
});
