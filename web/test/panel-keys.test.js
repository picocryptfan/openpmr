'use strict';
// app-panel-keys: the front panel's R/X, NR, DSP and point keys through the app's own controls, Power's line, the line on
// the keys that open something on the radio's own screen, and the settings rows that open a view or do nothing yet.
// settings-ui.js runs in a stand-in page (as in face.test.js); no radio, no browser.
const test = require('node:test');
const assert = require('node:assert/strict');
const fs = require('node:fs');
const path = require('node:path');
const vm = require('node:vm');
const O = require('../oproto.js');
const S = require('../settings.js');
const F = require('../face.js');
const N = require('../noise.js');
const V = require('../vfo.js');
const Scr = require('../screen.js');
const TABLE = require('../settings-table.js');

const read = f => fs.readFileSync(path.join(__dirname, '..', f), 'utf8');
const tick = () => new Promise(r => setImmediate(r));
const RADIO = { model: 6, variant: 0 };

// ---- R/X: the radio steps off, RIT, XIT, off (uikeys.c uk_rx_next) and keeps both offsets
test('R/X steps RIT, XIT, off at the offsets the radio last showed, as its own key does', () => {
  const k = new V.RxKey();
  assert.equal(k.next({ flags: 0, rit_hz: 0, xit_hz: 0 }), null, 'no offset known: nothing to turn on');
  k.see({ rit_hz: 100, xit_hz: 0 }); k.see({ rit_hz: 0, xit_hz: -40 });
  k.mine = true; k.see({ rit_hz: 0, xit_hz: 0 }); k.mine = false;   // turned off by this page
  assert.deepEqual(k.next({ rit_hz: 0, xit_hz: 0 }), { what: 'rit', value: 100 });
  assert.deepEqual(k.next({ rit_hz: 100, xit_hz: 0 }), { what: 'xit', value: -40 });
  assert.deepEqual(k.next({ rit_hz: 0, xit_hz: -40 }), { what: 'xit', value: 0 });
});

// Aram's review of #414: XIT moves TX, so the app never brings back one the operator zeroed at the radio
test('an XIT the radio shows at 0 with no change of this page is forgotten; RIT, which moves no TX, is kept', () => {
  const k = new V.RxKey();
  k.see({ rit_hz: 100 }); k.see({ xit_hz: 1200 }); k.see({});
  assert.deepEqual(k.next({}), { what: 'rit', value: 100 });
  assert.deepEqual(k.next({ rit_hz: 100 }), { what: 'rit', value: 0 }, 'not on to the old XIT');
  k.see({ xit_hz: 60 }); k.see({ rit_hz: 100 });       // RIT picked at the radio
  assert.deepEqual(k.next({ rit_hz: 100 }), { what: 'rit', value: 0 });
});

test('R/X passes over an offset that is not known, and one typed as 0 is forgotten', () => {
  const k = new V.RxKey();
  k.see({ rit_hz: 60 });
  assert.deepEqual(k.next({ rit_hz: 60 }), { what: 'rit', value: 0 }, 'RIT alone: on, then off');
  assert.deepEqual(k.next({}), { what: 'rit', value: 60 });
  k.see({ xit_hz: 80 }); k.typed('rit', '0');
  assert.deepEqual(k.next({}), { what: 'xit', value: 80 }, 'XIT alone');
  k.typed('xit', '300'); assert.deepEqual(k.next({}), { what: 'xit', value: 80 }, 'a value typed counts once STATE holds it');
  k.clear(); assert.equal(k.next({}), null);
  assert.equal(V.rxText({ rit_hz: 100 }), 'RIT +100 Hz'); assert.equal(V.rxText({ xit_hz: -40 }), 'XIT -40 Hz'); assert.equal(V.rxText({}), 'RIT and XIT off');
});

test('the key shows RIT or XIT and NR on or off, from the values the status line has', () => {
  const p = S.panelFor(RADIO);
  assert.equal(F.caption(p, 'RX', Scr.status({ flags: 0, rit: 100 }), 0), 'RIT +100');
  assert.equal(F.caption(p, 'RX', Scr.status({ flags: 0, xit: -40 }), 0), 'XIT -40');
  assert.equal(F.caption(p, 'RX', Scr.status({ flags: 0 }), 0), '');
  assert.equal(F.caption(p, 'NR', Scr.status({ noise: { nr: true } }), 0), 'on');
  assert.equal(F.caption(p, 'NR', Scr.status({ noise: { nr: false } }), 0), 'off');
  assert.equal(F.caption(p, 'NR', Scr.status({}), 0), '', 'no noise state: nothing claimed');
});

// app.js's own rxPress, cut out by name, over a radio that keeps STATE as VFO_CTL's answer
test('the page\'s R/X press asks VFO_CTL for each step and says what STATE then holds; with no offset it opens the boxes', async () => {
  const src = read('app.js'), i = src.indexOf('\n  async function rxPress()');
  assert.ok(i > 0);
  const make = new Function('window', 'rxKey', 'vfo', 'rxBoxes', 'ui', 'get', src.slice(i, src.indexOf('\n  }\n', i) + 5).replace(/\bstate\b/g, 'get()') + 'return rxPress;');
  let st = { rit_hz: 0, xit_hz: 0 }, refuse = false, opened = 0;
  const k = new V.RxKey(), asked = [];
  const press = make({ OprotoVfo: V }, k, async (what, value) => { asked.push([what, value]); if (refuse) return false; st = { rit_hz: 0, xit_hz: 0, [what + '_hz']: value }; k.mine = true; k.see(st); k.mine = false; return true; },
    () => { opened++; }, { status: { textContent: 'busy' } }, () => st);
  assert.match(await press(), /^No RIT or XIT offset yet/); assert.equal(opened, 1); assert.deepEqual(asked, []);
  k.see({ rit_hz: 100 }); k.see({ xit_hz: -40 });
  assert.deepEqual([await press(), await press(), await press()], ['RIT +100 Hz.', 'XIT -40 Hz.', 'RIT and XIT off.']);
  assert.deepEqual(asked, [['rit', 100], ['xit', -40], ['xit', 0]]);
  refuse = true; await assert.rejects(press(), /busy/);
});

// ---- NR and DSP held (firmware: UK_A_NR and UK_A_NR_OFF in pmr171_uikeys_glue.c)
function noiseKeys(flags, answer) {
  const sent = [], held = { flags };
  const k = new N.Keys(() => held.flags, async v => { sent.push(v); const got = answer ? answer(v) : v; held.flags = (held.flags & N.F.NB) | N.flagsOf(got); return got; });
  return { k, sent, held };
}
test('NR turns NR on and off and keeps the auto notch and the NB; it turns the manual notch off', async () => {
  for (let m = 0; m < N.MODES.length; m++) assert.equal(N.modeOf(N.flagsOf(m)), m, N.MODES[m]);
  const { k, sent, held } = noiseKeys(N.F.AUTO | N.F.NB);
  assert.equal(await k.nr(), 'NR on.'); assert.equal(await k.nr(), 'NR off.');
  assert.deepEqual(sent, [3, 2]); assert.equal(held.flags, N.F.AUTO | N.F.NB);
  const m = noiseKeys(N.F.MANUAL); await m.k.nr(); assert.deepEqual(m.sent, [1]);
  const two = noiseKeys(0); await Promise.all([two.k.nr(), two.k.nr()]);
  assert.deepEqual(two.sent, [1, 0], 'two quick presses are on and off, not on twice');
});
test('a radio that keeps NR off is shown as it is, never as on', async () => {
  const { k } = noiseKeys(0, () => 0);
  assert.equal(await k.nr(), 'The radio kept NR off.');
});
test('DSP held turns the DSP off, and held again back to what it was; NR when it was never on', async () => {
  const { k, sent } = noiseKeys(N.F.NR | N.F.AUTO);
  assert.equal(await k.dspHeld(), 'DSP off.'); assert.equal(await k.dspHeld(), 'DSP on: NR+NOTCH.');
  assert.deepEqual(sent, [0, 3]);
  const n = noiseKeys(0); await n.k.dspHeld(); assert.deepEqual(n.sent, [1]);
});

// ---- the point (uikeys.c entry_key: one point an entry)
test('the point goes in at the cursor of the frequency box, once', () => {
  assert.deepEqual(Scr.typePoint('14', 2, 2), { value: '14.', at: 3 });
  assert.deepEqual(Scr.typePoint('14074', 2, 2), { value: '14.074', at: 3 });
  assert.deepEqual(Scr.typePoint('14.074.000', 0, 10), { value: '.', at: 1 }, 'the box is all picked when it opens: it is typed over');
  assert.equal(Scr.typePoint('14.07', 5, 5), null);
});

// ---- the page
function mk(tag) {
  const on = {}, e = {
    tagName: tag.toUpperCase(), children: [], dataset: {}, attrs: {}, classes: new Set(), _text: '', hidden: false, disabled: false, title: '',
    style: { setProperty() {} }, addEventListener(t, f) { (on[t] = on[t] || []).push(f); },
    fire(t, ev) { const x = Object.assign({ type: t, target: e, button: 0, pointerId: 1, detail: 1, preventDefault() { this.prevented = true; } }, ev); for (const f of on[t] || []) f(x); return x; },
    append(...xs) { for (const x of xs) { if (typeof x === 'string') e._text += x; else e.children.push(x); } },
    get textContent() { return e._text + e.children.map(c => c.textContent).join(''); }, set textContent(t) { e._text = String(t); e.children = []; },
    get firstChild() { return e.children[0]; },
    get className() { return [...e.classes].join(' '); }, set className(v) { e.classes = new Set(String(v).split(/\s+/).filter(Boolean)); },
    classList: { add: c => e.classes.add(c), contains: c => e.classes.has(c), toggle(c, w) { if (w) e.classes.add(c); else e.classes.delete(c); } },
    setAttribute(k, v) { e.attrs[k] = String(v); }, getAttribute: k => (k in e.attrs ? e.attrs[k] : null), setPointerCapture() {}, scrollIntoView() { e.scrolled = (e.scrolled || 0) + 1; },
    all() { return e.children.flatMap(c => [c, ...c.all()]); }, querySelectorAll(s) { return e.all().filter(c => c.tagName === s.toUpperCase()); },
  };
  return e;
}
function page(keys, cap) {
  const byId = new Map(), id = k => { if (!byId.has(k)) byId.set(k, mk('div')); return byId.get(k); };
  const ctx = vm.createContext({ setTimeout, clearTimeout, Promise, console, location: { hash: '' },
    document: { getElementById: id, createElement: mk, addEventListener() {}, querySelectorAll: () => [], hidden: false },
    Oproto: O, OprotoSettings: S, PmrFace: F, pmrAppKeys: keys, matchMedia: () => ({ matches: false, addEventListener() {} }), addEventListener() {} });
  ctx.window = ctx;
  vm.runInContext(read('settings-ui.js'), ctx);
  const sent = [], s = { sent, radio: RADIO, connected: true, access: O.Access.CONTROL, has: c => !cap || cap(c), on() { return this; },
    request(t, b) { sent.push([t, b]); return Promise.resolve({}); } };
  ctx.pmrViews.connected(s);
  return { s, id, key: n => id('pn-keys').all().find(b => b.dataset.key === n), said: () => id('pn-why').textContent };
}
const stubs = log => ({
  RX: { cap: O.Cap.VFO, press: async () => { log.push('RX'); return 'RIT +100 Hz.'; }, hold: async () => { log.push('RX held'); return 'Boxes.'; } },
  NR: { cap: O.Cap.NOISE, press: async () => { log.push('NR'); return 'NR on.'; } },
  DSP: { cap: O.Cap.NOISE, free: true, press: async () => { log.push('DSP'); return 'Panel.'; }, hold: async () => { log.push('DSP held'); return 'DSP off.'; } },
  '.': { press: () => { log.push('.'); return 'Point.'; } },
});

test('R/X, NR, DSP and the point run the app\'s own control, say its result, and send no KEY', async () => {
  const log = [], pg = page(stubs(log));
  for (const [n, said] of [['RX', 'RIT +100 Hz.'], ['NR', 'NR on.'], ['DSP', 'Panel.'], ['.', 'Point.']]) {
    const b = pg.key(n);
    assert.ok(!b.classes.has('pn-none') && b.disabled === false && b.title === S.APP_KEYS[n], n);
    b.fire('click', {}); await tick();
    assert.equal(pg.said(), said, n);
  }
  assert.deepEqual(log, ['RX', 'NR', 'DSP', '.']);
  assert.deepEqual(pg.s.sent, []);
  assert.equal(pg.key('.').fire('mousedown', {}).prevented, true, 'the point leaves the cursor in the frequency box');
  assert.ok(!pg.key('NR').fire('mousedown', {}).prevented);
});

test('held: DSP and R/X do what the long press does, once; NR has none', async () => {
  const log = [], pg = page(stubs(log));
  for (const n of ['DSP', 'RX', 'NR']) {
    const b = pg.key(n);
    b.fire('pointerdown', {}); await new Promise(r => setTimeout(r, S.HOLD_AFTER_MS + 30)); b.fire('pointerup', {}); b.fire('click', {}); await tick();
  }
  assert.deepEqual(log, ['DSP held', 'RX held', 'NR']);
  assert.deepEqual(pg.s.sent, []);
});

test('without control only DSP\'s press runs (it changes nothing); a refusal is said', async () => {
  const log = [], keys = stubs(log), pg = page(keys);
  pg.s.access = O.Access.LISTEN;
  for (const n of ['RX', 'NR', '.', 'DSP']) { pg.key(n).fire('click', {}); await tick(); if (n !== 'DSP') assert.match(pg.said(), /^Ask for control first/, n); }
  assert.deepEqual(log, ['DSP']);
  pg.s.access = O.Access.CONTROL;
  keys.NR.press = async () => { throw Object.assign(new Error('x'), { code: O.Err.BUSY }); };
  pg.key('NR').fire('click', {}); await tick();
  assert.match(pg.said(), /^The radio refused NR \(/);
});

test('a radio without VFO_CTL or the noise state keeps those keys dashed; Power stays dashed, with why', async () => {
  const pg = page(stubs([]), c => c !== O.Cap.VFO && c !== O.Cap.NOISE);
  for (const n of ['RX', 'NR', 'DSP', 'POWER']) assert.ok(pg.key(n).classes.has('pn-none'), n);
  assert.ok(!pg.key('.').classes.has('pn-none'));
  pg.key('POWER').fire('click', {});
  assert.match(pg.said(), /^Power: .*only the button on the radio turns it on again/);
  assert.deepEqual(pg.s.sent, []);
});

test('one line names the keys that open something only the radio\'s own screen shows, and their press says to look there', async () => {
  const pg = page(stubs([])), p = S.panelFor(RADIO), line = pg.id('pn-screen').textContent;
  assert.match(line, /only the radio's own screen shows/);
  for (const n of ['BAND', 'MODE', 'BW', 'AF', 'RF', 'PA', 'MENU']) { assert.ok(line.includes(n), n); assert.ok(p.onScreen.includes(n) && S.keyLinked(n), n); }
  assert.match(line, /the digits/);
  pg.key('MENU').fire('click', {}); await tick();
  assert.equal(pg.said(), 'Pressed MENU. Look at the radio\'s screen.');
  pg.key('UP').fire('click', {}); await tick();
  assert.equal(pg.said(), 'Pressed Up.');
  assert.match(read('index.html'), /<div id="pn-keys"><\/div>\s*<p id="pn-screen"/);
});

// ---- the settings rows
test('an action row the radio refuses over the link has no Run: a link to its view, or "on the radio only"', () => {
  const st = new S.Settings(), rows = TABLE.rows.filter(r => r[2] === 5), nav = require('../nav.js'), html = read('index.html');
  // menuwalk.c mw_action_step runs these three and refuses every other action row
  const c = fs.readFileSync(path.join(__dirname, '../../firmware/menuwalk/menuwalk.c'), 'utf8');
  assert.match(c, /row != ST_R_CHAN_IMPORT && row != ST_R_CHAN_SETS && row != ST_R_PT_SAVE\) return MW_ERR_BAD/);
  const got = Object.fromEntries(rows.map(r => [r[4], st.controlOf({ item: r[0], kind: 5 })]));
  assert.deepEqual(Object.keys(got).filter(k => got[k].kind === 'run').sort(), ['Clear channel sets', 'Import channels', 'Save point']);
  assert.deepEqual(Object.keys(got).filter(k => got[k].kind === 'view').sort(), ['CW keyer', 'Clear tuner memory', 'Firmware update', 'Track satellite']);
  assert.deepEqual(got['Reset store'], { kind: 'none', note: 'on the radio only' });
  for (const k in got) if (got[k].kind === 'view') {
    assert.ok(nav.VIEWS.some(v => v.addr === got[k].addr), k + ' opens a view the app has');
    if (got[k].at) assert.ok(html.includes('<section id="' + got[k].at + '"'), k);
  }
});

test('a row the radio marks as doing nothing yet is marked in the app: the table carries the radio\'s own flag', () => {
  const src = fs.readFileSync(path.join(__dirname, '../../firmware/settings/settings.c'), 'utf8');
  const labels = [...src.matchAll(/^\s*\{[^"\n]*\bST_F_STORED\b[^"\n]*"([^"]+)"/gm)].map(m => m[1]);
  assert.deepEqual(TABLE.stored.map(i => TABLE.rows.find(r => r[0] === i)[4]), labels);
  for (const i of TABLE.stored) assert.equal(S.storedOnly(i), true);
  assert.equal(S.storedOnly(TABLE.rows.find(r => r[4] === 'Brightness')[0]), false);
  const ui = read('settings-ui.js');
  assert.match(ui, /if \(S\.storedOnly\(i\.item\)\) name\.append\(' ', el\('span', \{ className: 'note' \}, '\(does nothing yet\)'\)\)/);
});
