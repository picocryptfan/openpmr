'use strict';
// The Text modes dashboard (web/text-ui.js with web/decoders-ui.js, docs/app-dashboard.md § 4) in a stand-in page
// against the demo radio: the mode switch, the text newest at the foot, the decoder's state line, the macros filling
// the send line, and APRS's station list from the demo. No radio, no browser.
const test = require('node:test');
const assert = require('node:assert/strict');
const fs = require('node:fs');
const path = require('node:path');
const vm = require('node:vm');
const O = require('../oproto.js');
const F = require('../ft8.js');
const D = require('../decoders.js');
const SP = require('../spots.js');
const { Session } = require('../link.js');
const { DemoRadio, DemoTransport } = require('../demo.js');

const flush = () => new Promise(r => setImmediate(r));
const settle = async () => { for (let i = 0; i < 4; i++) { await flush(); await new Promise(r => setTimeout(r, 0)); } };
function page() {
  const byId = {}, store = {};
  const el = tag => {
    const e = { tagName: tag, children: [], style: {}, dataset: {}, attrs: {}, value: '', checked: false, disabled: false, hidden: false, className: '',
      _t: '', scrollTop: 0, scrollHeight: 500, clientHeight: 0, clientWidth: 0, maxLength: -1, ls: {},
      set textContent(t) { this._t = String(t); this.children = []; },
      get textContent() { return this._t + this.children.map(c => (typeof c === 'string' ? c : c.textContent)).join(''); },
      append(...c) { this.children.push(...c); }, replaceChildren(...c) { this._t = ''; this.children = c; },
      setAttribute(k, v) { this.attrs[k] = String(v); }, getAttribute(k) { return this.attrs[k]; },
      addEventListener(t, f) { (this.ls[t] = this.ls[t] || []).push(f); } };
    e.classList = { toggle(c, on) { const s = new Set(e.className.split(' ').filter(Boolean)); if (on === undefined ? !s.has(c) : on) s.add(c); else s.delete(c); e.className = [...s].join(' '); },
      remove(c) { this.toggle(c, false); }, contains: c => e.className.split(' ').includes(c) };
    return e;
  };
  const document = { getElementById: id => byId[id] || (byId[id] = el('x')), createElement: el, documentElement: {} };
  document.getElementById('kbd-text').maxLength = 126;
  document.getElementById('dec').hidden = true;
  const window = { Oproto: O, OprotoFt8: F, OprotoDecoders: D, OprotoSpots: SP, PmrLists: require('../lists.js'), location: { hash: '' },
    localStorage: { getItem: k => (k in store ? store[k] : null), setItem: (k, v) => { store[k] = String(v); } } };
  const ctx = vm.createContext({ window, document, localStorage: window.localStorage, getComputedStyle: () => ({ getPropertyValue: () => '#000000' }),
    setTimeout, clearTimeout });
  for (const f of ['txstop.js', 'decoders-ui.js', 'text-ui.js']) vm.runInContext(fs.readFileSync(path.join(__dirname, '..', f), 'utf8'), ctx);   // dash-all: nav-stop's hub first
  const $ = id => document.getElementById(id);
  return { $, window, store };
}
const tab = (p, name) => p.$('txt-modes').children.find(b => b._t === name);
const pick = async (p, v) => { const e = p.$('dec-mode'); e.value = v; await e.onchange(); for (const f of e.ls.change || []) f(); await settle(); };
const click = async (p, name) => { tab(p, name).onclick(); await settle(); };

async function start() {
  const clock = { t: 1000 }, radio = new DemoRadio();
  const s = new Session(new DemoTransport({ radio, now: () => clock.t, auto: false }), { name: 'node test', now: () => clock.t });
  await s.open();
  s.askControl(); await flush(); radio.operatorAccept(); await flush();
  await F.setStation(s, 'X1DEMO', 'FN00'); await flush();
  await s.setState({ mode: 1, rx_hz: 7040000, tx_hz: 7040000 }); await flush();
  const p = page();
  p.window.pmrViews.connected(s); await settle();
  const run = async ms => { for (let i = 0; i < ms / 10; i++) { clock.t += 10; radio.tick(clock.t); } await settle(); };
  return Object.assign(p, { radio, s, clock, run });
}

test('the mode switch: the nine modes in order, one selected, the pane and the macros follow it, kept in the browser', async () => {
  const p = await start();
  assert.deepEqual(p.$('txt-modes').children.map(b => b._t), ['RTTY', 'PSK', 'Olivia', 'Contestia', 'NBEMS', 'NavTex', 'DSC', 'Hell', 'APRS']);
  assert.equal(p.$('txt').getAttribute('data-mode'), 'rtty', 'RTTY first');
  await click(p, 'APRS');
  assert.equal(p.$('txt').getAttribute('data-mode'), 'aprs');
  assert.deepEqual(p.$('txt-modes').children.filter(b => b.getAttribute('aria-selected') === 'true').map(b => b._t), ['APRS']);
  assert.equal(p.$('txt-macros').hidden, true, 'APRS is receive only here: no macros');
  assert.equal(p.store['pmr.text.mode'], 'aprs');
  await click(p, 'Olivia');
  assert.equal(p.$('txt-macros').hidden, false);
  assert.match(p.$('txt-f').textContent, /^7\.040\.000$/, 'the radio line: the dial');
  assert.equal(p.$('txt-band').textContent, '40 m');
  assert.match(p.$('txt-meter').textContent, /^Signal /);
});

test('text newest at the foot: RTTY text and the decoder records, oldest first, scrolled to the newest', async () => {
  const p = await start();
  p.radio.push(O.T.TEXT, { source: 2, flags: 1, text: 'FIRST LINE' }); p.radio.push(O.T.TEXT, { source: 2, flags: 1, text: 'SECOND LINE' });
  await settle();
  assert.match(p.$('kbd-rtty').textContent, /FIRST LINE\nSECOND LINE\n$/);
  assert.equal(p.$('kbd-rtty').scrollTop, p.$('kbd-rtty').scrollHeight, 'scrolled to the foot');
  await pick(p, '5');
  await p.run(45000);
  const recs = p.$('dec-list').children.filter(d => d.getAttribute('data-type') === 'packet');
  assert.ok(recs.length >= 2, 'two packets at least: ' + recs.length);
  const n = d => Number(/station (\d+)/.exec(d.children[1]._t)[1]);
  assert.ok(n(recs[0]) < n(recs[recs.length - 1]), 'the oldest first, the newest at the foot');
  assert.equal(p.$('dec-list').scrollTop, p.$('dec-list').scrollHeight);
});

test('the decoder state line: what each mode reports, what the radio does not send, and the decoder to pick', async () => {
  const p = await start();
  assert.match(p.$('txt-state').textContent, /^RTTY from the radio's decoder · send queue empty · speed, SNR, AFC and squelch: not sent by the radio yet\.$/);
  await click(p, 'NavTex');
  assert.equal(p.$('dec').hidden, false, 'the demo has the DECODER setting');
  assert.match(p.$('txt-state').textContent, /The radio's decoder: .* · 0 records · set Decoder to NavTex to receive it · speed, SNR, AFC and squelch: not sent/);
  await pick(p, '1');
  assert.doesNotMatch(p.$('txt-state').textContent, /set Decoder/, 'NavTex on: nothing to pick');
  await click(p, 'DSC');
  assert.match(p.$('txt-state').textContent, /set Decoder to DSC HF or DSC VHF/);
  p.window.pmrViews.closed(); await settle();
  assert.equal(p.$('txt-state').textContent, 'DSC: not connected.');
});

test('macros fill the send line of the mode shown, with My call from the radio and To; nothing is sent', async () => {
  const p = await start();
  assert.equal(p.$('txt-me').value, 'X1DEMO', 'My call from the radio\'s station');
  const sent = []; const req = p.s.request.bind(p.s); p.s.request = (t, ...a) => { sent.push(t); return req(t, ...a); };
  const mac = name => p.$('txt-mac').children.find(b => b._t === name).onclick();
  mac('CQ');
  assert.equal(p.$('kbd-text').value, 'CQ CQ CQ DE X1DEMO X1DEMO X1DEMO K');
  assert.equal(mac('73'), false, 'To is empty: refused');
  assert.match(p.$('txt-state').textContent, /Type the call in To first/);
  p.$('txt-call').value = 'x2abc';
  mac('73');
  assert.equal(p.$('kbd-text').value, 'CQ CQ CQ DE X1DEMO X1DEMO X1DEMO K X2ABC DE X1DEMO 73 SK');
  await click(p, 'Olivia');
  mac('Answer');
  assert.equal(p.$('olivia-text').value, 'X2ABC DE X1DEMO ');
  assert.equal(sent.filter(t => t === O.T.TEXT_SEND).length, 0, 'a macro never sends');
  p.$('kbd-text').value = 'x'.repeat(120); await click(p, 'PSK'); mac('CQ');
  assert.equal(p.$('kbd-text').value.length, 126, 'cut at the line\'s length');
});

test('APRS adds the station list, filled from the demo\'s packets', async () => {
  const p = await start();
  await click(p, 'APRS');
  await pick(p, '5');
  await p.run(25000);
  assert.match(p.$('txt-state').textContent, /[1-9]\d* records?/);
  const tb = p.$('dec-stations').children[0];
  assert.equal(tb.tagName, 'table');
  assert.equal(tb.children[0].children[0]._t, 'Station');
  assert.ok(tb.children.slice(1).some(tr => tr.children[0]._t === 'X1DEMO-9'), 'the demo\'s made-up station');
});
