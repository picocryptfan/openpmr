'use strict';
// The CW dashboard (web/cw-ui.js with web/dash-line.js, docs/app-dashboard.md § 4) in a stand-in page against the demo
// radio: the tabs, the decoded text and the radio's send queue, the presets queueing their text for the keyer at once,
// Next serial moving on when a preset's {NR} went in, the keyer's speed beside the page's, and the Koch tab.
// No radio, no browser. app.js isn't loaded: the test stands in for its hooks (pmrCwQueue, pmrCwSlots) as app.js does.
const test = require('node:test');
const assert = require('node:assert/strict');
const fs = require('node:fs');
const path = require('node:path');
const vm = require('node:vm');
const O = require('../oproto.js');
const Cw = require('../cw.js');
const SP = require('../spots.js');
const { Session } = require('../link.js');
const { DemoRadio, DemoTransport } = require('../demo.js');

const flush = () => new Promise(r => setImmediate(r));
const settle = async () => { for (let i = 0; i < 6; i++) { await flush(); await new Promise(r => setTimeout(r, 0)); } };
function page(store = {}) {
  const byId = {};
  const el = tag => {
    const e = { tagName: tag, children: [], style: {}, attrs: {}, value: '', disabled: false, hidden: false, className: '', title: '',
      _t: '', scrollTop: 0, scrollHeight: 500, clientHeight: 0, clientWidth: 0, maxLength: -1, ls: {}, focused: 0,
      set textContent(t) { this._t = String(t); this.children = []; },
      get textContent() { return this._t + this.children.map(c => (typeof c === 'string' ? c : c.textContent)).join(''); },
      append(...c) { this.children.push(...c); },
      setAttribute(k, v) { this.attrs[k] = String(v); }, getAttribute(k) { return this.attrs[k]; },
      addEventListener(t, f) { (this.ls[t] = this.ls[t] || []).push(f); },
      dispatchEvent(ev) { for (const f of this.ls[ev.type] || []) f(ev); return true; }, focus() { this.focused++; } };
    e.classList = { toggle(c, on) { const s = new Set(e.className.split(' ').filter(Boolean)); if (on === undefined ? !s.has(c) : on) s.add(c); else s.delete(c); e.className = [...s].join(' '); },
      contains: c => e.className.split(' ').includes(c) };
    return e;
  };
  const document = { getElementById: id => byId[id] || (byId[id] = el('x')), createElement: el, documentElement: {} };
  const $ = id => document.getElementById(id);
  // the values app.js puts in from its saved CW settings (its defaults)
  for (const [id, v] of [['cw-call', ''], ['cw-grid', ''], ['cw-nr', '1'], ['cw-wpm', '20'], ['cw-eff', '0'], ['cw-tone', '600']]) $(id).value = v;
  $('cw-text').maxLength = 200;
  const window = { Oproto: O, OprotoCw: Cw, OprotoSpots: SP,
    localStorage: { getItem: k => (k in store ? store[k] : null), setItem: (k, v) => { store[k] = String(v); } } };
  const ctx = vm.createContext({ window, document, getComputedStyle: () => ({ getPropertyValue: () => '#000000' }), setTimeout, clearTimeout,
    Event: class { constructor(type) { this.type = type; } } });
  for (const f of ['dash-line.js', 'cw-ui.js']) vm.runInContext(fs.readFileSync(path.join(__dirname, '..', f), 'utf8'), ctx);
  return { $, window, store };
}
// app.js's pmrCwQueue, as far as the presets need it: control and text first, then the radio's keyer gets the text
function queueVia(p) {
  p.queued = [];
  p.window.pmrCwQueue = t => { if (!p.s.access || p.s.access !== O.Access.CONTROL) return false; p.queued.push(t); return p.s.textSend(t, 1); };
}
const names = e => e.children.map(b => b._t);
const change = (p, id, v) => { p.$(id).value = v; p.$(id).dispatchEvent({ type: 'change' }); };

async function start(store) {
  const clock = { t: 1000 }, radio = new DemoRadio();
  const s = new Session(new DemoTransport({ radio, now: () => clock.t, auto: false }), { name: 'node test', now: () => clock.t });
  await s.open();
  s.askControl(); await flush(); radio.operatorAccept(); await flush();
  await s.setState({ mode: 3, rx_hz: 7030000, tx_hz: 7030000 }); await flush();
  await s.subscribe(O.Stream.TEXT, 1, 0); await flush();   // as app.js does
  const p = page(store);
  queueVia(p);
  p.window.pmrViews.connected(s); await settle();
  const run = async ms => { for (let i = 0; i < ms / 10; i++) { clock.t += 10; radio.tick(clock.t); } await settle(); };
  return Object.assign(p, { radio, s, clock, run });
}

test('the tabs: CW, then Koch practice; the choice is kept in the browser and comes back', async () => {
  const p = await start();
  assert.deepEqual(names(p.$('cwd-tabs')), ['CW', 'Koch practice']);
  assert.equal(p.$('cwd').getAttribute('data-tab'), 'cw', 'CW first');
  p.$('cwd-tabs').children[1].onclick();
  assert.equal(p.$('cwd').getAttribute('data-tab'), 'koch');
  assert.deepEqual(p.$('cwd-tabs').children.map(b => b.getAttribute('aria-selected')), ['false', 'true']);
  assert.equal(p.store['pmr.cw.tab'], 'koch');
  const again = page(p.store);
  assert.equal(again.$('cwd').getAttribute('data-tab'), 'koch', 'a reload opens the tab left open');
  assert.equal(p.$('cwd-f').textContent, '7.030.000', 'the radio line has the dial');
});

test('CW text and the send queue: the decoder\'s text lands at the foot; the state line follows the radio\'s queue', async () => {
  const p = await start();
  assert.match(p.$('cwd-state').textContent, /^Text from the radio's CW decoder · the radio's keyer 20 wpm, nothing queued on the radio · .*not sent by the radio yet\.$/);
  p.s.textSend('CQ TEST ', 1); await settle();
  assert.match(p.$('cwd-state').textContent, /the radio's keyer 20 wpm, 8 characters queued on the radio/);
  await p.run(8000);
  assert.match(p.$('cw-rx').textContent, /CQ TEST/, 'the demo echoes what it keys as the decoder\'s text');
  assert.equal(p.$('cw-rx').scrollTop, p.$('cw-rx').scrollHeight, 'the newest at the foot');
  assert.match(p.$('cwd-state').textContent, /nothing queued on the radio/);
  const was = p.$('cw-rx').textContent;
  p.window.pmrViews.closed();
  assert.equal(p.$('cwd-state').textContent, 'CW: not connected.');
  assert.equal(p.$('cw-rx').textContent, was, 'closing keeps the text');
});

test('presets: the radio\'s A-CALL slots; a press queues the text for the keyer at once, as before', async () => {
  const p = await start();
  const b = p.$('cw-presets').children;
  assert.equal(b.length, 8);
  assert.equal(b[0].textContent, '1: CQ CQ DE {CALL} {CALL} K', 'the demo\'s slot 1');
  assert.deepEqual(b.slice(1).map(x => [x.textContent, x.disabled]), [2, 3, 4, 5, 6, 7, 8].map(n => [n + ': empty', true]));
  assert.equal(b[0].disabled, false, 'with control and a slot text, a press is allowed');
  assert.equal(await p.window.pmrCw.fill(0), false, 'no call yet');
  assert.match(p.$('cw-why').textContent, /^Set your callsign under Keyer first/);
  assert.deepEqual(p.queued, []);
  p.$('cw-call').value = 'x1demo';
  p.$('cw-text').value = 'TU';
  assert.equal(await p.window.pmrCw.fill(0), true);
  assert.deepEqual(p.queued, ['CQ CQ DE X1DEMO X1DEMO K'], 'queued as it stands, at once');
  assert.equal(p.$('cw-text').value, 'TU', 'the send line is left alone');
  assert.equal(p.$('cw-why').textContent, 'Queued: CQ CQ DE X1DEMO X1DEMO K');
  await p.run(30000);
  assert.match(p.$('cw-rx').textContent, /CQ CQ DE X1DEMO X1DEMO K/, 'the radio\'s keyer sent it');
});

test('presets: the queue says no (no control, no text): nothing queued, the serial stays; buttons follow control', async () => {
  const p = await start();
  await Cw.writeSlot(p.s, O.T, 1, 'NR {NR}'); await p.window.pmrCwSlots(); await settle();
  p.window.pmrCwQueue = () => { p.$('cw-why').textContent = 'Ask for control first: sending CW transmits.'; return false; };
  assert.equal(await p.window.pmrCw.fill(1), false);
  assert.equal(p.$('cw-nr').value, '1', 'a refused press leaves the serial');
  assert.match(p.$('cw-why').textContent, /^Ask for control first/);
  p.s.access = O.Access.VIEW;   // control lost: app.js's cwEnable calls pmrCwDraw
  p.window.pmrCwDraw();
  assert.ok(p.$('cw-presets').children.every(x => x.disabled), 'no control: every preset is off');
});

test('presets: a Stop while the slot is still being read: nothing is queued, however many presses', async () => {
  const { Hub } = require('../txstop.js'), hub = new Hub({ timer: null }), p = await start();
  p.$('cw-call').value = 'X1DEMO'; p.$('cw-grid').value = 'FN00';
  hub.link = () => p.s;
  const two = [p.window.pmrCw.fill(0), p.window.pmrCw.fill(0)];
  hub.stop();
  assert.deepEqual(await Promise.all(two), [false, false]);
  assert.deepEqual(p.queued, []);
  assert.equal(await p.window.pmrCw.fill(0), true, 'a press after the Stop sends');
});

test('Next serial moves on as a preset with {NR} is queued', async () => {
  const p = await start();
  let saved = 0;
  p.$('cw-nr').addEventListener('change', () => { saved++; });   // app.js keeps it on change
  await Cw.writeSlot(p.s, O.T, 1, 'NR {NR}'); await p.window.pmrCwSlots(); await settle();
  assert.equal(p.$('cw-presets').children[1].textContent, '2: NR {NR}', 'read again after a save');
  assert.equal(await p.window.pmrCw.fill(1), true);
  assert.deepEqual(p.queued, ['NR 001']);
  assert.equal(p.$('cw-nr').value, '2'); assert.equal(saved, 1);
  assert.equal(await p.window.pmrCw.fill(1), true);
  assert.deepEqual(p.queued, ['NR 001', 'NR 002']);
  assert.equal(p.$('cw-nr').value, '3');
  await Cw.writeSlot(p.s, O.T, 2, 'TU'); await p.window.pmrCwSlots(); await settle();
  assert.equal(await p.window.pmrCw.fill(2), true);
  assert.equal(p.$('cw-nr').value, '3', 'a line with no serial leaves it');
});

test('the keyer: the radio\'s speed beside the page\'s, and what to set when they differ', async () => {
  const p = await start();
  assert.equal(p.$('cw-keyer').textContent, "The radio's keyer: 20 wpm. The page paces at the same speed.");
  change(p, 'cw-wpm', '25'); change(p, 'cw-eff', '15');
  assert.equal(p.$('cw-keyer').textContent, "The radio's keyer: 20 wpm. The page paces the queue at 25 wpm, spaced to 15. Set Speed to 20 to match.");
  p.radio.cwWpm = 30; p.s.send(O.T.TEXT_STATE_GET, { target: 1 }); await settle();
  assert.match(p.$('cw-keyer').textContent, /^The radio's keyer: 30 wpm\. .* Set Speed to 30 to match\.$/);
  p.window.pmrViews.closed();
  assert.equal(p.$('cw-keyer').textContent, 'The page paces the queue at 25 wpm, spaced to 15.');
});

test('the Koch tab: runs with no radio, at the page\'s speed, spacing and sidetone', async () => {
  const p = page();
  p.window.pmrCw.setTab('koch');
  assert.equal(p.$('cwd-state').textContent, 'Koch practice runs in this browser, no radio needed. It plays at 20 wpm, sidetone 600 Hz: set them under Keyer on the CW tab.');
  change(p, 'cw-wpm', '18'); change(p, 'cw-eff', '10'); change(p, 'cw-tone', '650');
  assert.equal(p.$('cwd-state').textContent, 'Koch practice runs in this browser, no radio needed. It plays at 18 wpm, spaced to 10, sidetone 650 Hz: set them under Keyer on the CW tab.');
});

test('the page: the CW view holds the dashboard with today\'s ids, the presets\' text says a press queues', () => {
  const html = fs.readFileSync(path.join(__dirname, '..', 'index.html'), 'utf8');
  const view = html.slice(html.indexOf('<div class="view" data-view="operate/cw"'), html.indexOf('<div class="view" data-view="operate/spots"'));
  let at = -1;
  for (const id of ['cwd', 'cwd-rline', 'cwd-tabs', 'cwd-state', 'cw', 'cw-rx', 'cw-form', 'cw-queue', 'cw-side', 'cw-presets', 'cw-slot-save', 'cw-keyer',
    'cw-wpm', 'cw-eff', 'cw-tone', 'koch', 'koch-lesson', 'koch-play', 'koch-grade', 'cwd-wf']) {
    const i = view.indexOf('id="' + id + '"');
    assert.ok(i > at, id + ' in order in the CW view'); at = i;
    assert.equal(html.split('id="' + id + '"').length, 2, id + ' once');
  }
  assert.match(view, /A press queues its text for the radio’s keyer, like Send/);
  assert.ok(html.indexOf('src="app.js"') < html.indexOf('src="dash-line.js"') && html.indexOf('src="dash-line.js"') < html.indexOf('src="cw-ui.js"'));
});
