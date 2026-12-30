'use strict';
// The front panel's page (web/face.js, web/settings-ui.js). settings-ui.js runs in a stand-in page against a stand-in
// session: the keys drawn from settings.js PANELS, each sending what it sends, the dashed keys and the captions, and PTT on
// #ptt's own handlers (app.js bindPtt and pressPtt, run from app.js's text).
// No radio, no browser.
const test = require('node:test');
const assert = require('node:assert/strict');
const fs = require('node:fs');
const path = require('node:path');
const vm = require('node:vm');
const O = require('../oproto.js');
const S = require('../settings.js');
const F = require('../face.js');
const L = require('../log.js');

const read = f => fs.readFileSync(path.join(__dirname, '..', f), 'utf8');
const tick = () => new Promise(r => setImmediate(r));

// A stand-in element: events, children, text, attributes, classes, capture
function mk(tag) {
  const on = {};
  const e = {
    tagName: tag.toUpperCase(), children: [], parent: null, dataset: {}, attrs: {}, classes: new Set(), _text: '', hidden: false, disabled: false,
    title: '', captured: [], style: { props: {}, setProperty(k, v) { this.props[k] = v; } },
    addEventListener(t, f) { (on[t] = on[t] || []).push(f); },
    fire(t, ev) {
      const x = Object.assign({ type: t, target: e, button: 0, pointerId: 1, clientX: 0, clientY: 0, detail: 1,
        preventDefault() { this.prevented = true; }, stopPropagation() { this.stopped = true; } }, ev);
      for (const f of on[t] || []) f(x);
      return x;
    },
    append(...xs) { for (const x of xs) { if (typeof x === 'string') e._text += x; else { x.parent = e; e.children.push(x); } } },
    appendChild(x) { e.append(x); return x; },
    get textContent() { return e._text + e.children.map(c => c.textContent).join(''); },
    set textContent(t) { e._text = String(t); e.children = []; },
    get className() { return [...e.classes].join(' '); },
    set className(v) { e.classes = new Set(String(v).split(/\s+/).filter(Boolean)); },
    classList: {
      add: c => e.classes.add(c), contains: c => e.classes.has(c),
      toggle(c, want) { if (want === undefined ? !e.classes.has(c) : want) e.classes.add(c); else e.classes.delete(c); },
    },
    setAttribute(k, v) { e.attrs[k] = String(v); }, getAttribute(k) { return k in e.attrs ? e.attrs[k] : null; },
    contains(x) { for (; x; x = x.parent) if (x === e) return true; return false; },
    all() { const out = []; const walk = n => { for (const c of n.children) { out.push(c); walk(c); } }; walk(e); return out; },
    querySelectorAll(sel) { return e.all().filter(c => c.tagName === sel.toUpperCase()); },
    getBoundingClientRect: () => ({ left: 0, top: 0, width: 100, height: 100 }),
    setPointerCapture(id) { e.captured.push(id); },
  };
  return e;
}

// The page with settings-ui.js loaded
function page(ptt) {
  // getElementById: the newest element made with that id (the knob's line is redrawn), else one standing in for the page's
  const made = [], make = tag => { const e = mk(tag); made.push(e); return e; };
  const byId = new Map(), id = k => {
    for (let i = made.length - 1; i >= 0; i--) if (made[i].id === k) return made[i];
    if (!byId.has(k)) byId.set(k, mk('div'));
    return byId.get(k);
  };
  const observers = [];
  const document = { getElementById: id, createElement: make, addEventListener() {}, querySelectorAll: () => [], hidden: false };
  const ctx = vm.createContext({ document, setTimeout, clearTimeout, Promise, console,
    Oproto: O, OprotoSettings: S, PmrFace: F, OprotoLog: L, pmrPtt: ptt,
    addEventListener() {},
    MutationObserver: class { constructor(f) { observers.push(f); } observe() {} } });
  ctx.window = ctx;
  vm.runInContext(read('settings-ui.js'), ctx);
  return { ctx, id, observers };
}
function session(radio) {
  const sent = [];
  return { sent, radio, connected: true, access: O.Access.CONTROL, pending: null, has: () => true, on() { return this; },
    request(type, body) { sent.push({ type, body: Object.assign({}, body) }); return Promise.resolve({}); }, send() { return 1; } };
}
const RADIO = { model: 6, variant: 0 };
const keysIn = box => box.all().filter(c => c.tagName === 'BUTTON');
const named = (box, name) => keysIn(box).find(b => b.dataset.key === name);
// What the Front panel view's key sends today: settings.js Panel's press, as it was before this job
async function today(name) { const s = session(RADIO); await new S.Panel(s).press(name); return s.sent[0]; }

test('the Front panel page draws every key at every width, and each sends its own', async () => {
  const pg = page({ bind() {} }), s = session(RADIO);
  pg.ctx.pmrViews.connected(s);
  const names = keysIn(pg.id('pn-keys')).map(b => b.dataset.key);
  assert.deepEqual(names, S.panelFor(RADIO).blocks.flatMap(b => b.rows.flat()));
  let n = 0;
  for (const name of names.filter(S.keyLinked)) {
    const b = named(pg.id('pn-keys'), name);
    assert.equal(b.disabled, false, name + ' enabled with control and KEYS');
    s.sent.length = 0;
    b.fire('click', {}); await tick();
    assert.deepEqual(s.sent, [await today(name)], name + ' sends as before');
    n++;
  }
  assert.equal(n, 22, 'digits 0-9, BAND, AF, RF, MODE, the four arrows, MENU, PA, BW and the knob press');
  assert.equal(pg.id('pn-turn').hidden, false, 'and the buttons that turn the knob');
});

test('keys with no link id are dashed, say why and send nothing; PTT is not one of them', async () => {
  const pg = page({ bind() {} }), s = session(RADIO);
  pg.ctx.pmrViews.connected(s);
  const all = keysIn(pg.id('pn-keys'));
  const dashed = all.filter(b => b.classes.has('pn-none')).map(b => b.dataset.key).sort();
  assert.deepEqual(dashed, ['.', 'AB', 'DSP', 'NR', 'POWER', 'RX', 'SPLIT', 'TUNE'].sort());
  for (const b of all.filter(x => x.classes.has('pn-none'))) {
    assert.equal(b.title, S.keyNote(b.dataset.key));
    b.fire('click', {}); await tick();
  }
  assert.deepEqual(s.sent, [], 'no dashed key reaches the link');
  assert.match(pg.id('pn-why').textContent, /no link id|keys up the radio/, 'the last one\'s reason shows beside the knob');
  const ptt = all.find(b => b.dataset.key === 'PTT');
  assert.ok(ptt.classes.has('pn-ptt') && !ptt.classes.has('pn-none'));
});

test('A/B and SPLIT press the radio\'s VFO keys when it has VFO_CTL, only with control; without it they stay dashed', async () => {
  const pg = page({ bind() {} }), s = session(RADIO), pressed = [];
  pg.ctx.pmrVfo = async n => { pressed.push(n); return n === 'AB'; };
  pg.ctx.pmrViews.connected(s);
  for (const n of ['AB', 'SPLIT']) {
    const b = named(pg.id(n === 'AB' ? 'pn-keys' : 'pn-keys'), n);
    assert.ok(!b.classes.has('pn-none') && b.disabled === false && b.title === S.VFO_KEYS[n], n);
    b.fire('click', {}); await tick();
    assert.match(pg.id('pn-why').textContent, n === 'AB' ? /^Pressed A\/B/ : /refused SPLIT/);
  }
  assert.deepEqual(pressed, ['AB', 'SPLIT']); assert.deepEqual(s.sent, []);
  s.access = O.Access.LISTEN;
  named(pg.id('pn-keys'), 'AB').fire('click', {}); await tick();
  assert.equal(pressed.length, 2, 'listen-only: nothing');
  const old = page({ bind() {} }), so = Object.assign(session(RADIO), { has: c => c !== O.Cap.VFO });
  old.ctx.pmrVfo = pg.ctx.pmrVfo; old.ctx.pmrViews.connected(so);
  assert.ok(named(old.id('pn-keys'), 'AB').classes.has('pn-none') && named(old.id('pn-keys'), 'SPLIT').classes.has('pn-none'));
});

test('captions come from the table: BAND, MODE, BW, PA, R/X and NR show the radio\'s state, no other key has one', () => {
  const pg = page({ bind() {} }), s = session(RADIO);
  pg.ctx.pmrViews.connected(s);
  pg.ctx.pmrCaptions({ mode: 'USB', filter: '2.7 kHz', pa: 'PA 5 W', rx: 'RIT +100', nr: 'NR on' }, 14074000);
  const all = keysIn(pg.id('pn-keys'));
  const caps = Object.fromEntries(all.filter(b => b.children.some(c => c.classes.has('pn-cap'))).map(b => [b.dataset.key, b.children[0].textContent]));
  assert.deepEqual(caps, { BAND: '20 m', MODE: 'USB', BW: '2.7k', PA: '5 W', RX: 'RIT +100', NR: 'on' });
  assert.deepEqual(Object.keys(S.panelFor(RADIO).captions).sort(), ['BAND', 'BW', 'MODE', 'NR', 'PA', 'RX']);
  // before the radio has said anything: no caption
  assert.equal(F.caption(S.panelFor(RADIO), 'MODE', { mode: 'Mode', filter: 'Filter', pa: 'PA' }, 0), '');
  assert.equal(F.caption(S.panelFor(RADIO), 'PA', { pa: 'PA' }, 0), '');
  assert.equal(F.caption(S.panelFor(RADIO), 'BAND', {}, 0), '');
  assert.equal(F.caption(S.panelFor(RADIO), 'BW', { filter: '500 Hz' }, 0), '500');
  assert.equal(F.caption(S.panelFor(RADIO), '1', { mode: 'USB' }, 0), '');
});

// app.js's own PTT handlers, run from its text with stand-ins for what they call: the panel's PTT key is bound by the
// same bindPtt as #ptt, so it is refused wherever #ptt is.
// Also run: the hold's state, the page's listeners for a pointer's end and window.pmrPtt, as app.js has them (each only
// where app.js has it, so a test shows what the page does without it). ctx.docFire(type, ev): an event on the page.
function appPtt(st) {
  const app = read('app.js');
  const fn = (name, must) => {   // the function's text, to its closing brace
    const i = app.indexOf('  function ' + name + '(');
    if (i < 0 && !must) return '';
    assert.ok(i > 0, name + ' in app.js');
    let depth = 0, j = app.indexOf('{', i);
    for (; j < app.length; j++) { if (app[j] === '{') depth++; else if (app[j] === '}' && --depth === 0) break; }
    return app.slice(i, j + 1);
  };
  const docOn = {}, document = { addEventListener(t, f) { (docOn[t] = docOn[t] || []).push(f); } };
  const ctx = vm.createContext(Object.assign({ ui: { 'ptt-why': {} }, document }, st));
  ctx.window = ctx;
  const lines = app.split('\n').filter(l => /^ {2}let pttHeld\b/.test(l) || /^ {2}window\.pmrPtt = /.test(l) ||
    /^ {2}for \(const ev of .*\) document\.addEventListener\(ev, pttPointerEnd\);/.test(l));
  assert.ok(lines.some(l => /window\.pmrPtt = /.test(l)), 'window.pmrPtt in app.js');
  const fns = ['ownPtt', 'stopFirst', 'pressPtt', 'releasePtt', 'bindPtt'].map(n => fn(n, true)).concat(['letGoPanelPtt', 'pttPointerEnd'].map(n => fn(n, false)));
  vm.runInContext(fns.concat(lines).join('\n') + '\nthis.bindPtt = bindPtt;', ctx);
  ctx.docFire = (t, ev) => (docOn[t] || []).forEach(f => f(Object.assign({ type: t, pointerId: 1 }, ev)));
  return ctx;
}
test('PTT on the panel goes through #ptt\'s own handlers and is refused where #ptt is', async () => {
  const app = read('app.js');
  assert.match(app, /bindPtt\(ui\.ptt\);\n  window\.pmrPtt = \{ bind: bindPtt[,} ]/, '#ptt is bound by the bindPtt the panel is given');
  const calls = [];
  const radio = { pttOn() { calls.push('on'); return true; }, pttOff() { calls.push('off'); } };
  const st = { session: radio, mayControl: true, sending: null };
  const ctx = appPtt({ session: radio, control: () => st.mayControl, startTicker() { calls.push('ticker'); }, pttKeys: new Set(),
    cwShowQueue() {}, oneStop() { calls.push('stop'); }, txHub: { current: () => st.sending, report(id, on) { calls.push('report ' + id + ' ' + on); } } });
  const pg = page({ bind: b => ctx.bindPtt(b) }), s = session(RADIO);
  pg.ctx.pmrViews.connected(s);
  const key = named(pg.id('pn-keys'), 'PTT');
  assert.ok(ctx.pttKeys.has(key), 'the panel key takes #ptt\'s Space and Enter rule (PmrTxStop.keys)');
  // with control: held asks the radio, let go releases
  key.fire('pointerdown', {}); key.fire('pointerup', {});
  assert.deepEqual(calls, ['on', 'ticker', 'off', 'report ptt false']);
  assert.deepEqual(key.captured, [1]);
  // without control: refused before the radio is asked, as #ptt is
  calls.length = 0; st.mayControl = false;
  key.fire('pointerdown', {});
  assert.deepEqual(calls, []);
  // another send on: the press is its stop, never a key-up
  calls.length = 0; st.mayControl = true; st.sending = { id: 'ft8' };
  key.fire('pointerdown', {});
  assert.deepEqual(calls, ['stop']);
  // a right click holds nothing
  calls.length = 0; st.sending = null;
  key.fire('pointerdown', { button: 2 });
  assert.deepEqual(calls, []);
  assert.deepEqual(s.sent, [], 'PTT never goes as a KEY');
});

test('the panel\'s PTT key shows #ptt\'s state: enabled, pressed and on as it is', () => {
  const pg = page({ bind() {} }), s = session(RADIO);
  const bar = pg.id('ptt'); bar.disabled = true;
  pg.ctx.pmrViews.connected(s);
  const key = named(pg.id('pn-keys'), 'PTT');
  assert.equal(key.disabled, true, 'drawn as #ptt is');
  assert.equal(key.dataset.ptt, '1');
  bar.disabled = false; bar.setAttribute('aria-pressed', 'true'); bar.classList.add('on');
  for (const f of pg.observers) f();
  assert.equal(key.disabled, false);
  assert.equal(key.getAttribute('aria-pressed'), 'true');
  assert.ok(key.classes.has('on'));
});

test('a model with no table shows no keys, and the Front panel page names its model and board', () => {
  const pg = page({ bind() {} });
  pg.ctx.pmrViews.connected(session({ model: 7, variant: 2 }));
  assert.equal(keysIn(pg.id('pn-keys')).length, 0);
  assert.match(pg.id('pn-keys').textContent, /model 7, board 2/);
});

test('the page loads face.js before app.js and settings-ui.js, and the panel has its page only', () => {
  const html = read('index.html');
  const at = f => html.indexOf('<script src="' + f + '"></script>');
  assert.ok(at('face.js') > 0 && at('face.js') < at('app.js') && at('face.js') < at('settings-ui.js'));
  assert.doesNotMatch(html, /id="face/);
});

// Round 4 (Aram's review of #285): a redraw takes the panel's keys out of the page. A held PTT key then gets no pointerup
// or capture loss of its own, so the panel and the page let go of it, and the radio unkeys.
const OFF = ['off', 'report ptt false'];
function heldPanel() {
  const calls = [];
  const radio = { pttOn() { calls.push('on'); return true; }, pttOff() { calls.push('off'); } };
  const ctx = appPtt({ session: radio, control: () => true, startTicker() {}, pttKeys: new Set(), cwShowQueue() {},
    oneStop() { calls.push('stop'); }, txHub: { current: () => null, report(id, on) { calls.push('report ' + id + ' ' + on); } } });
  const pg = page(ctx.pmrPtt), s = session(RADIO);
  pg.ctx.pmrViews.connected(s);
  const key = keysIn(pg.id('pn-keys')).find(b => b.dataset.ptt);
  key.fire('pointerdown', {});
  assert.deepEqual(calls, ['on'], 'held: PTT asked');
  calls.length = 0;
  return { calls, ctx, pg, key };
}
test('turned across 40rem nothing on the panel is drawn again, so a held PTT key keeps its pointer', () => {
  assert.doesNotMatch(read('settings-ui.js'), /matchMedia/);
});
test('a connect while the panel\'s PTT is held unkeys before the keys are drawn again', () => {
  const h = heldPanel();
  h.pg.ctx.pmrViews.connected(session(RADIO));
  assert.deepEqual(h.calls, OFF);
});
test('every key let go at once (letGoAll: the link closed, focus or control lost) lets go of the panel\'s PTT too', () => {
  const h = heldPanel();
  h.pg.ctx.pmrViews.closed();
  assert.deepEqual(h.calls, OFF);
});
test('a held PTT key taken out of the page any other way unkeys when its pointer ends, wherever that lands', () => {
  for (const end of ['lostpointercapture', 'pointerup', 'pointercancel']) {
    const h = heldPanel();
    h.ctx.docFire(end, { pointerId: 2 });
    assert.deepEqual(h.calls, [], 'another pointer\'s end is not this hold\'s');
    h.ctx.docFire(end, {});
    assert.deepEqual(h.calls, OFF, end + ' on the page');
  }
});
test('a redraw leaves a hold of the bar\'s own Hold to transmit alone: that button stays in the page', () => {
  const h = heldPanel();
  h.key.fire('pointerup', {}); h.calls.length = 0;
  const bar = mk('button'); h.ctx.ui.ptt = bar; h.ctx.bindPtt(bar);
  bar.fire('pointerdown', {}); h.pg.ctx.pmrViews.connected(session(RADIO));
  assert.deepEqual(h.calls, ['on']);
  bar.fire('pointerup', {});
  assert.deepEqual(h.calls, ['on'].concat(OFF));
});
test('the panel\'s keys are held without a pan, a text selection or a long-press callout taking the pointer', () => {
  const html = read('index.html');
  for (const sel of ['#pn-keys button {']) {
    const at = html.indexOf(sel), rule = html.slice(at, html.indexOf('}', at));
    assert.ok(at > 0, sel);
    for (const want of [/touch-action: none/, /(^|[^-])user-select: none/, /-webkit-user-select: none/, /-webkit-touch-callout: none/]) assert.match(rule, want, sel);
  }
});
test('turns made while one is on its way go as one, so no backlog keeps tuning after the input stops', async () => {
  const pg = page({ bind() {} }), s = session(RADIO), frees = [];
  s.request = (type, body) => { s.sent.push({ type, body: Object.assign({}, body) }); return new Promise(r => frees.push(r)); };
  pg.ctx.pmrViews.connected(s);
  const turns = () => s.sent.filter(x => x.body.key === O.KEYS.ENCODER).map(x => x.body.steps);
  for (let i = 0; i < 6; i++) pg.id('pn-cw').fire('click', {});
  pg.id('pn-ccw').fire('click', {});
  await tick();
  assert.deepEqual(turns(), [1], 'one on its way');
  frees.shift()({}); await tick(); await tick();
  assert.deepEqual(turns(), [1, 4], 'the rest added up, as one');
  frees.shift()({}); await tick(); await tick();
  assert.deepEqual(turns(), [1, 4], 'nothing more once the input stopped');
});
