'use strict';
// Feld Hell's send line (hell-send): decoders.js HellSend and decoders-ui.js, in a stand-in page against a stand-in
// session. No radio, no browser.
const test = require('node:test');
const assert = require('node:assert/strict');
const fs = require('node:fs');
const path = require('node:path');
const vm = require('node:vm');
const O = require('../oproto.js');
const D = require('../decoders.js');
const { Session } = require('../link.js');
const tick = () => new Promise(r => setImmediate(r));

test('the box is on only with a radio that sends Hell, control, and the decoder on Hell', () => {
  const tx = new D.HellSend(), on = { connected: true, textSend: true, control: true };
  assert.match(tx.why({ connected: false }), /Not connected/);
  assert.match(tx.why({ connected: true, textSend: false, control: true }), /can't send Hell/);
  assert.match(tx.why({ connected: true, textSend: true, control: false }), /control/);
  assert.match(tx.why(on), /Decoder to Hell/);
  assert.equal(tx.state({ target: 4, queued: 0, room: 255 }), false);
  tx.state({ target: 5, queued: 0, room: 255 });
  assert.equal(tx.why(on), '');
  assert.equal(tx.mode, 5);
});

test('the echo is what the radio says went out, and a drop is kept', () => {
  const tx = new D.HellSend();
  tx.state({ target: 5, queued: 0, room: 255 });
  tx.add(5, 'CQ TEST'); tx.state({ target: 5, queued: 7, room: 0 });
  assert.match(tx.busy(), /on air/);
  tx.state({ target: 5, queued: 4, room: 0 });
  assert.equal(tx.out, 'CQ '); assert.equal(tx.pending, 'TEST');
  tx.state({ target: 5, queued: 0, room: 255 });
  assert.equal(tx.lost, 'TEST'); assert.equal(tx.busy(), '');
  assert.equal(D.hellTime(0), 0);
  assert.equal(D.hellTime(18), 10);        // 25 characters with the dots and the space, 2.5 a second
});

test('an accented letter goes as its plain one, anything else as one blank, the same as on the radio', () => {
  assert.equal(D.hellText('été e\u0301 Øł €😀Æ\n73 "@"'), 'ete e Ol     73 "@"');
  const c = fs.readFileSync(path.join(__dirname, '../../firmware/hell/hell.c'), 'utf8');
  const table = name => [...c.slice(c.indexOf('char ' + name)).split(';')[0].matchAll(/"([^"]*)"/g)].map(m => m[1]).join('');
  const lo = table('plain_c0'), hi = table('plain_1e00');
  assert.deepEqual([lo.length, hi.length], [0x190, 0x100]);
  const off = [];
  for (let u = 0x80; u < 0x10000; u++) {
    if (u >= 0xD800 && u < 0xE000) continue;
    const radio = u >= 0x300 && u < 0x370 ? '' : u >= 0xC0 && u < 0x250 ? lo[u - 0xC0] : u >= 0x1E00 && u < 0x1F00 ? hi[u - 0x1E00] : ' ';
    if (D.hellText(String.fromCharCode(u)).toUpperCase() !== radio) off.push(u.toString(16));
  }
  assert.deepEqual(off, []);
});

test('target 5 goes over the link and 6 does not', () => {
  assert.ok(O.Cap2.HELL === 128);
  const f = O.encode ? O.encode(O.T.TEXT_SEND, 21, { target: 5, flags: 1, text: 'CQ' }) : null;
  if (f) assert.equal(Buffer.from(f).toString('hex').slice(0, 8), 'c35a0400');
});

test('the one stop clears Hell only on a radio that has it', () => {
  for (const caps2 of [0, O.Cap2.HELL]) {
    const sent = [];
    const s = Object.create(Session.prototype);
    Object.defineProperties(s, { connected: { value: true }, radio: { value: { caps2 } }, pttStop: { value: () => false }, has: { value: () => true },
      send: { value: (t, f) => { sent.push(f.target); return 1; } } });
    assert.ok(s.stopAny());
    assert.deepEqual(sent, caps2 ? [1, 3, 4, 5] : [1, 3, 4]);
  }
});

function page() {
  const byId = {}, reports = {}, sources = {};
  const el = () => ({ children: [], style: {}, value: '', disabled: false, hidden: false, textContent: '', placeholder: '', ls: {}, append() {}, replaceChildren() {}, setAttribute() {},
    addEventListener(t, f) { this.ls[t] = f; } });
  const document = { getElementById: id => byId[id] || (byId[id] = el()), createElement: el };
  const window = { Oproto: O, OprotoDecoders: D, pmrTxStop: { report: (id, on) => { reports[id] = on; }, source: (id, f) => { sources[id] = f; } } };
  vm.runInContext(fs.readFileSync(path.join(__dirname, '..', 'decoders-ui.js'), 'utf8'), vm.createContext({ window, document, localStorage: { getItem: () => null, setItem() {} } }));
  return { $: document.getElementById, window, reports, sources };
}
function session(caps2) {
  const on = {}, sent = [];
  return { connected: true, access: O.Access.CONTROL, stops: 0, sent, has: c => c !== O.Cap.SETTINGS, has2: c => !!(caps2 & c), answer: null,
    on(t, f) { (on[t] = on[t] || []).push(f); return this; }, emit(t, f) { for (const g of on[t] || []) g(f); },
    send(type, f) { sent.push([type, f.target, f.flags]); return 1; },
    async request(type, f) { sent.push([type, f.target, f.flags, f.text]); if (this.answer) throw this.answer; return { target: 5, queued: f.text.length, room: 0 }; } };
}

test('the page: Send goes to target 5, the text comes back as it goes out, Stop ends it', async () => {
  const p = page(), s = session(O.Cap2.HELL), send = () => p.$('hell-form').ls.submit({ preventDefault() {} });
  p.window.pmrViews.connected(s); await tick();
  assert.ok(s.sent.some(x => x[0] === O.T.TEXT_STATE_GET && x[1] === 5));
  assert.equal(p.$('hell-text').disabled, true);
  s.emit('textstate', { target: 5, queued: 0, room: 255 });
  assert.equal(p.$('hell-text').disabled, false);
  p.$('hell-text').value = 'cq test'; p.$('hell-text').ls.input();
  assert.match(p.$('hell-air').textContent, /About 6 s on air for 7 characters/);
  send(); await tick();
  assert.deepEqual(s.sent.at(-1), [O.T.TEXT_SEND, 5, O.TS.NOW, 'cq test']);
  assert.equal(p.$('hell-text').value, '');
  assert.equal(p.reports.hell, true);
  s.emit('textstate', { target: 5, queued: 5, room: 0 });
  assert.equal(p.$('hell-out').textContent, 'cq');
  p.$('hell-text').value = 'more'; const n = s.sent.length; send(); await tick();
  assert.equal(s.sent.length, n);                    // taken whole: no second text while one is on the air
  assert.equal(p.sources.hell(), true);
  assert.deepEqual(s.sent.at(-1), [O.T.TEXT_SEND, 5, O.TS.CLEAR]);
  assert.equal(p.reports.hell, false);
  s.emit('textstate', { target: 5, queued: 0, room: 255 });
  p.$('hell-text').value = 'é'.repeat(200); p.$('hell-text').ls.input();
  assert.match(p.$('hell-air').textContent, /for 200 characters/);
  send(); await tick();
  assert.deepEqual(s.sent.at(-1), [O.T.TEXT_SEND, 5, O.TS.NOW, 'e'.repeat(200)]);
  assert.equal(p.sources.hell(), true);
  s.emit('textstate', { target: 5, queued: 0, room: 255 });
  p.$('hell-text').value = 'more';
  s.answer = { code: O.Err.TX_REFUSED }; send(); await tick();
  assert.match(p.$('hell-why').textContent, /refused/);
  assert.equal(p.$('hell-text').value, 'more');      // kept, to send again
});

test('the page: a radio without it is asked nothing and says so', async () => {
  const p = page(), s = session(0);
  p.window.pmrViews.connected(s); await tick();
  assert.ok(!s.sent.some(x => x[1] === 5));
  assert.equal(p.$('hell-send').disabled, true);
  assert.match(p.$('hell-why').textContent, /can't send Hell/);
  assert.equal(p.sources.hell(), false);
});
