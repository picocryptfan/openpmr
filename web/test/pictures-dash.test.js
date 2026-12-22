'use strict';
// The Pictures dashboard (web/pictures-ui.js with web/sstv-ui.js, web/wefax-ui.js and web/dash-line.js,
// docs/app-dashboard.md § 4) in a stand-in page against the demo radio: the tabs, an SSTV picture sent from the demo,
// the picture coming in as its rows arrive, the gallery with a picture each, and the fax boxes that say what the app
// doesn't do yet. No radio, no browser.
const test = require('node:test');
const assert = require('node:assert/strict');
const fs = require('node:fs');
const path = require('node:path');
const vm = require('node:vm');
const O = require('../oproto.js');
const SP = require('../spots.js');
const V = require('../sstv.js');
const W = require('../wefax.js');
const { Session } = require('../link.js');
const { DemoRadio, DemoTransport } = require('../demo.js');

const flush = () => new Promise(r => setImmediate(r));
const settle = async () => { for (let i = 0; i < 6; i++) { await flush(); await new Promise(r => setTimeout(r, 0)); } };
function page(store = {}) {
  const byId = {};
  const g2d = () => ({ fillRect() {}, drawImage() {}, putImageData() {}, getImageData: (x, y, w, h) => ({ data: new Uint8ClampedArray(w * h * 4) }),
    createImageData: (w, h) => ({ data: new Uint8ClampedArray(w * h * 4) }) });
  const el = tag => {
    const e = { tagName: tag, children: [], style: {}, attrs: {}, value: '', disabled: false, hidden: false, className: '', files: [],
      _t: '', width: 0, height: 0, clientWidth: 0, clientHeight: 0, ls: {},
      set textContent(t) { this._t = String(t); this.children = []; },
      get textContent() { return this._t + this.children.map(c => (typeof c === 'string' ? c : c.textContent)).join(''); },
      append(...c) { this.children.push(...c); },
      setAttribute(k, v) { this.attrs[k] = String(v); }, getAttribute(k) { return this.attrs[k]; },
      addEventListener(t, f) { (this.ls[t] = this.ls[t] || []).push(f); }, getContext: g2d };
    e.classList = { toggle(c, on) { const s = new Set(e.className.split(' ').filter(Boolean)); if (on === undefined ? !s.has(c) : on) s.add(c); else s.delete(c); e.className = [...s].join(' '); },
      contains: c => e.className.split(' ').includes(c) };
    return e;
  };
  const document = { getElementById: id => byId[id] || (byId[id] = el('x')), createElement: el, documentElement: {} };
  const $ = id => document.getElementById(id);
  $('sstv-mode').value = '2';   // Robot 36, as the page's select has it
  for (const [id, v] of [['wefax-lpm', '120'], ['wefax-ioc', '576'], ['wefax-slpm', '120'], ['wefax-sioc', '576']]) $(id).value = v;
  const window = { Oproto: O, OprotoSpots: SP, PmrSstv: V, PmrWefax: W,
    localStorage: { getItem: k => (k in store ? store[k] : null), setItem: (k, v) => { store[k] = String(v); } } };
  const ctx = vm.createContext({ window, document, localStorage: window.localStorage, getComputedStyle: () => ({ getPropertyValue: () => '#000000' }),
    setTimeout, clearTimeout, setInterval: () => 0, clearInterval() {}, requestAnimationFrame: f => setTimeout(f, 0),
    ImageData: class { constructor(d, w, h) { this.data = d; this.width = w; this.height = h; } },
    createImageBitmap: async () => ({ width: 640, height: 480 }) });
  for (const f of ['txstop.js', 'sstv-ui.js', 'wefax-ui.js', 'dash-line.js', 'pictures-ui.js']) vm.runInContext(fs.readFileSync(path.join(__dirname, '..', f), 'utf8'), ctx);   // dash-all: nav-stop's hub first
  return { $, window, store };
}

async function start(store) {
  const clock = { t: 1000 }, radio = new DemoRadio();
  const s = new Session(new DemoTransport({ radio, now: () => clock.t, auto: false }), { name: 'node test', now: () => clock.t });
  await s.open();
  s.askControl(); await flush(); radio.operatorAccept(); await flush();
  await s.setState({ mode: 1, rx_hz: 14230000, tx_hz: 14230000 }); await flush();
  const p = page(store);
  p.window.pmrViews.connected(s); await settle();
  const run = async ms => { for (let i = 0; i < ms / 10; i++) { clock.t += 10; radio.tick(clock.t); } await settle(); };
  return Object.assign(p, { radio, s, clock, run });
}

test('the tabs: SSTV, then Weather fax; kept in the browser; both panes show once a radio is connected', async () => {
  const p = await start();
  assert.deepEqual(p.$('pic-tabs').children.map(b => b._t), ['SSTV', 'Weather fax']);
  assert.equal(p.$('pic').getAttribute('data-mode'), 'sstv', 'SSTV first');
  p.$('pic-tabs').children[1].onclick();
  assert.equal(p.$('pic').getAttribute('data-mode'), 'wefax');
  assert.deepEqual(p.$('pic-tabs').children.map(b => b.getAttribute('aria-selected')), ['false', 'true']);
  assert.equal(p.store['pmr.pictures.mode'], 'wefax');
  assert.equal(page(p.store).$('pic').getAttribute('data-mode'), 'wefax', 'a reload opens the tab left open');
  assert.equal(p.$('sstv').hidden, false); assert.equal(p.$('wefax').hidden, false);
  assert.equal(p.$('pic-f').textContent, '14.230.000', 'the radio line has the dial');
});

test('send from the demo: the picture fitted, armed, sent row by row; it comes back in, then goes to the gallery', async () => {
  const p = await start();
  p.$('sstv-file').files = [{ name: 'test.png' }];
  await p.$('sstv-file').onchange(); await settle();
  assert.equal(p.$('sstv-arm').disabled, false, 'a picture and control: Arm is on');
  assert.equal(p.$('sstv-tx').width, 320); assert.equal(p.$('sstv-tx').height, 240, 'fitted to Robot 36');
  await p.$('sstv-arm').onclick(); await settle();
  assert.match(p.$('sstv-tx-state').textContent, /^SSTV send armed: Robot 36, row 0/);
  await p.run(1000);
  assert.match(p.$('sstv-tx-state').textContent, /^SSTV send sending: Robot 36, row \d+/);
  assert.match(p.$('sstv-rx-state').textContent, /^Robot 36, \d+ of 240 rows\.$/, 'the picture coming in');
  assert.equal(p.$('sstv-save').disabled, false);
  await p.run(5000);
  assert.match(p.$('sstv-tx-state').textContent, /^SSTV send done: Robot 36, row 240, \d+ late\. Unkey the radio\.$/);
  assert.equal(p.$('sstv-rx-state').textContent, 'Robot 36, 240 of 240 rows.');
  p.window.pmrViews.closed(); await settle();
  const g = p.$('sstv-saved').children;
  assert.equal(g.length, 1, 'kept in the gallery');
  assert.equal(g[0].children[0].tagName, 'canvas', 'with the picture itself');
  assert.equal(g[0].children[0].getAttribute('aria-label'), 'Robot 36 picture');
  assert.match(g[0].children[1].textContent, /, Robot 36, 240 of 240 rows $/);
  assert.deepEqual([g[0].children[2].textContent, g[0].children[4].textContent], ['PNG', 'Delete']);
});

test('the page: each pane has the picture coming in, the gallery and send; fax says what the app lacks', () => {
  const html = fs.readFileSync(path.join(__dirname, '..', 'index.html'), 'utf8');
  const view = html.slice(html.indexOf('<div class="view" data-view="digital/pictures"'));
  let at = -1;
  for (const id of ['pic', 'pic-rline', 'pic-tabs', 'sstv', 'sstv-rx', 'sstv-saved', 'sstv-arm', 'sstv-tx-state', 'wefax', 'wefax-rx', 'wefax-gallery', 'wefax-list',
    'wefax-send-none', 'pic-off', 'pic-wf']) {
    const i = view.indexOf('id="' + id + '"');
    assert.ok(i > at, id + ' in order in the Pictures view'); at = i;
    assert.equal(html.split('id="' + id + '"').length, 2, id + ' once');
  }
  assert.equal((view.slice(0, view.indexOf('id="pic-off"')).match(/class="picd-box picd-(in|gal|send)"/g) || []).length, 6, 'three boxes a pane');
  assert.match(view, /This app keeps no charts yet: Save as PNG keeps the one coming in\./);
  assert.match(view, /This app can’t send weather fax yet\./);
});
