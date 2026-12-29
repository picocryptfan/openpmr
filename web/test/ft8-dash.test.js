'use strict';
// The FT8 and FT4 dashboard (web/ft8-ui.js, docs/app-dashboard.md § 4) in a stand-in page against the demo radio:
// each box fills from the demo's decodes, calls to you are marked, Tx1-Tx6 with Next and Now, your sends in red in RX
// frequency, the waterfall cut to 0-3000 Hz. No radio, no browser.
const test = require('node:test');
const assert = require('node:assert/strict');
const fs = require('node:fs');
const path = require('node:path');
const vm = require('node:vm');
const O = require('../oproto.js');
const F = require('../ft8.js');
const { Session } = require('../link.js');
const { DemoRadio, DemoTransport } = require('../demo.js');

const flush = () => new Promise(r => setImmediate(r));
function page() {
  const byId = {}, puts = [];
  const el = tag => {
    const e = { tagName: tag, children: [], style: {}, dataset: {}, attrs: {}, value: '', checked: false, disabled: false, hidden: false, className: '',
      _t: '', scrollTop: 0, scrollHeight: 0, clientHeight: 0, clientWidth: 0,
      set textContent(t) { this._t = String(t); this.children = []; },
      get textContent() { return this._t + this.children.map(c => (typeof c === 'string' ? c : c.textContent)).join(''); },
      append(...c) { this.children.push(...c); }, setAttribute(k, v) { this.attrs[k] = String(v); }, getAttribute(k) { return this.attrs[k]; },
      getBoundingClientRect: () => ({ left: 0, width: 300 }) };
    e.classList = { toggle(c, on) { const s = new Set(e.className.split(' ').filter(Boolean)); if (on === undefined ? !s.has(c) : on) s.add(c); else s.delete(c); e.className = [...s].join(' '); },
      remove(c) { this.toggle(c, false); }, contains: c => e.className.split(' ').includes(c) };
    return e;
  };
  const getContext = () => ({ drawImage() {}, fillRect() {}, setTransform() {}, createImageData: (w, h) => ({ data: new Uint8ClampedArray(w * h * 4) }), putImageData: d => puts.push(d) });
  const document = { getElementById: id => byId[id] || (byId[id] = el('x')), createElement: t => Object.assign(el(t), { getContext }), documentElement: {} };
  const cv = document.getElementById('ft8-wf');
  Object.assign(cv, { clientWidth: 300, clientHeight: 40, width: 0, height: 0,
    getContext });
  document.getElementById('ft8-auto').checked = true;
  document.getElementById('ft8-hz').value = '1500'; document.getElementById('ft8-parity').value = '0';
  const window = { Oproto: O, OprotoFt8: F, location: { hash: '' }, logged: [] };
  window.pmrLog = { fromSpot: s => window.logged.push(s) };
  const ctx = vm.createContext({ window, document, getComputedStyle: () => ({ getPropertyValue: n => (n === '--paper' ? '#000000' : '#ffffff') }),
    setTimeout, clearTimeout });
  for (const f of ['txstop.js', 'look.js', 'fall.js', 'lists.js', 'ft8-ui.js']) vm.runInContext(fs.readFileSync(path.join(__dirname, '..', f), 'utf8'), ctx);   // dash-all: nav-stop's hub first
  const $ = id => document.getElementById(id);
  const rows = id => $(id).children.map(li => li.children[0]).filter(Boolean);   // the buttons; period lines have none
  return { $, rows, window, puts };
}
const cls = (b, c) => b.className.split(' ').includes(c);
const msgOf = b => b.dataset.text;   // the whole message; on the screen the mark stands for CQ and for your own call

async function start() {
  const clock = { t: 1000 }, radio = new DemoRadio();
  const s = new Session(new DemoTransport({ radio, now: () => clock.t, auto: false }), { name: 'node test', now: () => clock.t });
  await s.open();
  s.askControl(); await flush(); radio.operatorAccept(); await flush();
  if (!(s.state && (s.state.mode === 1 || s.state.mode === 7))) await s.setState({ mode: 1 });
  const p = page();
  p.window.pmrViews.connected(s); await flush();
  const lists = [];
  s.on('ft8list', f => lists.push(f));
  p.$('ft8-call').value = 'X1DEMO'; p.$('ft8-grid').value = 'FN00';
  p.$('ft8-station-set').onclick(); await flush(); await flush();
  p.$('ft8-mode').value = '1'; p.$('ft8-mode').onchange(); await flush(); await flush();
  const slots = async n => { for (let i = 0; i < n * 1500; i++) { clock.t += 10; radio.tick(clock.t); } await flush(); };
  return Object.assign(p, { radio, s, clock, lists, slots });
}

// cat-b9: STATE's mode by STATE's own list, not the Mode key's, where 3 is AM and 4 FM
test('the radio line names CW reverse and AM', async () => {
  const p = await start();
  for (const [mode, name] of [[3, /^CW-R/], [4, /^AM/], [5, /^FM/]]) {
    await p.s.setState({ mode }); await flush(); await flush();
    assert.match(p.$('ft8-rmode').textContent, name);
  }
});

test('each box fills from the demo\'s decodes; CQs and calls to you are marked', async () => {
  const p = await start();
  assert.match(p.$('ft8-station').textContent, /X1DEMO in FN00/);
  assert.equal(p.$('ft8-tx-6').value, 'CQ X1DEMO FN00', 'Tx6 from the station');
  let me = [];
  for (let k = 0; k < 30 && !me.length; k++) { await p.slots(1); me = p.rows('ft8-act').filter(b => cls(b, 'me')); }
  assert.ok(me.length, 'a call to you within 30 slots');
  const lines = p.lists.flatMap(f => f.lines), act = p.rows('ft8-act');
  assert.equal(act.length, lines.length, 'Band activity: every decode');
  const full = [...new Set(p.lists.filter(f => f.lines.length).map(f => f.slot))], newest = p.lists.filter(f => f.slot === full[full.length - 1]).flatMap(f => f.lines);
  assert.equal(p.$('ft8-act').children.filter(li => li.className === 'part').length, full.length - 1, 'a line between the periods');
  assert.deepEqual(act.slice(0, newest.length).map(msgOf), newest.map(l => l.text), 'the newest period on top');
  for (const b of act) if (cls(b, 'cq')) assert.equal('CQ ' + b.children[4].children.map(c => c.textContent).join(' ').replace(/^CQ ?/, ''), msgOf(b), 'the mark and the words are the message');
  for (const b of act) {
    assert.equal(cls(b, 'cq'), /^CQ /.test(msgOf(b)), 'CQ lines marked: ' + msgOf(b));
    assert.equal(cls(b, 'me'), /^X1DEMO /.test(msgOf(b)), 'calls to you marked: ' + msgOf(b));
    if (cls(b, 'me')) assert.equal(b.children[4].children[0].textContent, 'to you', 'said in words too');
  }
  // beside the list: with the station that called you, only what is between you; the other key shows the RX offset
  const dx = p.$('ft8-dx').value, both = p.rows('ft8-rx').map(msgOf);
  assert.ok(both.length && both.every(t => t.split(' ').includes(dx)), 'with the station: ' + both.join(' | '));
  assert.equal(p.$('ft8-who').textContent, dx);
  p.$('ft8-side-hz').onclick();
  const rx = p.rows('ft8-rx'), want = lines.filter(l => Math.abs(l.hz - 1500) <= 50 || /^X1DEMO /.test(l.text));
  assert.deepEqual(rx.map(msgOf), want.map(l => l.text), 'RX frequency: the RX offset and calls to you');
  assert.match(p.$('ft8-rx-what').textContent, /^1500 Hz and calls to X1DEMO$/);
  assert.match(p.$('ft8-f').textContent, /^\d+\.\d{3}\.\d{3}$/);
  assert.notEqual(p.$('ft8-slot-p').textContent, 'Not decoding');
  // the auto sequence follows a reply to you: the DX and Next from it
  const last = me[me.length - 1], call = msgOf(last).split(' ')[1];
  assert.equal(p.$('ft8-dx').value, call);
  p.$('ft8-clear').onclick();
  assert.equal(p.rows('ft8-act').length + p.rows('ft8-rx').length, 0, 'cleared');
  await p.s.close();
});

test('Tx1-Tx6 from a tapped decode; Next and Now; Enable TX; your sends red in RX frequency', async () => {
  const p = await start();
  let cq;
  for (let k = 0; k < 30 && !cq; k++) { await p.slots(1); cq = p.rows('ft8-act').find(b => cls(b, 'cq') && !/X1DEMO/.test(msgOf(b))); }
  assert.ok(cq, 'a CQ within 30 slots');
  const w = msgOf(cq).split(' '), dx = w.length > 3 ? w[2] : w[1], grid = w[w.length - 1], hz = +cq.children[3]._t, snr = +cq.children[1]._t.replace('\u2212', '-');
  p.$('ft8-auto').checked = false;   // a tap fills the messages only
  cq.onclick(); await flush();
  assert.equal(p.radio.txPlan, null, 'nothing sent by a tap without Auto sequence');
  const r = (snr < 0 ? '-' : '+') + String(Math.abs(snr)).padStart(2, '0');
  assert.deepEqual([1, 2, 3, 4, 5, 6].map(i => p.$('ft8-tx-' + i).value),
    [dx + ' X1DEMO FN00', dx + ' X1DEMO ' + r, dx + ' X1DEMO R' + r, dx + ' X1DEMO RR73', dx + ' X1DEMO 73', 'CQ X1DEMO FN00']);
  assert.deepEqual([p.$('ft8-dx').value, p.$('ft8-dxgrid').value], [dx, grid]);
  assert.ok(p.$('ft8-next-1').checked && !p.$('ft8-next-6').checked, 'Next is Tx1');
  assert.equal(p.$('ft8-hz').value, String(Math.round(hz / 10) * 10), 'TX follows unless held');
  assert.equal(p.$('ft8-offsets').textContent, 'RX ' + hz + ' Hz, TX ' + p.$('ft8-hz').value + ' Hz');
  // Now: that message once
  p.$('ft8-now-5').onclick(); await flush();
  assert.equal(p.radio.txPlan.plan[0][1], dx + ' X1DEMO 73');
  assert.ok(p.$('ft8-next-5').checked, 'Now makes it Next');
  assert.equal(p.$('ft8-enable').getAttribute('aria-pressed'), 'true');
  let sent = [];
  for (let k = 0; k < 4 && !sent.length; k++) { await p.slots(1); sent = p.rows('ft8-rx').filter(b => cls(b, 'sent')); }
  assert.equal(sent.length, 1, 'your send in RX frequency');
  assert.deepEqual([msgOf(sent[0]), sent[0].children[1]._t], [dx + ' X1DEMO 73', 'sent']);
  p.$('ft8-enable').onclick(); await flush();
  assert.match(p.$('ft8-tx').textContent, /Already sending|Not sending/);
  p.window.pmrTxStop.stop(); await flush();
  assert.equal(p.radio.txPlan, null);
  // Next, then Enable TX: without Auto sequence that message once; with it Tx6 calls CQ and Tx1 answers the DX
  p.$('ft8-next-3').checked = true; p.$('ft8-next-3').onchange();
  p.$('ft8-enable').onclick(); await flush();
  assert.deepEqual([p.radio.txPlan.plan.length, p.radio.txPlan.plan[0][1]], [1, dx + ' X1DEMO R' + r]);
  p.window.pmrTxStop.stop(); await flush();
  p.$('ft8-auto').checked = true;
  p.$('ft8-next-6').checked = true; p.$('ft8-next-6').onchange();
  p.$('ft8-enable').onclick(); await flush();
  assert.equal(p.radio.txPlan.plan[0][1], 'CQ X1DEMO FN00', 'CQ run');
  p.window.pmrTxStop.stop(); await flush();
  cq.onclick(); await flush();   // question 39: with Auto sequence too, a tap on a CQ only fills in the call and reply
  assert.equal(p.radio.txPlan, null, 'nothing sent by a tap, Auto sequence or not');
  assert.ok(p.$('ft8-next-1').checked, 'Next is Tx1, the reply');
  p.$('ft8-enable').onclick(); await flush();   // the send button sends it
  assert.equal(p.radio.txPlan.plan[0][1], dx + ' X1DEMO FN00', 'answered from the send button');
  p.window.pmrTxStop.stop(); await flush();
  p.$('ft8-log').onclick();
  assert.equal(p.window.logged[0].call, dx); assert.equal(p.window.location.hash, 'log/log');
  await p.s.close();
});

test('Auto sequence starts off (the owner, question 39)', () => {
  const html = fs.readFileSync(path.join(__dirname, '..', 'index.html'), 'utf8');
  const m = html.match(/<input [^>]*id="ft8-auto"[^>]*>/);
  assert.ok(m, 'the Auto sequence box');
  assert.ok(!/\bchecked\b/.test(m[0]), 'not checked when the page opens');
});

test('the waterfall: 0-3000 Hz above the dial; a click sets RX, a right-click TX', async () => {
  const p = await start();
  const dial = p.s.state.rx_hz, n = 480, span = 48000, points = new Array(n).fill(10);
  points[Math.floor((dial + 1500 - (dial - span / 2)) * n / span)] = 90;   // one signal at 1500 Hz audio
  const fall = p.$('ft8-wf').fall; let t = 1e5; fall.now = () => t;   // fall.js on a clock of the test's
  for (let i = 0; i < 12; i++) { t += 50; p.s.emit('spectrum', { centre_hz: dial, span_hz: span, floor_dbm_x10: 0, step_x10: 10, points }); }
  t += 100; fall.tick();
  const at = hz => fall.heard(dial + hz);
  assert.equal(at(1540), 1, 'the signal at 1500 Hz'); assert.ok(at(300) > 0 && at(300) < 0.15, 'the noise'); assert.equal(Math.round(fall.x(dial + 1500)), 150, 'in the middle'); assert.ok(p.puts.length > 0, 'and drawn');
  p.$('ft8-wf').onclick({ clientX: 60 });
  assert.equal(p.$('ft8-mk-rx').style.left, '20.0%');
  p.$('ft8-wf').oncontextmenu({ clientX: 240, preventDefault() {} });
  assert.equal(p.$('ft8-hz').value, '2400'); assert.equal(p.$('ft8-mk-tx').style.left, '80.0%');
  await p.s.close();
});
