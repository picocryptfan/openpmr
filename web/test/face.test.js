'use strict';
// dash-panel: the front panel around the screen (web/face.js, web/settings-ui.js, docs/app-dashboard.md § 2, § 8 job 3).
// settings-ui.js runs in a stand-in page against a stand-in session: the keys drawn from settings.js PANELS on both
// sides of the screen, each sending what the Front panel view's key sends, the dashed keys and the captions, the knob
// by drag, wheel and keys, and PTT on #ptt's own handlers (app.js bindPtt and pressPtt, run from app.js's text).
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

// The page with settings-ui.js loaded; wide: off a phone (the keys around the screen)
function page(wide, ptt) {
  // getElementById: the newest element made with that id (the knob's line is redrawn), else one standing in for the page's
  const made = [], make = tag => { const e = mk(tag); made.push(e); return e; };
  const byId = new Map(), id = k => {
    for (let i = made.length - 1; i >= 0; i--) if (made[i].id === k) return made[i];
    if (!byId.has(k)) byId.set(k, mk('div'));
    return byId.get(k);
  };
  const observers = [];
  const document = { getElementById: id, createElement: make, addEventListener() {}, querySelectorAll: () => [], hidden: false };
  // the 40rem query: change() turns the page across it, as a phone turned on its side does
  const mq = { matches: wide, fns: [], addEventListener(t, f) { this.fns.push(f); }, change() { this.matches = !this.matches; this.fns.forEach(f => f({ matches: this.matches })); } };
  const ctx = vm.createContext({ document, setTimeout, clearTimeout, Promise, console,
    Oproto: O, OprotoSettings: S, PmrFace: F, OprotoLog: L, pmrPtt: ptt,
    matchMedia: () => mq, addEventListener() {},
    MutationObserver: class { constructor(f) { observers.push(f); } observe() {} } });
  ctx.window = ctx;
  vm.runInContext(read('settings-ui.js'), ctx);
  return { ctx, id, observers, mq };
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

test('the PMR-171 table puts the left block left of the screen and the keys and knob right', () => {
  const p = S.panelFor(RADIO), s = F.sides(p);
  assert.deepEqual(s.left.map(b => b.label), ['Keys left of the screen']);
  assert.deepEqual(s.right.map(b => b.label), ['Keys right of the screen', 'Tuning knob, beside R/X']);
  assert.deepEqual(F.sides(S.panelFor({ model: 99, variant: 0 })), { left: [], right: [] }, 'no table, no keys');
});

test('off a phone the keys are drawn around the screen, and each sends what the Front panel view\'s key sends', async () => {
  const pg = page(true, { bind() {} }), s = session(RADIO);
  pg.ctx.pmrViews.connected(s);
  const left = keysIn(pg.id('face-l')).map(b => b.dataset.key), right = keysIn(pg.id('face-r')).map(b => b.dataset.key);
  assert.deepEqual(left, S.panelFor(RADIO).blocks[0].rows.flat());
  assert.deepEqual(right, S.panelFor(RADIO).blocks[1].rows.flat().concat(['KNOB']));
  assert.equal(keysIn(pg.id('pn-keys')).length, 0, 'the Front panel view draws none off a phone');
  let n = 0;
  for (const name of left.concat(right).filter(S.keyLinked)) {
    const b = named(pg.id(left.includes(name) ? 'face-l' : 'face-r'), name);
    assert.equal(b.disabled, false, name + ' enabled with control and KEYS');
    s.sent.length = 0;
    b.fire('click', {}); await tick();
    assert.deepEqual(s.sent, [await today(name)], name + ' sends as before');
    n++;
  }
  assert.equal(n, 22, 'digits 0-9, BAND, AF, RF, MODE, the four arrows, MENU, PA, BW and the knob press');
});

test('on a phone the Front panel view keeps the keys, and none are drawn around the screen', async () => {
  const pg = page(false, { bind() {} }), s = session(RADIO);
  pg.ctx.pmrViews.connected(s);
  assert.equal(keysIn(pg.id('face-l')).length + keysIn(pg.id('face-r')).length, 0);
  const b = named(pg.id('pn-keys'), 'MODE');
  b.fire('click', {}); await tick();
  assert.deepEqual(s.sent, [await today('MODE')]);
  assert.equal(pg.id('pn-turn').hidden, false, 'the turn buttons stay on a phone');
});

test('keys with no link id are dashed, say why and send nothing; PTT is not one of them', async () => {
  const pg = page(true, { bind() {} }), s = session(RADIO);
  pg.ctx.pmrViews.connected(s);
  const all = keysIn(pg.id('face-l')).concat(keysIn(pg.id('face-r')));
  const dashed = all.filter(b => b.classes.has('pn-none')).map(b => b.dataset.key).sort();
  assert.deepEqual(dashed, ['.', 'AB', 'DSP', 'NR', 'POWER', 'RX', 'SPLIT', 'TUNE'].sort());
  for (const b of all.filter(x => x.classes.has('pn-none'))) {
    assert.equal(b.title, S.keyNote(b.dataset.key));
    b.fire('click', {}); await tick();
  }
  assert.deepEqual(s.sent, [], 'no dashed key reaches the link');
  assert.match(pg.id('face-why').textContent, /no link id|keys up the radio/, 'the last one\'s reason shows beside the knob');
  const ptt = all.find(b => b.dataset.key === 'PTT');
  assert.ok(ptt.classes.has('pn-ptt') && !ptt.classes.has('pn-none'));
});

test('A/B and SPLIT press the radio\'s VFO keys when it has VFO_CTL, only with control; without it they stay dashed', async () => {
  const pg = page(true, { bind() {} }), s = session(RADIO), pressed = [];
  pg.ctx.pmrVfo = async n => { pressed.push(n); return n === 'AB'; };
  pg.ctx.pmrViews.connected(s);
  for (const n of ['AB', 'SPLIT']) {
    const b = named(pg.id(n === 'AB' ? 'face-r' : 'face-l'), n);
    assert.ok(!b.classes.has('pn-none') && b.disabled === false && b.title === S.VFO_KEYS[n], n);
    b.fire('click', {}); await tick();
    assert.match(pg.id('face-why').textContent, n === 'AB' ? /^Pressed A\/B/ : /refused SPLIT/);
  }
  assert.deepEqual(pressed, ['AB', 'SPLIT']); assert.deepEqual(s.sent, []);
  s.access = O.Access.LISTEN;
  named(pg.id('face-r'), 'AB').fire('click', {}); await tick();
  assert.equal(pressed.length, 2, 'listen-only: nothing');
  const old = page(true, { bind() {} }), so = Object.assign(session(RADIO), { has: c => c !== O.Cap.VFO });
  old.ctx.pmrVfo = pg.ctx.pmrVfo; old.ctx.pmrViews.connected(so);
  assert.ok(named(old.id('face-r'), 'AB').classes.has('pn-none') && named(old.id('face-l'), 'SPLIT').classes.has('pn-none'));
});

test('captions come from the table: BAND, MODE, BW, PA, R/X and NR show the radio\'s state, no other key has one', () => {
  const pg = page(true, { bind() {} }), s = session(RADIO);
  pg.ctx.pmrViews.connected(s);
  pg.ctx.pmrCaptions({ mode: 'USB', filter: '2.7 kHz', pa: 'PA 5 W', rx: 'RIT +100', nr: 'NR on' }, 14074000);
  const all = keysIn(pg.id('face-l')).concat(keysIn(pg.id('face-r')));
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

test('the knob turns by a drag around its ring, a drag up and down over its cap, the wheel and the arrow keys', async () => {
  const pg = page(true, { bind() {} }), s = session(RADIO);
  pg.ctx.pmrViews.connected(s);
  const ring = pg.id('face-r').all().find(c => c.classes.has('pn-ring')), cap = ring.children[0];
  assert.equal(cap.dataset.key, 'KNOB');
  const turns = () => s.sent.filter(x => x.body.key === O.KEYS.ENCODER).map(x => { assert.equal(x.body.action, O.KeyAction.TURN); return x.body.steps; });
  // a quarter turn clockwise from the top of the ring: 6 steps up
  ring.fire('pointerdown', { clientX: 50, clientY: 2 });
  assert.deepEqual(ring.captured, [1]);
  ring.fire('pointermove', { clientX: 85, clientY: 15 }); ring.fire('pointermove', { clientX: 98, clientY: 50 });
  ring.fire('pointerup', {}); await tick();
  assert.equal(turns().reduce((a, b) => a + b, 0), 6);
  assert.equal(ring.style.props['--turn'], '90deg', 'the dimple turned with it');
  // up and down over the cap: 24 px up is 2 steps up, then 36 px down is 3 down; the cap's key gets no press
  s.sent.length = 0; ring.captured.length = 0;
  ring.fire('pointerdown', { target: cap, clientX: 50, clientY: 50 });
  ring.fire('pointermove', { target: cap, clientX: 50, clientY: 48 });
  assert.deepEqual(ring.captured, [], 'under 4 px it is still the cap\'s tap');
  ring.fire('pointermove', { target: cap, clientX: 51, clientY: 26 });
  assert.deepEqual(ring.captured, [1], 'a drag takes the pointer from the cap');
  ring.fire('pointermove', { clientX: 52, clientY: 62 }); ring.fire('pointerup', {}); await tick();
  assert.deepEqual(turns(), [2, -3]);
  // the wheel, a notch at a time
  s.sent.length = 0;
  for (const d of [-100, 100, 100]) { ring.fire('wheel', { deltaY: d }); await tick(); }   // each answered before the next
  assert.deepEqual(turns(), [1, -1, -1]);
  // the arrow keys, kept from the page's own arrows (which tune the dial)
  s.sent.length = 0;
  const k = async key => { const e = ring.fire('keydown', { key }); await tick(); return e; };   // one at a time, as the wheel
  const up = await k('ArrowUp'), right = await k('ArrowRight'), down = await k('ArrowDown');
  await k('PageDown');
  assert.deepEqual(turns(), [1, 1, -1, -10]);
  assert.ok(up.stopped && right.stopped && down.stopped && up.prevented);
  // Enter presses it, as a tap on the cap does; Space too, and Space never reaches the page (whose Space is PTT)
  s.sent.length = 0;
  const sp = ring.fire('keydown', { key: ' ' }); await tick();
  assert.ok(sp.stopped);
  cap.fire('click', {}); await tick();
  assert.deepEqual(s.sent, [await today('KNOB'), await today('KNOB')]);
  // without control the knob sends nothing and says so
  s.sent.length = 0; s.access = O.Access.LISTEN;
  ring.fire('wheel', { deltaY: -1 }); await tick();
  assert.deepEqual(s.sent, []);
  assert.match(pg.id('face-why').textContent, /Ask for control first/);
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
  const pg = page(true, { bind: b => ctx.bindPtt(b) }), s = session(RADIO);
  pg.ctx.pmrViews.connected(s);
  const key = named(pg.id('face-l'), 'PTT');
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
  const pg = page(true, { bind() {} }), s = session(RADIO);
  const bar = pg.id('ptt'); bar.disabled = true;
  pg.ctx.pmrViews.connected(s);
  const key = named(pg.id('face-l'), 'PTT');
  assert.equal(key.disabled, true, 'drawn as #ptt is');
  assert.equal(key.dataset.ptt, '1');
  bar.disabled = false; bar.setAttribute('aria-pressed', 'true'); bar.classList.add('on');
  for (const f of pg.observers) f();
  assert.equal(key.disabled, false);
  assert.equal(key.getAttribute('aria-pressed'), 'true');
  assert.ok(key.classes.has('on'));
});

test('a model with no table shows nothing around the screen, and the Front panel view names its model and board', () => {
  const pg = page(true, { bind() {} });
  pg.ctx.pmrViews.connected(session({ model: 7, variant: 2 }));
  assert.equal(keysIn(pg.id('face-l')).length + keysIn(pg.id('face-r')).length, 0);
  assert.equal(pg.id('face-l').textContent + pg.id('face-r').textContent, '');   // a column with nothing to show takes no room
  assert.match(pg.id('pn-keys').textContent, /model 7, board 2/);
});

test('the page loads face.js before app.js and settings-ui.js, and draws the face only on Radio and the Front panel', () => {
  const html = read('index.html');
  const at = f => html.indexOf('<script src="' + f + '"></script>');
  assert.ok(at('face.js') > 0 && at('face.js') < at('app.js') && at('face.js') < at('settings-ui.js'));
  assert.ok(html.indexOf('id="face-l"') > 0 && html.indexOf('id="face-r"') > 0);
  assert.match(html, /body:is\(\[data-view="operate\/receive"\], \[data-view="operate\/panel"\]\):not\(\[data-page="on"\]\) #face \{ display: contents; \}/);
});

// Round 4 (Aram's review of #285): a redraw takes the panel's keys out of the page. A held PTT key then gets no pointerup
// or capture loss of its own, so the panel and the page let go of it, and the radio unkeys.
const OFF = ['off', 'report ptt false'];
function heldPanel(wide) {
  const calls = [];
  const radio = { pttOn() { calls.push('on'); return true; }, pttOff() { calls.push('off'); } };
  const ctx = appPtt({ session: radio, control: () => true, startTicker() {}, pttKeys: new Set(), cwShowQueue() {},
    oneStop() { calls.push('stop'); }, txHub: { current: () => null, report(id, on) { calls.push('report ' + id + ' ' + on); } } });
  const pg = page(wide, ctx.pmrPtt), s = session(RADIO);
  pg.ctx.pmrViews.connected(s);
  const key = keysIn(pg.id(wide ? 'face-l' : 'pn-keys')).find(b => b.dataset.ptt);
  key.fire('pointerdown', {});
  assert.deepEqual(calls, ['on'], 'held: PTT asked');
  calls.length = 0;
  return { calls, ctx, pg, key };
}
test('turned across 40rem while the panel\'s PTT is held, the page unkeys before the keys are drawn again', () => {
  for (const wide of [true, false]) {
    const h = heldPanel(wide);
    h.pg.mq.change();
    assert.deepEqual(h.calls, OFF, (wide ? 'around the screen' : 'in the Front panel view') + ': PTT off as its key goes');
    assert.ok(keysIn(h.pg.id(wide ? 'pn-keys' : 'face-l')).some(b => b.dataset.ptt), 'its key drawn again on the other side');
    h.calls.length = 0; h.ctx.docFire('lostpointercapture', {}); h.ctx.docFire('pointerup', {});
    assert.deepEqual(h.calls, [], 'the finger lifting later keys nothing');
  }
});
test('a connect while the panel\'s PTT is held unkeys before the keys are drawn again', () => {
  const h = heldPanel(true);
  h.pg.ctx.pmrViews.connected(session(RADIO));
  assert.deepEqual(h.calls, OFF);
});
test('every key let go at once (letGoAll: the link closed, focus or control lost) lets go of the panel\'s PTT too', () => {
  const h = heldPanel(true);
  h.pg.ctx.pmrViews.closed();
  assert.deepEqual(h.calls, OFF);
});
test('a held PTT key taken out of the page any other way unkeys when its pointer ends, wherever that lands', () => {
  for (const end of ['lostpointercapture', 'pointerup', 'pointercancel']) {
    const h = heldPanel(true);
    h.ctx.docFire(end, { pointerId: 2 });
    assert.deepEqual(h.calls, [], 'another pointer\'s end is not this hold\'s');
    h.ctx.docFire(end, {});
    assert.deepEqual(h.calls, OFF, end + ' on the page');
  }
});
test('a redraw leaves a hold of the bar\'s own Hold to transmit alone: that button stays in the page', () => {
  const h = heldPanel(true);
  h.key.fire('pointerup', {}); h.calls.length = 0;
  const bar = mk('button'); h.ctx.ui.ptt = bar; h.ctx.bindPtt(bar);
  bar.fire('pointerdown', {}); h.pg.mq.change();
  assert.deepEqual(h.calls, ['on']);
  bar.fire('pointerup', {});
  assert.deepEqual(h.calls, ['on'].concat(OFF));
});
test('the panel\'s keys are held without a pan, a text selection or a long-press callout taking the pointer', () => {
  const html = read('index.html');
  for (const sel of ['#pn-keys button {', '#face button {']) {
    const at = html.indexOf(sel), rule = html.slice(at, html.indexOf('}', at));
    assert.ok(at > 0, sel);
    for (const want of [/touch-action: none/, /(^|[^-])user-select: none/, /-webkit-user-select: none/, /-webkit-touch-callout: none/]) assert.match(rule, want, sel);
  }
});
test('turns made while one is on its way go as one, so no backlog keeps tuning after the input stops', async () => {
  const pg = page(true, { bind() {} }), s = session(RADIO), frees = [];
  s.request = (type, body) => { s.sent.push({ type, body: Object.assign({}, body) }); return new Promise(r => frees.push(r)); };
  pg.ctx.pmrViews.connected(s);
  const ring = pg.id('face-r').all().find(c => c.classes.has('pn-ring'));
  const turns = () => s.sent.filter(x => x.body.key === O.KEYS.ENCODER).map(x => x.body.steps);
  for (let i = 0; i < 5; i++) ring.fire('wheel', { deltaY: -100 });
  ring.fire('keydown', { key: 'PageUp' }); ring.fire('keydown', { key: 'ArrowDown', repeat: true });
  await tick();
  assert.deepEqual(turns(), [1], 'one on its way');
  frees.shift()({}); await tick(); await tick();
  assert.deepEqual(turns(), [1, 13], 'the rest added up, as one');
  frees.shift()({}); await tick(); await tick();
  assert.deepEqual(turns(), [1, 13], 'nothing more once the input stopped');
});
test('a drag over the knob\'s cap gives up the cap\'s press: no hold starts, a started one is let go, no press after', () => {
  const acts = [], ring = mk('div'), cap = mk('button');
  new F.Knob((what, n) => acts.push(what + (n === undefined ? '' : ' ' + n))).bind(ring, cap);
  ring.fire('pointerdown', { target: cap, clientX: 50, clientY: 50 });
  ring.fire('pointermove', { target: cap, clientX: 50, clientY: 26 });
  assert.deepEqual(acts, ['drag', 'turn 2']);
  const due = [], sent = [], clock = { setTimeout(f) { due.push(f); return due.length; }, clearTimeout(t) { due[t - 1] = null; } };
  const pb = new S.PanelButtons((w, n) => sent.push(w + ' ' + n), clock), b = mk('button');
  pb.bind(b, 'KNOB', true);
  b.fire('pointerdown', {}); pb.cancel('KNOB'); due.forEach(f => f && f());
  assert.deepEqual(sent, [], 'a hold not started never starts');
  b.fire('pointerdown', {}); due[due.length - 1]();
  assert.deepEqual(sent, ['hold KNOB']);
  pb.cancel('KNOB'); b.fire('click', {});
  assert.deepEqual(sent, ['hold KNOB', 'release KNOB'], 'let go, and the click after is no press');
});
