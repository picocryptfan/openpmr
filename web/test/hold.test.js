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
  doc.elementFromPoint = () => doc.over || ptt; ptt.contains = x => x === ptt;   // what the pointer is over
  const say = { textContent: '' }, barred = [], c = { sending: null, stops: 0 };
  s.on('barred', w => barred.push(w)); s.on('ptt', p => { if (!p.on) c.sending = null; });
  const hub = { current: () => c.sending, report(id, on) { c.sending = on ? { id } : null; } };
  doc.querySelector = () => doc.question || null;   // an open question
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
test('the key still has the pointer then, so a press anywhere in the page comes to it: it counts on the key alone', () => {
  const m = made();
  m.ptt.fire('pointerdown'); m.doc.hidden = true; m.doc.fire('visibilitychange'); m.doc.hidden = false;
  m.doc.over = {}; m.ptt.fire('pointermove', { button: 0, buttons: 1 });
  assert.equal(m.held(), false, 'pressed on something else'); assert.deepEqual(m.keys(), [1, 0]);
  m.ptt.fire('pointermove', { button: 0, buttons: 0 });
  m.doc.over = null; m.ptt.fire('pointermove', { button: 0, buttons: 1 }); assert.equal(m.held(), true, 'on the key');
});

test("Dashboard's space bar, by its plain call: it talks while it is held, by the path of a finger, whatever key was pressed before", () => {
  const m = made(); m.talks();
  m.doc.fire('keydown', { key: 'a' });   // a real key: what it starts is refused, this isn't
  assert.equal(m.door.ontalk(true), true);
  assert.deepEqual([m.held(), m.keys()], [true, [1]]);
  m.doc.fire('keydown', { key: 'a' });
  m.s.keep.tick(m.s.keep.lastMs + 300); assert.deepEqual(m.keys(), [1, 1], 'its repeats go on');
  assert.equal(m.s.send(T.TUNER_CTL, { action: 1 }), -1, 'and a real key still starts nothing');
  m.door.ontalk(false); assert.deepEqual([m.held(), m.keys()], [false, [1, 1, 0]]);
  assert.equal(m.s.pttOn(), false, 'a real key after it is refused as before');
  assert.match(m.barred.at(-1), /keyboard starts no sending/);
});
test('it starts nothing while a field, a list or anything editable has the focus, and says so with false', () => {
  for (const e of [{ tagName: 'INPUT', type: 'text' }, { tagName: 'INPUT', type: 'number' }, { tagName: 'TEXTAREA' }, { tagName: 'SELECT' }, { tagName: 'DIV', isContentEditable: true }, { tagName: 'OL', role: 'listbox' }]) {
    const m = made(); m.talks();
    m.doc.activeElement = { getAttribute: () => e.role || null, ...e };
    assert.equal(m.door.ontalk(true), false, e.tagName); assert.deepEqual(m.keys(), []);
    m.doc.activeElement = null; assert.equal(m.door.ontalk(true), false, 'nor later under the same hold');
    m.door.ontalk(false); assert.equal(m.door.ontalk(true), true, 'the next one does');
  }
  for (const e of [{ tagName: 'BUTTON' }, { tagName: 'BODY' }, { tagName: 'INPUT', type: 'checkbox' }]) { const m = made(); m.talks(); m.doc.activeElement = { getAttribute: () => null, ...e }; assert.equal(m.door.ontalk(true), true, e.tagName); }
});
test('its end, the focus gone, the page hidden and a lost link end it, and nothing under the same hold starts it again', () => {
  const ways = { 'its end': m => m.door.ontalk(false), blur: m => m.win.fire('blur'), hidden: m => { m.doc.hidden = true; m.doc.fire('visibilitychange'); }, 'the radio gone': m => m.s.lost('gone') };
  for (const [name, end] of Object.entries(ways)) {
    const m = made(); m.talks();
    assert.equal(m.door.ontalk(true), true); const ontalk = m.door.ontalk; end(m);
    assert.equal(m.held(), false, name);
    if (name !== 'the radio gone') assert.equal(m.keys().at(-1), 0, name);
    if (name === 'its end') continue;
    const n = m.keys().length; m.doc.hidden = false;
    assert.equal(ontalk(true), false, name); assert.equal(m.keys().length, n, name);
  }
});
test('a second start without an end starts nothing; a stop under it is not undone; what sends is stopped first', () => {
  const m = made(); m.talks();
  assert.equal(m.door.ontalk(true), true); assert.equal(m.door.ontalk(true), false); assert.deepEqual(m.keys(), [1]);
  m.ptt.fire('pointerup'); assert.equal(m.held(), false);   // a stop, as the page's own
  assert.equal(m.door.ontalk(true), false); assert.deepEqual(m.keys(), [1, 0]);
  m.door.ontalk(false); assert.equal(m.door.ontalk(true), true); m.door.ontalk(false);
  m.c.sending = { id: 'cw' };
  const n = m.keys().length; assert.equal(m.door.ontalk(true), true);
  assert.deepEqual([m.c.stops, m.held(), m.keys().length], [1, false, n], 'as a finger on the red key: a stop, and no key-up');
});
test('TX lock and control refuse it in the same words; it is there only inside Dashboard and while the page may send', () => {
  const m = made(); m.talks();
  m.s.feed(O.encode(T.SETTING, 0, { item: 16553, flags: 0, value: 1, min: 0, max: 1, text: '' }));
  assert.equal(m.door.ontalk(true), false); assert.match(m.barred.at(-1), /TX lock is on/); assert.deepEqual(m.keys(), []);
  m.s.access = O.Access.LISTEN; m.talks(); assert.equal(m.door.ontalk, null);
  const own = made(false); own.talks(); assert.equal('ontalk' in own.door, false);
  assert.match(app, /function showAccess\([^\n]*\n(?:.*\n){1,30}?.*talks\(\)/); assert.match(app, /lockIs\(null\);[^\n]*\n\s*talks\(\);/);
});
test('it starts nothing in a page that is hidden or has a question open, where no finger reaches the key', () => {
  for (const way of [{ hidden: true }, { question: {} }]) {
    const m = made(); m.talks(); Object.assign(m.doc, way);
    assert.equal(m.door.ontalk(true), false); assert.deepEqual(m.keys(), []);
  }
});
