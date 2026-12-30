'use strict';
// Hold to transmit: how a hold starts and ends in the page, with app.js's own code for it, cut out, and a real Session behind it.
const test = require('node:test');
const assert = require('node:assert/strict');
const fs = require('node:fs'), path = require('node:path');
const O = require('../oproto.js'), Tx = require('../txstop.js');
const { Session } = require('../link.js');
const { T } = O, app = fs.readFileSync(path.join(__dirname, '..', 'app.js'), 'utf8');

function made(whole = true) {
  const part = (a, b) => { const i = app.indexOf(a), j = app.indexOf(b, i); assert.ok(i > 0 && j > i, a); return app.slice(i, j); };
  const out = [], t = { whole, open: async () => {}, close: async () => {}, write(b) { for (const f of new O.Decoder().feed(b, 0)) out.push([f.type, O.decodePayload(f.type, f.payload)]); } };
  const s = new Session(t, { name: 'test' }); s.connected = true; s.radio = {}; s.access = O.Access.CONTROL; s.has = s.has2 = () => true;
  const target = () => ({ on: {}, addEventListener(e, f) { (this.on[e] = this.on[e] || []).push(f); }, fire(e, o = {}) { for (const f of this.on[e] || []) f(Object.assign({ preventDefault() {}, button: 0, buttons: 1, pointerId: 1 }, o)); } });
  const doc = Object.assign(target(), { hidden: false, activeElement: null }), win = target(), ptt = Object.assign(target(), { setPointerCapture() {} }), door = {};
  const say = { textContent: '' }, barred = [], c = { sending: null, stops: 0 };
  s.on('barred', w => barred.push(w)); s.on('ptt', p => { if (!p.on) c.sending = null; });
  const hub = { current: () => c.sending, report(id, on) { c.sending = on ? { id } : null; } };
  const f = new Function('O', 'session', 'document', 'window', 'ui', 'txHub', 'PmrTxStop', 'inDash', 'door', 'c', `
    let stopLine = '', stopNote = '', byKeys = false, pttClient = false; const startTicker = () => {}, cwShowQueue = () => {}, showPtt = () => {}, PageTransport = { door: () => door };
    const control = () => session && session.connected && session.access === O.Access.CONTROL, wholeDash = () => inDash && session.t.whole;
    ${part('  function ownPtt() {', '\n')}
    function oneStop() { c.stops++; c.sending = null; releasePtt(); }
    ${part('  function stopFirst() {', '  let pttHeld = null;')}
    ${part('  let pttHeld = null;', '  function showPtt(p) {')}
    const pttKeys = { add() {} };
    ${part('  function bindPtt(b) {', '  // --- keys ---')}
    ${part("  document.addEventListener('keydown', () => { byKeys", '  const wholeDash')}
    session.byKeys = ${/session\.byKeys = (.*);/.exec(app)[1]};
    return { talks: typeof talks === 'function' ? talks : null };`);
  const p = f(O, s, doc, win, { ptt, 'ptt-why': say }, hub, Tx, whole, door, c);
  const keys = () => out.filter(x => x[0] === T.PTT).map(x => x[1].on);
  return { ...p, s, out, doc, win, ptt, door, c, say, barred, keys, held: () => s.keep.held };
}

test('a press comes as a move of the pointer when the web view never saw the last one end: it counts, and so does its end', () => {
  const m = made();
  m.ptt.fire('pointerdown'); assert.equal(m.held(), true);
  m.doc.hidden = true; m.doc.fire('visibilitychange');   // another page of Dashboard's, and the button let go there
  assert.equal(m.held(), false);
  m.doc.hidden = false; m.ptt.fire('pointermove', { button: -1, buttons: 1 });
  assert.equal(m.held(), false, 'the mouse only moving over the key');
  m.ptt.fire('pointermove', { button: 0, buttons: 1 }); assert.equal(m.held(), true, 'the main button pressed on it');
  m.ptt.fire('pointermove', { button: -1, buttons: 1 }); assert.equal(m.held(), true);
  m.ptt.fire('pointermove', { button: 0, buttons: 2 }); assert.equal(m.held(), false, 'let go while the other button is down');
  m.ptt.fire('pointermove', { button: 2, buttons: 2 }); m.ptt.fire('pointerdown', { button: 2, buttons: 2 });
  assert.equal(m.held(), false, 'the other button starts nothing');
  assert.deepEqual(m.keys(), [1, 0, 1, 0]);
});
