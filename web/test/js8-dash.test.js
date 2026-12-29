'use strict';
// The JS8 dashboard (web/js8-ui.js, docs/app-dashboard.md § 4) in a stand-in page against the demo radio: each box
// fills from the demo, the Traffic tabs filter, an incomplete message offers Ask again (AGN?), Auto replies start off
// and show AUTO while on, and every status colour has its word. No radio, no browser.
const test = require('node:test');
const assert = require('node:assert/strict');
const fs = require('node:fs');
const path = require('node:path');
const vm = require('node:vm');
const O = require('../oproto.js');
const F = require('../ft8.js');
const J = require('../js8.js');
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
  const document = { getElementById: id => byId[id] || (byId[id] = el('x')), createElement: t => Object.assign(el(t), { getContext }), documentElement: {}, body: el('body'), head: el('head') };
  const cv = document.getElementById('js8-wf');
  Object.assign(cv, { clientWidth: 300, clientHeight: 40, width: 0, height: 0,
    getContext });
  document.getElementById('js8-hz').value = '1500'; document.getElementById('js8-as').value = 'tactical';
  const window = { Oproto: O, OprotoFt8: F, OprotoJs8: J, location: { hash: '' } };
  const ctx = vm.createContext({ window, document, getComputedStyle: () => ({ getPropertyValue: n => (n === '--paper' ? '#000000' : '#ffffff') }),
    setTimeout, clearTimeout });
  for (const f of ['txstop.js', 'look.js', 'fall.js', 'lists.js', 'js8-ui.js']) vm.runInContext(fs.readFileSync(path.join(__dirname, '..', f), 'utf8'), ctx);   // dash-all: nav-stop's hub first
  const $ = id => document.getElementById(id);
  return { $, window, puts, document };
}
const has = (e, c) => e.className.split(' ').includes(c);
const items = (p, id) => p.$(id).children.filter(li => has(li, 'tm'));
const heardRows = p => p.$('js8-heard').children.map(li => li.children[0]).filter(Boolean);
const tabNames = p => p.$('js8-tabs').children.map(b => b._t);
const tabBtn = (p, name) => p.$('js8-tabs').children.find(b => b._t === name);
const who = li => li.children[1].textContent, txt = li => li.children[2]._t;
const msg = (over) => Object.assign({ sub: 2, slot: 100, flags: 0, snr: -7, hz: 1200, cmd: O.JS8_NO_CMD, num: 0, from: 'X3FAKE', to: '', grid: '', text: '' }, over);

async function start() {
  const clock = { t: 1000 }, radio = new DemoRadio();
  const s = new Session(new DemoTransport({ radio, now: () => clock.t, auto: false }), { name: 'node test', now: () => clock.t });
  await s.open();
  s.askControl(); await flush(); radio.operatorAccept(); await flush();
  await F.setStation(s, 'X1DEMO', 'FN00'); await flush();
  await s.setState({ mode: 1, rx_hz: 7078000, tx_hz: 7078000 }); await flush();
  const p = page();
  p.window.pmrViews.connected(s); await flush(); await flush();
  p.$('js8-mode').value = '3'; await p.$('js8-set').onclick(); await flush();
  const slots = async n => { for (let i = 0; i < n * 600; i++) { clock.t += 10; radio.tick(clock.t); } await flush(); await flush(); };
  return Object.assign(p, { radio, s, clock, slots });
}

// cat-b9: STATE's mode by STATE's own list, not the Mode key's, where 3 is AM and 4 FM
test('the radio line names CW reverse and AM', async () => {
  const p = await start();
  for (const [mode, name] of [[3, /^CW-R/], [4, /^AM/], [5, /^FM/]]) {
    await p.s.setState({ mode }); await flush(); await flush();
    assert.match(p.$('js8-rmode').textContent, name);
  }
});

test('each box fills from the demo: radio line, Heard, Traffic, band activity, Send and the waterfall', async () => {
  const p = await start();
  assert.match(p.$('js8-f').textContent, /^\d+\.\d{3}\.\d{3}$/, 'the dial');
  assert.match(p.$('js8-rmode').textContent, /JS8 Turbo/);
  assert.match(p.$('js8-meter').textContent, /^Signal /, 'signal while listening');
  assert.ok(p.$('js8-band').children.some(o => o._t === '40 m, 7.078'), 'the JS8 bands, as the firmware\'s dial table');
  assert.equal(p.$('js8-slot-p').textContent, 'Turbo');
  assert.match(p.$('js8-slot-s').textContent, /of 6 s, listening/);
  await p.slots(6);
  assert.ok(items(p, 'js8-traffic').length >= 3, 'Traffic fills: ' + items(p, 'js8-traffic').length);
  assert.ok(heardRows(p).length >= 1, 'Heard fills');
  const h = heardRows(p)[0];
  assert.match(h.children[0].children[0]._t, /^X\d[A-Z]+$/, 'a made-up call');
  assert.match(h.children[1]._t, /^[+\u2212]?\d+$/, 'its SNR');
  assert.match(h.children[5]._t, /^\d\d:\d\d$/, 'last heard, UTC');
  assert.match(h.title, /\d+ (s|min)/, 'and how long ago');
  assert.equal(p.$('js8-sendbox').hidden, false, 'Send shows with the TX cap');
  for (const id of ['js8-send', 'js8-hb', 'js8-cq', 'js8-snrq', 'js8-checkin', 'js8-sitrep', 'js8-pos']) assert.equal(p.$(id).disabled, false, id);
  const n = p.puts.length, dial = (p.s.state || {}).rx_hz || 7078000;
  const fall = p.$('js8-wf').fall; let t = 1e5; fall.now = () => t;   // fall.js on a clock of the test's
  // one signal 40 dB over the noise, first at 900 Hz, then at 2100: where it is, how strong, how fast the rows come, and that the old ones stay
  const show = (hz, rows) => { for (let i = 0; i < rows; i++) { t += 50; p.s.emit('spectrum', { centre_hz: dial, span_hz: 48000, floor_dbm_x10: -1200, step_x10: 5, points: Uint8Array.from({ length: 512 }, (_, k) => 20 + (k & 1) + (Math.abs((k - 255.5) * 93.75 - hz) < 47 ? 80 : 0)) }); fall.tick(); } };
  const row = back => hz => { const c = Math.floor((dial + hz) / fall.per), y = ((-(fall.p - back)) % fall.H + fall.H) % fall.H; return c >= fall.from[y] && c < fall.till[y] ? fall.lev[y * fall.W + ((c % fall.W) + fall.W) % fall.W] / 255 : null; };
  const is = (at, hz, what) => { assert.ok(at(hz) > 0.8, what + ', strong at ' + hz + ': ' + at(hz)); for (const o of [300, 900, 1500, 2100, 2700]) if (o !== hz) assert.ok(at(o) !== null && at(o) < 0.2, what + ', noise at ' + o + ': ' + at(o)); };
  show(900, 60); const p0 = fall.p, n0 = p.puts.length; is(row(0), 900, 'the newest row');
  show(2100, 60); const rows = fall.p - p0; assert.ok(Math.abs(rows - 3 * fall.v) <= 1, '3 s: ' + rows + ' rows at ' + fall.v + ' a second');
  assert.ok(n0 > n && p.puts.length - n0 >= rows && p.puts.length - n0 <= rows + 2, 'each drawn once: ' + (p.puts.length - n0));
  is(row(0), 2100, 'the newest row'); is(row(rows + 5), 900, 'a row from before');
  assert.deepEqual([0, 900, 2100].map(hz => Math.round(fall.x(dial + hz))), [0, 90, 210], 'and across the screen as the click below reads it: 0 to 3000 Hz');
  p.$('js8-wf').onclick({ clientX: 100 });
  assert.equal(p.$('js8-hz').value, '1000', 'a click sets the send offset');
  assert.equal(p.$('js8-mk').style.left, '33.3%');
  // the band activity tab: the frames table in place of the list
  tabBtn(p, 'Band activity').onclick();
  assert.equal(p.$('js8-traffic').hidden, true); assert.equal(p.$('js8-bandbox').hidden, false);
  const body = p.$('js8-frames').children.find(c => c.tagName === 'tbody');
  assert.ok(body && body.children.some(tr => /Turbo/.test(tr.children[0]._t)), 'frames by slot');
  // Check-in from the saved grid, sent to To
  tabBtn(p, 'All').onclick();
  p.$('js8-to').value = '@XNET'; p.$('js8-to').oninput();
  p.$('js8-checkin').onclick();
  assert.equal(p.$('js8-text').value, '#CHECKIN S:GOOD L:FN00 N:');
  p.$('js8-text').value += 'TEST'; await p.$('js8-send').onclick(); await flush();
  assert.equal(p.radio.js8tx.text, '@XNET #CHECKIN S:GOOD L:FN00 N:TEST', 'To and the line, sent');
  p.window.pmrTxStop.stop(); await flush();
});

test('the Traffic tabs filter: all, each @group, each #tag', async () => {
  const p = await start();
  p.s.emit('js8msg', msg({ to: '@XNET', text: '#SITREP S:GREEN L:FN74 N:ALL QUIET' }));
  p.s.emit('js8msg', msg({ from: 'X5TEST', to: '@XNET', text: 'NET AT 1800Z' }));
  p.s.emit('js8msg', msg({ from: 'X4DEMO', to: 'X1DEMO', text: 'HELLO' }));
  p.s.emit('js8msg', msg({ from: 'X6FAKE', to: '@ALLCALL', flags: O.Js8Flag.CQ, text: 'CQ CQ CQ EM12', grid: 'EM12' }));
  await flush();
  const names = tabNames(p);
  for (const t of ['All', '@ALLCALL', '@XNET', '#SITREP', 'Band activity', 'Inbox']) assert.ok(names.includes(t), t + ' in ' + names);
  assert.equal(names[0], 'All'); assert.ok(!names.includes('@HB'), 'heartbeats are no group');
  assert.equal(items(p, 'js8-traffic').length, 4);
  tabBtn(p, '@XNET').onclick();
  assert.deepEqual(items(p, 'js8-traffic').map(who), ['X3FAKE to @XNET', 'X5TEST to @XNET']);
  assert.equal(tabBtn(p, '@XNET').attrs['aria-selected'], 'true');
  tabBtn(p, '#SITREP').onclick();
  assert.deepEqual(items(p, 'js8-traffic').map(txt), ['#SITREP S:GREEN L:FN74 N:ALL QUIET']);
  tabBtn(p, 'All').onclick();
  const mine = items(p, 'js8-traffic').find(li => /X4DEMO/.test(who(li)));
  assert.ok(has(mine, 'me') && /to you/.test(who(mine)), 'a message to you is marked, in words too');
  assert.ok(has(items(p, 'js8-traffic').find(li => /X6FAKE/.test(who(li))), 'cq'));
});

test('an incomplete message is marked; Ask again fills in AGN? to its sender, and Send sends it', async () => {
  const p = await start();
  p.s.emit('js8msg', msg({ from: 'X2TEST', to: '@XNET', flags: O.Js8Flag.LOST, text: 'NET STARTS 1800Z ON THIS FREQ' }));
  p.s.emit('js8msg', msg({ from: 'X5TEST', to: '@XNET', text: 'COMPLETE LINE' }));
  await flush();
  const [lost, whole] = items(p, 'js8-traffic');
  assert.equal(whole.children.length, 3, 'a whole message has no Ask again');
  const miss = lost.children[3];
  assert.ok(has(miss, 'miss') && /Incomplete/.test(miss.textContent));
  const b = miss.children[0];
  assert.equal(b._t, 'Ask again (AGN?)'); assert.equal(b.disabled, false);
  assert.doesNotMatch(txt(lost), /frame lost/, 'said once, on the Ask again line');
  const before = p.radio.js8tx.text;
  await b.onclick(); await flush();   // question 39: a tap only fills in
  assert.equal(p.radio.js8tx.text, before, 'nothing sent by a tap');
  assert.deepEqual([p.$('js8-to').value, p.$('js8-text').value], ['X2TEST', 'AGN?']);
  await p.$('js8-send').onclick(); await flush();
  assert.equal(p.radio.js8tx.text, 'X2TEST AGN?', 'Send sends it');
  p.window.pmrTxStop.stop(); await flush();
});

test('a station heard on another speed: its line says so, and so does a reply picked for it; the list of another speed is not its own', async () => {
  const p = await start();   // Turbo is set
  p.s.emit('js8msg', msg({ from: 'X2TEST', sub: 1, flags: O.Js8Flag.LOST, text: 'ON FAST' }));
  p.s.emit('js8msg', msg({ from: 'X5TEST', sub: 2, flags: O.Js8Flag.LOST, text: 'ON TURBO' }));
  await flush();
  const [fast, turbo] = items(p, 'js8-traffic');
  assert.equal(who(fast), 'X2TEST, on Fast'); assert.equal(who(turbo), 'X5TEST');
  await fast.children[3].children[0].onclick();
  assert.equal(p.$('js8-why').textContent, 'Ready: X2TEST AGN? Send sends it. Heard on Fast: it goes out on Turbo.');
  await turbo.children[3].children[0].onclick();
  assert.equal(p.$('js8-why').textContent, 'Ready: X5TEST AGN? Send sends it.');
  const row = call => heardRows(p).find(b => b.children[0].children[0]._t === call);
  row('X2TEST').onclick();
  assert.match(p.$('js8-why').textContent, /^X2TEST in To\. Heard on Fast: it goes out on Turbo\.$/);
  row('X5TEST').onclick();
  assert.equal(p.$('js8-why').textContent, 'X5TEST in To.');
});

test('Auto replies are off by default and AUTO shows only while on', async () => {
  const p = await start();
  assert.equal(p.$('js8-auto').checked, false); assert.equal(p.$('js8-autoflag').hidden, true);
  assert.equal(p.radio.js8.auto, 0, 'the radio too');
  p.$('js8-auto').checked = true; await p.$('js8-auto').onchange(); await flush();
  assert.equal(p.$('js8-autoflag').hidden, false); assert.ok(p.radio.js8.auto > 0);
  assert.match(p.$('js8-why').textContent, /none while the app has no control\. With test\.13's firmware they are on again when control comes back/);
  p.$('js8-auto').checked = false; await p.$('js8-auto').onchange(); await flush();
  assert.equal(p.$('js8-autoflag').hidden, true); assert.equal(p.radio.js8.auto, 0);
  p.$('js8-auto').checked = true; await p.$('js8-auto').onchange(); await flush();
  assert.ok(p.radio.js8.auto > 0);
  assert.equal(p.window.pmrTxStop.sending(), false, 'nothing sending: auto replies alone');
  p.window.pmrTxStop.stop(); await flush();   // question 39: the one stop turns automatic replies off too
  assert.equal(p.radio.js8.auto, 0, 'the radio\'s automatic replies off');
  assert.equal(p.$('js8-auto').checked, false); assert.equal(p.$('js8-autoflag').hidden, true);
  p.window.pmrViews.connected(p.s); await flush();
  assert.equal(p.$('js8-auto').checked, false, 'off again on each connect');
});

test('each status colour has its word; the latest #CHECKIN or #SITREP decides', async () => {
  const p = await start();
  p.s.emit('js8msg', msg({ from: 'X1AAA', to: '@XNET', text: '#SITREP S:GREEN L:FN74' }));
  p.s.emit('js8msg', msg({ from: 'X2BBB', to: '@XNET', text: '#CHECKIN S:NEED L:EM12 N:WATER' }));
  p.s.emit('js8msg', msg({ from: 'X3CCC', to: '@XNET', text: '#SITREP S:RED' }));
  p.s.emit('js8msg', msg({ from: 'X4DDD', to: '@XNET', text: 'HELLO', grid: 'JO22' }));
  await flush();
  const word = call => { const r = heardRows(p).find(b => b.children[0].children[0]._t === call), st = r.children[0].children[1]; return st ? [st.children[0].className, st.children[1]] : null; };
  assert.deepEqual(word('X1AAA'), ['js8-dot green', 'green']);
  assert.deepEqual(word('X2BBB'), ['js8-dot amber', 'amber']);
  assert.deepEqual(word('X3CCC'), ['js8-dot red', 'red']);
  assert.equal(word('X4DDD'), null, 'no status sent, none shown');
  assert.equal(heardRows(p).find(b => b.children[0].children[0]._t === 'X4DDD').children[2]._t, 'JO22');
  p.s.emit('js8msg', msg({ from: 'X3CCC', to: '@XNET', slot: 101, text: '#CHECKIN S:GOOD' })); await flush();
  assert.deepEqual(word('X3CCC'), ['js8-dot green', 'green'], 'a later green resolves an earlier red');
  for (const b of heardRows(p)) assert.match(b.attrs['aria-label'], /status (green|amber|red|none)/);
  // Send as per group: a family not built yet says so and leaves the message alone
  p.$('js8-to').value = '@XNET'; p.$('js8-to').oninput(); p.$('js8-text').value = '';
  p.$('js8-as').value = 'commstat'; p.$('js8-as').onchange();
  p.$('js8-sitrep').onclick();
  assert.equal(p.$('js8-text').value, ''); assert.match(p.$('js8-why').textContent, /CommStat is not built yet/);
  p.$('js8-to').value = '@OTHER'; p.$('js8-to').oninput();
  assert.equal(p.$('js8-as').value, 'tactical', 'each group has its own');
  p.$('js8-to').value = '@XNET'; p.$('js8-to').oninput();
  assert.equal(p.$('js8-as').value, 'commstat');
});

// js8-auto-bit: the radio reports its automatic replies (JS8_TX flags bits 1-7), so the page shows the radio's state
test('a reconnect with auto replies on shows AUTO, as the radio reports it', async () => {
  const p = await start();
  p.$('js8-auto').checked = true; await p.$('js8-auto').onchange(); await flush();
  assert.ok(p.radio.js8.auto > 0);
  p.s.close && p.s.close();
  const s2 = new Session(new DemoTransport({ radio: p.radio, now: () => p.clock.t, auto: false }), { name: 'node test 2', now: () => p.clock.t });
  await s2.open(); await flush();
  const q = page();
  q.window.pmrViews.connected(s2); await flush();
  assert.equal(q.$('js8-auto').checked, true, 'the toggle on after the reconnect');
  assert.equal(q.$('js8-autoflag').hidden, false, 'AUTO shows after the reconnect');
});

test('AUTO follows the radio when another link turns automatic replies on or off', async () => {
  const p = await start();
  assert.equal(p.$('js8-autoflag').hidden, true);
  p.radio.js8.auto = J.JS8_AUTO_ALL; p.radio.push(O.T.JS8_TX, p.radio.js8TxState()); await flush();
  assert.equal(p.$('js8-auto').checked, true); assert.equal(p.$('js8-autoflag').hidden, false);
  p.radio.js8.auto = 0; p.radio.push(O.T.JS8_TX, p.radio.js8TxState()); await flush();
  assert.equal(p.$('js8-auto').checked, false); assert.equal(p.$('js8-autoflag').hidden, true);
});

test('a radio that does not report the bits: the toggle stays the page own, as before', async () => {
  const p = await start();
  p.radio.js8TxState = function () { return Object.assign({}, this.js8tx, { flags: this.js8tx.flags & 1 }); };
  p.$('js8-auto').checked = true; await p.$('js8-auto').onchange(); await flush();
  assert.equal(p.$('js8-auto').checked, true); assert.equal(p.$('js8-autoflag').hidden, false);
  assert.ok(p.radio.js8.auto > 0);
  p.radio.push(O.T.JS8_TX, p.radio.js8TxState()); await flush();
  assert.equal(p.$('js8-autoflag').hidden, false, 'a push without the bits leaves AUTO on');
  p.$('js8-auto').checked = false; await p.$('js8-auto').onchange(); await flush();
  assert.equal(p.$('js8-auto').checked, false); assert.equal(p.$('js8-autoflag').hidden, true); assert.equal(p.radio.js8.auto, 0);
});

// the full word list (web/js8-words.js): fetched when the JS8 page first opens, by a script element
const WORDS = require('../js8-words.js');
const FRAME = { snr: -5, dt_cs: 0, hz: 1000, bits: 3, text: 'zqDkuTmUPLcV' };
const wordsPage = () => {
  const p = page(), on = {};
  const s = { connected: true, on(k, f) { (on[k] = on[k] || []).push(f); return s; }, has: c => c === O.Cap.JS8, send: () => 1, request: () => Promise.reject(new Error('none')) };
  p.window.setInterval = null;
  p.window.pmrViews.connected(s);
  const say = (k, f) => on[k].forEach(h => h(f));
  p.hear = slot => { say('js8list', { slot, sub: 0, flags: O.FT8_LAST, lines: [FRAME] }); say('js8msg', msg({ sub: 0, slot, hz: 1000, text: 'GOOD EVENING FROM ?' })); };
  p.hearText = (slot, frame, text) => {   // frame null: its JS8_LIST was lost
    if (frame) say('js8list', { slot, sub: 0, flags: O.FT8_LAST, lines: [Object.assign({}, FRAME, { text: frame })] });
    say('js8msg', msg({ sub: 0, slot, hz: 1000, text }));
  };
  p.open = v => { p.document.body.dataset.view = v; say('js8ctl', { mode: 1, offset_ms: 0 }); };   // it ticks, as the page does 4 times a second
  p.texts = () => items(p, 'js8-traffic').map(txt);
  p.say = say;
  p.scripts = p.document.head.children;
  return p;
};
test('the word list loads when the JS8 page first opens; messages already there then read whole', () => {
  const p = wordsPage();
  p.open('digital/ft8'); p.hear(10);
  assert.equal(p.scripts.length, 0, 'not before the page opens');
  p.open('digital/js8'); p.open('digital/js8');
  assert.equal(p.scripts.length, 1, 'once');
  assert.ok(p.scripts[0].async && p.scripts[0].src === 'js8-words.js');
  assert.deepEqual(p.texts(), ['GOOD EVENING FROM ?'], 'as today while it loads');
  p.window.OprotoJs8Words = WORDS; p.scripts[0].onload();
  assert.deepEqual(p.texts(), ['GOOD EVENING FROM NEWFOUNDLAND']);
  p.hear(11);
  assert.deepEqual(p.texts(), ['GOOD EVENING FROM NEWFOUNDLAND', 'GOOD EVENING FROM NEWFOUNDLAND']);
});
test('a list of another speed in between is not the one a message waits for', () => {
  const p = wordsPage(), say = p.say;
  p.open('digital/js8'); p.window.OprotoJs8Words = WORDS; p.scripts[0].onload();
  say('js8msg', msg({ sub: 0, slot: 10, hz: 1000, text: 'GOOD EVENING FROM ?' }));
  say('js8list', { slot: 26, sub: 2, flags: O.FT8_LAST, lines: [Object.assign({}, FRAME, { hz: 1700 })] });
  assert.deepEqual(p.texts(), ['GOOD EVENING FROM ?']);
  say('js8list', { slot: 10, sub: 0, flags: O.FT8_LAST, lines: [FRAME] });
  assert.deepEqual(p.texts(), ['GOOD EVENING FROM NEWFOUNDLAND']);
});
test('a message that comes before the list with its last frame reads whole once that list is here', () => {
  const p = wordsPage(), say = p.say;
  p.open('digital/js8'); p.window.OprotoJs8Words = WORDS; p.scripts[0].onload();
  say('js8msg', msg({ sub: 0, slot: 10, hz: 1000, text: 'GOOD EVENING FROM ?' }));
  assert.deepEqual(p.texts(), ['GOOD EVENING FROM ?'], 'the radio says it as soon as it is read');
  say('js8list', { slot: 10, sub: 0, flags: O.FT8_LAST, lines: [FRAME] });
  assert.deepEqual(p.texts(), ['GOOD EVENING FROM NEWFOUNDLAND']);
});
test('a message the app finds damaged is marked and offers to ask again, though the radio could not check it', () => {
  const p = wordsPage();
  p.open('digital/js8'); p.window.OprotoJs8Words = WORDS; p.scripts[0].onload();
  const hear = (slot, cmd) => {
    [[1, 'Vk64E+GGOqa0'], [2, FRAME.text]].forEach(([bits, text], i) => p.say('js8list', { slot: slot + i, sub: 0, flags: O.FT8_LAST, lines: [Object.assign({}, FRAME, { bits, text })] }));
    p.say('js8msg', msg({ sub: 0, slot, hz: 1000, cmd, from: 'K1ABC', text: 'GOOD EVENING FROM ?' }));
  };
  hear(20, 17);   // INFO has no check characters
  hear(30, 9);    // MSG: its last three aren't those of its text
  const [info, mail] = items(p, 'js8-traffic');
  assert.ok(!has(info, 'lost') && !/damaged/.test(info.textContent), info.textContent);
  assert.ok(has(mail, 'lost') && /Incomplete or damaged/.test(mail.textContent) && /Ask again/.test(mail.textContent), mail.textContent);
  assert.match(mail.textContent, /FROM NEWFOUNDLAND/);
});
test('the word list loading never puts an older SITREP\'s status over a newer one\'s', () => {
  const p = wordsPage(), status = () => { const st = heardRows(p)[0].children[0].children[1]; return [st.children[0].className, st.children[1]]; };
  p.open('digital/ft8');
  p.hearText(10, 'zHTJKXPQApZF', '#SITREP S:GREEN');
  assert.deepEqual(status(), ['js8-dot green', 'green']);
  p.hearText(20, null, '#SITREP S:RED');
  assert.deepEqual(status(), ['js8-dot red', 'red']);
  p.open('digital/js8'); p.window.OprotoJs8Words = WORDS; p.scripts[0].onload();
  assert.deepEqual(p.texts(), ['#SITREP S:GREEN', '#SITREP S:RED']);
  assert.deepEqual(status(), ['js8-dot red', 'red'], 'the newer one had no frames here, and still decides');
});
test('a word list that fails to load leaves the page as it was, and the next opening tries again', () => {
  const p = wordsPage();
  p.open('digital/js8'); p.hear(10); p.scripts[0].onerror();
  assert.deepEqual(p.texts(), ['GOOD EVENING FROM ?']);
  assert.ok(!/word/i.test(p.$('js8-state').textContent + p.$('js8-text').textContent), 'nothing said');
  p.open('digital/js8');
  assert.equal(p.scripts.length, 1, 'no loop while the page stays open');
  p.open('digital/ft8'); p.open('digital/js8');
  assert.equal(p.scripts.length, 2);
  p.scripts[1].onload();   // a file with nothing in it
  p.hear(11);
  assert.deepEqual(p.texts(), ['GOOD EVENING FROM ?', 'GOOD EVENING FROM ?']);
});
