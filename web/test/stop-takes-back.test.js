'use strict';
// After the operator's Stop nothing that was asked for before it can start (link.js Session.takeBack, txstop.js Hub.stop):
// a start still waiting its turn behind a slow command is never sent, one already on the wire is followed by its stop.
// The page's own scripts with a real Session on a wire that answers only when told to. No radio, no browser.
const test = require('node:test');
const assert = require('node:assert/strict');
const fs = require('node:fs');
const path = require('node:path');
const vm = require('node:vm');
const O = require('../oproto.js');
const { Session } = require('../link.js');
const { Hub } = require('../txstop.js');
const T = O.T;
const BACK = /Cancelled before it was sent/;
const read = f => fs.readFileSync(path.join(__dirname, '..', f), 'utf8');
const settle = async () => { for (let i = 0; i < 8; i++) await new Promise(r => setImmediate(r)); };

// A session under control whose frames are kept in `out`; `refuse` answers each with an ERROR at once
function link(refuse) {
  const out = [], dec = new O.Decoder(), w = { out, refuse: !!refuse };
  const s = w.s = new Session({ open: async () => {}, close: async () => {}, write(b) {
    for (const fr of dec.feed(b, 0)) {
      const f = O.decodePayload(fr.type, fr.payload);
      out.push({ type: fr.type, seq: fr.seq, f });
      if (w.refuse || (fr.type === T.JS8_SEND && f.action === 4 && !f.value)) setImmediate(() => w.error(fr));   // the JS8 page's own replies-off follows every one stop
    }
    return Promise.resolve();
  } }, { name: 'test', now: () => 0, replyMs: 5000 });
  s.connected = true; s.radio = { caps: 0xFFFFFFFF, caps2: 0xFFFFFFFF, model: 6, variant: 0 }; s.access = O.Access.CONTROL;
  w.push = (type, fields, seq) => s.feed(O.encode(type, seq || 0, fields));
  w.error = (fr, code) => w.push(T.ERROR, { code: code || 7, about_type: fr.type, about_seq: fr.seq, detail: 0 }, fr.seq);
  // the slow command: asked, on the wire, not answered until slow() is called
  w.slow = () => { const p = s.request(T.SET_GET, { item: 0x1000 }, [T.SETTING]).catch(() => null), n = out.length; return async () => { await settle(); w.error(out[n]); await p; await settle(); }; };
  w.sent = (type, is) => out.filter(x => x.type === type && (!is || is(x.f)));
  return w;
}
// each source's start and stop as messages
const text = target => [T.TEXT_SEND, { target, flags: O.TS.NOW, text: 'CQ' }, [T.TEXT_STATE], { target, flags: O.TS.CLEAR, text: '' }];
const MSGS = {
  ft8: [T.FT8_SEND, { action: 1, parity: 0, hz: 1500, text: '' }, [T.FT8_TX], { action: 0, parity: 0, hz: 1500, text: '' }],
  js8: [T.JS8_SEND, { action: O.Js8Send ? O.Js8Send.CQ : 3, value: 1000, text: '' }, [T.JS8_TX], { action: 0, value: 0, text: '' }],
  'js8 automatic replies': [T.JS8_SEND, { action: 4, value: 0x7F, text: '' }, [T.JS8_TX], { action: 0, value: 0, text: '' }],
  cw: text(1), rtty: text(2), psk: text(3), olivia: text(4),
  sstv: [T.SSTV_SEND, { action: 1, mode: 0 }, [T.SSTV_TX], { action: 0, mode: 0 }],
};
const same = (a, b) => JSON.stringify(a) === JSON.stringify(b);

for (const [name, [type, start, reply, stop]] of Object.entries(MSGS)) {
  const count = w => w.sent(type, f => f.action === start.action && f.flags === start.flags).length;
  test('link, ' + name + ': its stop takes back every start still waiting, and a start after it goes out', async () => {
    const w = link(), done = w.slow(), ends = [];
    for (let i = 0; i < 2; i++) w.s.request(type, start, reply).then(() => ends.push('sent'), e => ends.push(e.message));
    assert.ok(w.s.send(type, stop) >= 0);
    await settle();
    assert.equal(ends.length, 2, 'both end at once, not when the slow command does');
    for (const e of ends) assert.match(e, BACK);
    w.s.request(type, start, reply).catch(() => {});   // pressed after the Stop
    await done();
    assert.equal(count(w), 1, 'only the start after the Stop');
    const at = is => w.out.findIndex(x => x.type === type && is(x.f));
    assert.ok(at(f => f.action === stop.action && f.flags === stop.flags) < at(f => f.action === start.action && f.flags === start.flags), 'the stop first');
  });
}

test('link: a stop takes back its own source only; settings and the frequency always go', async () => {
  const w = link(), done = w.slow(), { ft8, js8, psk } = MSGS;
  w.refuse = true;
  w.s.request(ft8[0], ft8[1], ft8[2]).catch(() => {});
  w.s.setState({ rx_hz: 7100000 }).catch(() => {});
  w.s.request(psk[0], psk[1], psk[2]).catch(() => {});
  w.s.request(T.SET_VALUE, { item: 0x1000, value: 1 }, [T.SETTING]).catch(() => {});
  w.s.request(js8[0], { action: 4, value: 0, text: '' }, js8[2]).catch(() => {});   // automatic replies off is no start
  w.s.send(ft8[0], ft8[3]);
  w.s.send(js8[0], js8[3]);
  await done(); await settle(); await settle();
  assert.equal(w.sent(T.FT8_SEND, f => f.action === 1).length, 0);
  assert.equal(w.sent(T.STATE_SET).length, 1);
  assert.equal(w.sent(T.TEXT_SEND).length, 1);
  assert.equal(w.sent(T.SET_VALUE).length, 1);
  assert.equal(w.sent(T.JS8_SEND, f => f.action === 4).length, 1);
});

for (const [name, end] of [
  ['control given back', w => w.s.giveControl()],
  ['control lost', w => w.push(T.ACCESS, { access: O.Access.LISTEN, reason: 0 })],
  ['the session closed', w => w.s.close()],
  ['the link lost', w => w.s.lost('lost')],
]) test('link: ' + name + ' takes back every waiting start', async () => {
  const w = link(), done = w.slow(), ends = [], list = Object.values(MSGS);
  for (const [type, start, reply] of list) w.s.request(type, start, reply).then(() => ends.push('sent'), e => ends.push(e.message));
  end(w);
  await settle();
  assert.equal(ends.length, list.length);
  for (const e of ends) assert.match(e, BACK);
  w.s.connected = true; w.push(T.ACCESS, { access: O.Access.CONTROL, reason: 0 });   // back again: nothing old goes out
  if (w.s.pending) await done();
  await settle();
  for (const [type] of list) assert.equal(w.sent(type).length, 0, O.NAMES[type]);
});

// --- the pages --------------------------------------------------------------------------------------------------
function page() {
  const stub = () => { const p = new Proxy(function () {}, { get: (t, k) => (k === Symbol.toPrimitive ? () => '' : k === 'then' ? undefined : k === Symbol.iterator ? function* () {} : p), set: () => true, apply: () => p }); return p; };
  const els = {};
  const el = id => {
    const o = { id, value: '', textContent: '', hidden: false, disabled: false, checked: false, dataset: {}, children: [], options: [], style: {}, handlers: {},
      classList: { toggle() {}, add() {}, remove() {}, contains: () => false }, addEventListener(t, f) { this.handlers[t] = f; } };
    return new Proxy(o, { get: (t, k) => (k in t ? t[k] : stub()) });
  };
  const ctx = { console, TextEncoder, TextDecoder, setTimeout, clearTimeout, setInterval: () => 0, clearInterval() {}, performance: { now: () => 0 }, localStorage: { getItem: () => null, setItem() {} },
    Option: class { constructor(text, value) { this.text = text; this.value = value; } }, createImageBitmap: async () => ({ width: 320, height: 256 }), Uint8ClampedArray };
  ctx.window = ctx;
  ctx.document = { getElementById: id => (els[id] = els[id] || el(id)), createElement: () => el(''), querySelector: () => el(''), querySelectorAll: () => [], addEventListener() {} };
  const $ = ctx.document.getElementById;
  for (const [id, v] of [['nbems-call', 'X1DEMO'], ['nbems-name', 'test'], ['nbems-form', 'plaintext'], ['sstv-mode', '0'], ['olivia-pair', '0'], ['js8-hz', '1000'], ['ft8-hz', '1500'], ['ft8-parity', '0']]) $(id).value = v;
  $('sstv-file').files = [{}];
  $('sstv-tx').getContext = () => ({ fillRect() {}, drawImage() {}, getImageData: (x, y, w, h) => ({ data: new Uint8ClampedArray(w * h * 4) }) });
  vm.createContext(ctx);
  for (const f of ['oproto.js', 'ft8.js', 'js8.js', 'sstv.js', 'decoders.js', 'olivia.js', 'nbems.js', 'txstop.js', 'ft8-ui.js', 'js8-ui.js', 'sstv-ui.js', 'decoders-ui.js', 'olivia-ui.js', 'nbems-ui.js'])
    vm.runInContext(read(f), ctx, { filename: f });
  $('nbems-call').value = 'X1DEMO'; $('nbems-fields').handlers.input();   // its handler builds the text to send
  return { ctx, $, hub: ctx.pmrTxStop };
}
const press = { preventDefault() {} };
const room = target => ({ target, queued: 0, room: 126, wpm: 0 });
const tx = (run, extra) => Object.assign({ run, step: 0, frame: 0, frames: 0, stop: 0, parity: 0, hz: 1000, wd_s: 0, text: '', flags: 0 }, extra);
// what each page's press sends, its stop, the line it says it on, the radio's answer on and off
const PAGES = {
  ft8: { type: T.FT8_SEND, start: f => f.action !== 0, stop: f => f.action === 0, why: 'ft8-tx', name: 'FT8',
    press: p => { p.$('ft8-tx-6').value = 'CQ X1DEMO FN74'; p.$('ft8-now-6').onclick(); }, on: [T.FT8_TX, tx(1)], off: [T.FT8_TX, tx(0)] },
  js8: { type: T.JS8_SEND, start: f => f.action > 0 && f.action < 4, stop: f => f.action === 0, name: 'JS8',
    press: p => p.$('js8-cq').onclick(), on: [T.JS8_TX, tx(1)], off: [T.JS8_TX, tx(0)] },
  sstv: { type: T.SSTV_SEND, start: f => f.action === 1, stop: f => f.action === 0, name: 'SSTV',
    ready: async p => { p.$('sstv-file').onchange(); await settle(); }, press: p => p.$('sstv-arm').onclick(),
    on: [T.SSTV_TX, { state: 1, mode: 0, row: 0, late: 0, want: 0 }], off: [T.SSTV_TX, { state: 0, mode: 0, row: 0, late: 0, want: 0 }] },
  text: { type: T.TEXT_SEND, start: f => f.text !== '', stop: f => f.flags === O.TS.CLEAR, why: 'kbd-why', name: 'RTTY or PSK', target: 3,
    press: p => { p.$('kbd-text').value = 'CQ'; p.$('kbd-form').handlers.submit(press); },
    on: [T.TEXT_STATE, { target: 3, queued: 2, room: 124, wpm: 0 }], off: [T.TEXT_STATE, room(3)] },
  olivia: { type: T.TEXT_SEND, start: f => f.text !== '', stop: f => f.flags === O.TS.CLEAR, why: 'olivia-why', name: 'Olivia', target: 4,
    press: p => { p.$('olivia-text').value = 'CQ'; p.$('olivia-form').handlers.submit(press); },
    on: [T.TEXT_STATE, { target: 4, queued: 2, room: 124, wpm: 0 }], off: [T.TEXT_STATE, room(4)] },
  nbems: { type: T.TEXT_SEND, start: f => f.text !== '', stop: f => f.flags === O.TS.CLEAR, name: 'NBEMS', target: 3,
    press: p => p.$('nbems-send').onclick(), says: /^Stopped: the rest was not sent/, why: 'nbems-why' },
};
async function connect(c) {
  const w = link(true), p = page();
  p.hub.link = () => w.s; w.s.on('starts', e => p.hub.changed(e));   // as app.js wires it
  await p.ctx.pmrViews.connected(w.s); await settle();
  if (c.target) w.push(T.TEXT_STATE, room(c.target));
  if (c.ready) await c.ready(p);
  await settle(); await settle();
  w.refuse = false; w.out.length = 0; p.hub.take();
  return Object.assign(p, w, { w });
}
for (const [name, c] of Object.entries(PAGES)) {
  const starts = p => p.w.sent(c.type, c.start).length;
  test('page, ' + name + ': a slow command, start, Stop: the start never goes', async () => {
    const p = await connect(c), done = p.w.slow();
    c.press(p); await settle();
    assert.equal(starts(p), 0, 'it waits behind the slow command');
    assert.equal(p.hub.label(), 'Sending ' + (name === 'ft8' ? 'FT8 or FT4' : c.name) + '. Stop', 'the button is a stop from the press on');
    p.hub.stop(); await settle();
    if (c.why && c.why !== 'ft8-tx') assert.match(p.$(c.why).textContent, c.says || BACK);
    await done();
    assert.equal(starts(p), 0);
    assert.equal(p.hub.label(), 'Hold to transmit');
  });
  test('page, ' + name + ': two starts, Stop: neither goes; start, Stop, start: only the last', async () => {
    let p = await connect(c), done = p.w.slow();
    c.press(p); c.press(p); await settle();
    p.hub.stop(); await done();
    assert.equal(starts(p), 0, 'two starts, Stop');
    p = await connect(c); done = p.w.slow();
    c.press(p); await settle(); p.hub.stop(); c.press(p);
    await done();
    assert.equal(starts(p), 1, 'start, Stop, start');
    assert.equal(p.hub.sending(), true);
  });
  if (c.on) test('page, ' + name + ': a start on the wire, not answered yet, is followed by its stop', async () => {
    const p = await connect(c);
    c.press(p); await settle();
    assert.equal(starts(p), 1);
    p.hub.stop();
    const kinds = p.w.out.filter(x => x.type === c.type).map(x => (c.start(x.f) ? 'start' : c.stop(x.f) ? 'stop' : '')).filter(Boolean);
    assert.deepEqual(kinds, ['start', 'stop']);
    assert.equal(p.hub.take(), 'Stop sent to ' + (name === 'text' ? 'RTTY or PSK' : c.name) + ', waiting for the radio.');
    p.w.push(c.on[0], c.on[1], p.w.sent(c.type, c.start)[0].seq); await settle();   // the radio had taken the start
    p.w.push(c.off[0], c.off[1]); await settle();
    assert.equal(p.hub.sending(), false);
    assert.equal(p.hub.take(), 'Stopped ' + c.name + '.');
  });
}

test('page, JS8 automatic replies: on asked for before the Stop never goes; the off does', async () => {
  const p = await connect(PAGES.js8), done = p.w.slow();
  for (let i = 0; i < 2; i++) { p.$('js8-auto').checked = true; p.$('js8-auto').onchange(); }
  assert.equal(p.hub.label(), 'Hold to transmit', 'replies on is not a send');
  p.hub.stop(); await done();
  assert.deepEqual(p.w.sent(T.JS8_SEND, f => f.action === 4).map(x => x.f.value), [0]);
  assert.equal(p.$('js8-auto').checked, false);
});

test('page, NBEMS: a form sent again after a Stop is whole, whatever the first one\'s answer does', async () => {
  const c = PAGES.nbems, p = await connect(c);
  c.press(p); await settle();
  const first = p.w.sent(c.type, c.start)[0];
  p.hub.stop(); c.press(p); await settle();
  p.w.push(T.TEXT_STATE, { target: 3, queued: 126, room: 0, wpm: 0 }, first.seq); await settle();   // the first piece's late answer
  p.w.push(T.ACCESS, { access: O.Access.CONTROL, reason: 0 });   // the page draws its count again
  assert.match(p.$('nbems-why').textContent, /^Sending: 0 of 159 /);
  for (let n = 1; p.w.sent(c.type, c.start)[n]; n++) { p.w.push(T.TEXT_STATE, room(3), p.w.sent(c.type, c.start)[n].seq); await settle(); }
  const all = p.$('nbems-preview').textContent;
  assert.ok(all.length > 126, 'more than one piece');
  assert.equal(p.w.sent(c.type, c.start).slice(1).map(x => x.f.text).join(''), all);
});

test('page, SSTV: a refusal of the picture stopped first does not drop the one armed after it', async () => {
  const c = PAGES.sstv, p = await connect(c);
  c.press(p); await settle(); p.hub.stop(); c.press(p);
  p.w.error(p.w.sent(c.type, c.start)[0]); await settle();
  p.w.push(T.SSTV_TX, c.on[1], p.w.sent(c.type, c.start)[1].seq); await settle();
  assert.ok(p.w.sent(T.SSTV_PUT).length > 0, 'its rows go out');
});

test('page, NBEMS: one Stop is one clear, though its text goes by the RTTY and PSK target', async () => {
  const c = PAGES.nbems, p = await connect(c);
  c.press(p); await settle();
  const r = p.hub.stop();
  assert.equal(p.w.sent(c.type, c.stop).length, 1);
  assert.equal([...r.sent, ...r.stopped, ...r.failed].join(), 'nbems');
});

test('page, NBEMS: a piece taken back as control is given back reads as stopped', async () => {
  const c = PAGES.nbems, p = await connect(c), done = p.w.slow();
  c.press(p); await settle(); p.w.s.giveControl(); await settle();
  assert.match(p.$('nbems-why').textContent, c.says);
  await done();
  assert.equal(p.w.sent(c.type, c.start).length, 0);
});

test('page, JS8: an idle report from before the start does not confirm its stop', async () => {
  const c = PAGES.js8, p = await connect(c);
  c.press(p); await settle(); p.hub.stop(); p.hub.take();
  p.w.push(c.off[0], c.off[1]); await settle();   // sent before the radio read the start
  assert.equal(p.hub.take(), '');
  p.w.push(c.on[0], c.on[1], p.w.sent(c.type, c.start)[0].seq); await settle();
  assert.equal(p.hub.sending(), true);
  p.w.push(c.off[0], c.off[1]); await settle();
  assert.equal(p.hub.take(), 'Stopped JS8.');
});

test('page, NBEMS: control lost ends the form; control again does not go on with it', async () => {
  const c = PAGES.nbems, p = await connect(c);
  c.press(p); await settle();
  p.w.push(T.TEXT_STATE, { target: 3, queued: 126, room: 0, wpm: 0 }, p.w.sent(c.type, c.start)[0].seq); await settle();
  p.w.push(T.ACCESS, { access: O.Access.LISTEN, reason: 0 });
  p.w.push(T.ACCESS, { access: O.Access.CONTROL, reason: 0 });
  p.w.push(T.TEXT_STATE, room(3)); await settle();
  assert.equal(p.w.sent(c.type, c.start).length, 1);
});

for (const name of ['ft8', 'text']) test('page, ' + name + ': a start refused after its Stop leaves nothing to confirm', async () => {
  const c = PAGES[name], p = await connect(c);
  c.press(p); await settle(); p.hub.stop(); p.hub.take();
  p.w.error(p.w.sent(c.type, c.start)[0]); await settle();
  assert.equal(p.hub.take(), 'Stopped ' + c.name + '.');
  assert.equal(p.hub.sending(), false);
  assert.equal(p.hub.expire(Infinity).length, 0);
});

test('page, satellites: Track waiting for the position is given up at a Stop; two Tracks send one', async () => {
  const at = [], p = page(), w = link();
  Object.assign(p.$('sat-here'), { checked: true }); p.$('sat-down').value = '145.9'; p.$('sat-pick').value = '0';
  p.ctx.navigator = { geolocation: { getCurrentPosition: ok => at.push(() => ok({ coords: { latitude: 1, longitude: 1, altitude: 0 } })) } };
  for (const f of ['sat.js', 'sat-ui.js']) vm.runInContext(read(f), p.ctx, { filename: f });
  w.refuse = true; p.ctx.pmrViews.connected(w.s); await settle(); await settle(); w.out.length = 0;
  const click = id => p.$(id).handlers.click();
  click('sat-start'); click('sat-start'); click('sat-stop');
  at.splice(0).forEach(f => f()); await settle(); await settle();
  assert.deepEqual(w.sent(T.SAT_CTL).map(x => x.f.action), [0]);
  click('sat-start'); click('sat-start'); at.splice(0).forEach(f => f()); await settle(); await settle();
  assert.deepEqual(w.sent(T.SAT_CTL).map(x => x.f.action), [0, 1]);
});

test('PTT: a key-up and its release go at once, in order, whatever waits', async () => {
  const w = link(), done = w.slow();
  w.s.pttOn(); w.s.pttOff(); await done();
  assert.deepEqual(w.sent(T.PTT).map(x => x.f.on), [1, 0]);
});

test('the settings that make the radio transmit by itself: on is taken back, off and the rest are not', async () => {
  const { Settings } = require('../settings.js');
  for (const [item, value, go] of [[0x101F, 0, 0], [0x101F, 1, 1], [0x4220, 0, 0], [0x4220, 5, 1], [0x1000, 0, 1]]) {
    for (const how of ['step', 'set']) {
      const w = link(), done = w.slow(), hub = new Hub({ timer: null }), st = new Settings();
      hub.link = () => w.s;
      st.byId.set(item, { item, kind: 3, value: { value, min: 0, max: 1 } });
      st[how](w.s, item, value ? (how === 'set' ? 0 : -1) : 1).catch(() => {});
      hub.stop(); await done();
      assert.equal(w.sent(how === 'set' ? T.SET_VALUE : T.SET_STEP).length, go, item + ' at ' + value + ' by ' + how);
    }
  }
});

test('app.js: the one stop reaches the session, and a press while a start waits is a stop', () => {
  const app = read('app.js');
  assert.match(app, /txHub\.link = \(\) => session;/);
  assert.match(app, /\.on\('starts', e => txHub\.changed\(e\)\)/);
  const h = new Hub({ timer: null }), w = link(), done = w.slow(), [type, start, reply] = MSGS.js8;
  h.link = () => w.s;
  w.s.request(type, start, reply).catch(() => {});
  assert.deepEqual(h.current(), { id: 'js8', name: 'JS8', stoppable: true });   // stopFirst() asks this
  assert.deepEqual(h.stop().back, ['js8']);
  assert.equal(h.take(), 'Cancelled before it was sent: JS8.');
  assert.equal(h.current(), null);
  return done();
});
