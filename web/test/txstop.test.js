'use strict';
// nav-stop: the one stop (txstop.js). Every sender reports its start and end there; the bar's transmit button names the
// one sending and stops it on a click or Esc; the per-mode stop buttons are gone; no send ends without a line saying so.
const test = require('node:test');
const assert = require('node:assert/strict');
const fs = require('node:fs'), path = require('node:path'), vm = require('node:vm');
const { Hub, NAMES, CONFIRM_MS, keys, spaceKeys } = require('../txstop.js');
const read = f => fs.readFileSync(path.join(__dirname, '..', f), 'utf8');

const ALL = ['ptt', 'ft8', 'js8', 'cw', 'olivia', 'text', 'nbems', 'sstv'];   // the sources the page can stop
function hubWith() {
  const h = new Hub({ timer: null }), called = [];
  for (const id of ALL) h.source(id, () => { called.push(id); h.report(id, false); return true; });   // a stop its source confirms at once
  return { h, called };
}

test('idle the button reads Hold to transmit; each source fills it with its name, and the one stop calls its stop', () => {
  for (const id of ALL) {
    const { h, called } = hubWith();
    assert.equal(h.label(), 'Hold to transmit');
    assert.equal(h.sending(), false);
    h.report(id, true, null, 0);
    assert.equal(h.current().id, id);
    assert.equal(h.label(), id === 'ptt' ? 'Transmitting. Release to stop' : 'Sending ' + NAMES[id] + '. Stop');
    const r = h.stop(10);
    assert.deepEqual(r, { stopped: [id], sent: [], cannot: [], failed: [] });
    assert.deepEqual(called, [id]);
    assert.equal(h.sending(), false);
    assert.equal(h.label(), 'Hold to transmit');
    assert.equal(h.take(), 'Stopped ' + NAMES[id] + '.');
  }
});

test('FT4 on the FT8 panel is named FT4; with two sending the button names the later and stops both', () => {
  const { h, called } = hubWith();
  h.report('ft8', true, 'FT4', 0);
  assert.equal(h.label(), 'Sending FT4. Stop');
  h.report('cw', true, null, 1);
  assert.equal(h.label(), 'Sending CW. Stop');
  h.report('ft8', true, 'FT4', 2);   // a repeat report changes nothing
  assert.equal(h.current().id, 'cw');
  h.stop(3);
  assert.deepEqual(called.sort(), ['cw', 'ft8']);
  assert.equal(h.sending(), false);
});

test('no send ends silently: an end the stop did not ask for leaves a line naming the source', () => {
  const { h } = hubWith();
  h.report('js8', true, null, 0);
  h.report('js8', false, null, 5);   // the radio ended the run, or the link dropped
  assert.equal(h.take(), 'Sending JS8 ended.');
  assert.equal(h.take(), '', 'said once');
  h.report('ptt', true, null, 6); h.report('ptt', false, null, 7);   // a released PTT says nothing more
  assert.equal(h.take(), '');
  assert.equal(h.report('nbems', false, null, 8), false, 'an end with no start changes nothing');
  const seen = [];
  h.listen(x => seen.push(x.label()));
  h.report('sstv', true, null, 9); h.report('sstv', false, null, 10);
  assert.deepEqual(seen, ['Sending SSTV. Stop', 'Hold to transmit'], 'every change reaches the button');
});

test('the tune and a radio keyed elsewhere show; with no stop handed over the stop says the page cannot end them', () => {
  const { h, called } = hubWith();
  h.report('tune', true, null, 0);
  assert.equal(h.label(), 'Tuning. Stop at the radio');
  assert.equal(h.current().stoppable, false);
  assert.deepEqual(h.stop(1), { stopped: [], sent: [], cannot: ['tune'], failed: [] });
  assert.match(h.take(), /no stop for the tune: stop it at the radio/);
  assert.equal(h.sending(), true, 'still shown until the radio says the tune ended');
  h.report('tune', false, null, 2);
  assert.equal(h.keyed(500), false, 'TX_STATE within 1 s of the page\'s own end is its tail');
  assert.equal(h.keyed(3000), true);
  assert.equal(h.label(), 'Keyed elsewhere. Stop there');
  h.report('ft8', true, null, 3001);
  assert.equal(h.current().id, 'ft8', 'a page source that starts replaces "keyed elsewhere"');
  assert.equal(h.keyed(3002), false);
  h.stop(3003);
  assert.deepEqual(called, ['ft8']);
  assert.throws(() => h.source('vox', () => {}), /no such source/);   // the tune takes one on a radio with TUNER_CTL (tuner-ctl.test.js)
  assert.throws(() => h.report('morse', true), /no such source/);
});

test('keyed elsewhere has a stop: it goes with every stop while the radio is keyed, says what came of it, and never when idle', () => {
  const { h, called } = hubWith();
  h.source('remote', () => { called.push('remote'); return true; });
  h.stop(0); assert.deepEqual(called, [], 'idle: nothing');
  assert.equal(h.keyed(3000), true);
  assert.equal(h.label(), 'Keyed elsewhere. Stop'); assert.equal(h.current().stoppable, true);
  assert.deepEqual(h.stop(3001).sent, ['remote']);
  assert.equal(h.take(), 'Stop sent, waiting for the radio to stop transmitting.');
  assert.deepEqual(h.expire(6001), ['remote']); assert.equal(h.take(), 'Still keyed: stop it at the radio.');
  h.stop(6002); h.take(); h.unkeyed(6500);
  assert.equal(h.take(), 'Stopped: the radio no longer transmits.'); assert.equal(h.sending(), false);
  called.length = 0; h.report('ft8', true, null, 9000); h.keyed(9001); h.stop(9002);
  assert.deepEqual(called, ['ft8', 'remote'], 'beside the page\'s own stop');
  const none = new Hub({ timer: null }).source('remote', () => false);
  none.keyed(20000); assert.deepEqual(none.stop(20001).failed, ['remote']); assert.equal(none.take(), 'No stop went out: stop it at the radio.');
});

test('a stop that throws is reported as failed, and the others still stop', () => {
  const h = new Hub({ timer: null }), called = [];
  h.source('ft8', () => { throw new Error('x'); }).source('cw', () => { called.push('cw'); h.report('cw', false); return true; });
  h.report('ft8', true, null, 0); h.report('cw', true, null, 1);
  assert.deepEqual(h.stop(2), { stopped: ['cw'], sent: [], cannot: [], failed: ['ft8'] });
  assert.match(h.take(), /The stop of FT8 failed/);
  assert.equal(h.current().id, 'ft8', 'a failed stop leaves the source on: the radio may still send');
});

// #276 review (b): "Stopped" only when the source confirms; a stop sent and not confirmed says so; a stop that did not go
// out (no link, a failed write, an old-style silent return) is a failure, and the button stays red
test('a stop is shown as stopped only once its source ends; unconfirmed after CONFIRM_MS it says so; a false return fails', () => {
  const h = new Hub({ timer: null });
  h.source('js8', () => true).source('sstv', () => false).source('text', () => undefined);
  h.report('js8', true, null, 0);
  assert.deepEqual(h.stop(10), { stopped: [], sent: ['js8'], cannot: [], failed: [] });
  assert.equal(h.label(), 'Sending JS8. Stop', 'still on: the radio has not said it ended');
  assert.equal(h.take(), 'Stop sent to JS8, waiting for the radio.');
  assert.deepEqual(h.expire(10 + CONFIRM_MS - 1), []);
  h.report('js8', false, null, 20);   // the radio's JS8_TX: run 0
  assert.equal(h.take(), 'Stopped JS8.');
  h.report('js8', true, null, 30); h.stop(40); h.take();
  assert.deepEqual(h.expire(40 + CONFIRM_MS), ['js8']);
  assert.equal(h.take(), 'Stop sent to JS8, not confirmed: check the radio.');
  assert.equal(h.label(), 'Sending JS8. Stop', 'the button stays red, and a press stops again');
  h.report('js8', false, null, 9000);
  assert.equal(h.take(), 'Sending JS8 ended.', 'a late end is said as an end, not as a confirmed stop');
  for (const id of ['sstv', 'text']) {
    h.report(id, true, null, 9100);
    assert.deepEqual(h.stop(9101).failed, [id]);
    assert.match(h.take(), /^The stop of .* failed: stop it at the radio\.$/);
    assert.equal(h.current().id, id, id + ' stays on');
    h.report(id, false, null, 9102); h.take();
  }
});

test('an async stop is awaited: false or a rejection fails; the link closing before a confirmation is no confirmation', async () => {
  const tick = () => new Promise(r => setImmediate(r));
  const h = new Hub({ timer: null });
  let res;
  h.source('ft8', () => new Promise(r => { res = r; }));
  h.report('ft8', true, 'FT4', 0);
  assert.deepEqual(h.stop(1).sent, ['ft8']);
  res(false); await tick();
  assert.match(h.take(), /The stop of FT8 failed/);
  assert.equal(h.sending(), true);
  h.source('ft8', () => Promise.reject(new Error('Not connected.')));
  h.stop(2); await tick();
  assert.match(h.take(), /The stop of FT8 failed/);
  h.source('ft8', () => Promise.resolve(true));
  h.stop(3); await tick();
  assert.equal(h.take(), 'Stop sent to FT8, waiting for the radio.', 'the write went out; the radio has not ended it');
  h.report('ft8', false, null, 4);   // FT8_TX run 0 answers the stop
  assert.equal(h.take(), 'Stopped FT4.');
  h.report('ft8', true, null, 5); h.stop(6); await tick(); h.take();
  h.lost();
  assert.match(h.take(), /link closed before the radio confirmed the stop of FT8: check the radio/);
  h.report('ft8', false, null, 7);   // the panel's own end as the link closes
  assert.equal(h.take(), '', 'the close\'s end is not a confirmed stop');
});

// #276 review (a) and (c), and the page's Space-for-PTT (the front panel job's find: Space on a focused key keyed PTT)
test('Esc stops from any box; Space or Enter on the stop button only stops; Space keys PTT only with no control focused', () => {
  let fn, capture;
  const doc = { addEventListener(t, f, c) { if (t === 'keydown') { fn = f; capture = c; } } };
  const button = { tagName: 'BUTTON' }, acts = [];
  keys(doc, button, { stop: () => acts.push('stop'), stopFirst: () => acts.push('stopFirst') });
  assert.equal(capture, true, 'ahead of the page\'s own key handlers');
  const ev = (key, target, more) => Object.assign({ key, target, prevented: false, stopped: false,
    preventDefault() { this.prevented = true; }, stopPropagation() { this.stopped = true; } }, more);
  for (const tag of ['INPUT', 'TEXTAREA', 'SELECT', 'BODY', 'BUTTON']) {
    acts.length = 0; fn(ev('Escape', { tagName: tag })); assert.deepEqual(acts, ['stop'], 'Esc in ' + tag);
  }
  acts.length = 0; fn(ev('Escape', { tagName: 'INPUT' }, { ctrlKey: true })); assert.deepEqual(acts, [], 'Ctrl+Esc is not the stop');
  for (const key of [' ', 'Enter']) {
    acts.length = 0; const e = ev(key, button); fn(e);
    assert.deepEqual(acts, ['stopFirst'], key);
    assert.ok(e.prevented && e.stopped, key + ' on the stop button never reaches the page\'s Space-for-PTT');
    acts.length = 0; fn(ev(key, button, { repeat: true })); assert.deepEqual(acts, [], 'a held key stops once');
  }
  acts.length = 0; fn(ev(' ', { tagName: 'BODY' })); assert.deepEqual(acts, [], 'Space elsewhere is the page\'s');
  const el = (tagName, attrs) => ({ tagName, hasAttribute: a => !!(attrs && a in attrs) });
  assert.equal(spaceKeys(null), true);
  assert.equal(spaceKeys(el('BODY')), true);
  assert.equal(spaceKeys(el('DIV')), true, 'a plain part of the page');
  for (const [t, what] of [[el('BUTTON'), 'a focused button'], [el('DIV', { role: 'button' }), 'a panel-style key'],
    [el('SPAN', { tabindex: '0' }), 'a focusable key'], [el('INPUT'), 'a box'], [el('A'), 'a link'], [{ tagName: 'DIV', isContentEditable: true }, 'an editable']])
    assert.equal(spaceKeys(t), false, what + ' keeps its own Space');
  const app = read('app.js');
  assert.match(app, /PmrTxStop\.keys\(document, ui\.ptt, \{ stop: oneStop, stopFirst \}\)/);
  assert.match(app, /if \(k === ' '\) \{ if \(!PmrTxStop\.spaceKeys\(e\.target\)\) return;/);
  assert.match(app, /'keyup', e => \{ if \(e\.key === ' '\) \{ if \(PmrTxStop\.spaceKeys\(e\.target\)\) e\.preventDefault\(\); releasePtt\(\);/);
});

test('the per-mode stop buttons are gone; the bar\'s button is the one stop, by click and by Esc', () => {
  const html = read('index.html'), app = read('app.js');
  for (const id of ['ft8-stop', 'js8-stop', 'olivia-stop', 'nbems-stop', 'sstv-stop', 'kbd-stop', 'cw-clear'])
    assert.ok(!html.includes('id="' + id + '"'), id);
  assert.ok(html.indexOf('src="txstop.js"') > 0 && html.indexOf('src="txstop.js"') < html.indexOf('src="app.js"'));
  assert.match(app, /PmrTxStop\.keys\(document, ui\.ptt, \{ stop: oneStop, stopFirst \}\)/);
  assert.match(app, /'pointerdown', e => \{ if \(e\.button !== 0\) return; if \(stopFirst\(\)\)/);
  assert.match(app, /function oneStop\(\) \{ stopLine = stopNote = ''; stopNo\+\+; txHub\.stop\(\); releasePtt\(\); \}/);
  assert.equal((app.match(/=== 'Escape'/g) || []).length, 1, 'only the frequency box\'s own, to leave the box: the page\'s Esc is txstop.keys');
  // each sender hands its stop to the hub and reports there; none keeps a stop of its own
  const wired = { 'ft8-ui.js': ['ft8'], 'js8-ui.js': ['js8'], 'sstv-ui.js': ['sstv'], 'olivia-ui.js': ['olivia'], 'decoders-ui.js': ['text'],
    'nbems-ui.js': ['nbems'], 'app.js': ['ptt', 'cw'] };
  for (const [f, ids] of Object.entries(wired)) for (const id of ids) {
    assert.match(read(f), new RegExp("\\.source\\('" + id + "'"), f + ' ' + id);
    assert.match(read(f), new RegExp("\\.report\\('" + id + "'"), f + ' ' + id);
  }
  assert.match(read('tuner-ui.js'), /s\.on\('tuner', f => \{ track\.state\(f\); ctl\.state\(f, s\.tunerSeq\);/);   // its Control reports the tune
  assert.match(app, /txHub\.keyed\(\)/);
  assert.match(read('link.js'), /case T\.TUNER_STATE: this\.tuner = f; this\.tunerSeq = fr\.seq; this\.emit\('tuner', f\)/);
});

// The panels themselves, in a bare page: the radio's own reports fill the button, and the one stop sends each stop.
function page() {
  const stub = () => { const p = new Proxy(function () {}, { get: (t, k) => (k === Symbol.toPrimitive ? () => '' : k === 'then' ? undefined : p), set: () => true, apply: () => p }); return p; };
  const els = {};
  const el = id => {
    const o = { id, value: '', textContent: '', hidden: false, disabled: false, dataset: {}, children: [], style: {}, handlers: {},
      classList: { toggle() {}, add() {}, remove() {}, contains: () => false }, addEventListener(t, f) { this.handlers[t] = f; } };
    return new Proxy(o, { get: (t, k) => (k in t ? t[k] : stub()) });
  };
  const ctx = { console, TextEncoder, TextDecoder, setTimeout, clearTimeout, setInterval: () => 0, clearInterval() {}, performance: { now: () => 0 }, localStorage: { getItem: () => null, setItem() {} } };
  ctx.window = ctx;
  ctx.document = { getElementById: id => (els[id] = els[id] || el(id)), createElement: () => el(''), querySelector: () => el(''), querySelectorAll: () => [], addEventListener() {} };
  vm.createContext(ctx);
  for (const f of ['oproto.js', 'ft8.js', 'js8.js', 'sstv.js', 'txstop.js', 'ft8-ui.js', 'js8-ui.js', 'sstv-ui.js']) vm.runInContext(read(f), ctx, { filename: f });
  const O = ctx.Oproto, h = {}, sent = [];
  const s = { connected: true, access: O.Access.CONTROL, has: () => true, sent,
    on(n, f) { (h[n] = h[n] || []).push(f); return s; }, emit(n, f) { (h[n] || []).forEach(g => g(f)); },
    send(t, f) { sent.push([t, f]); return 1; }, request(t, f) { sent.push([t, f]); return new Promise(() => {}); } };
  ctx.pmrViews.connected(s);
  return { ctx, O, s, hub: ctx.pmrTxStop };
}

// nav-stop-2: web-smoke's hold after a CW send stopped CW. Its cause, with the demo radio and the page's CW queue: the
// demo echoes "CQ" as it starts the Q, while the word's space is still in its keyer, so CW is still sending then; only
// the TEXT_STATE that says the keyer is empty ends it, and after that the button is idle and a hold keys.
test('a CW send holds the button until the demo keyer is empty; then the button is idle and a hold keys', () => {
  const O = require('../oproto.js'), Cw = require('../cw.js'), { DemoRadio } = require('../demo.js');
  const r = new DemoRadio(), dec = new O.Decoder(), states = [];
  let seq = 0;
  r.connect(b => { for (const fr of dec.feed(b, 0)) if (fr.type === O.T.TEXT_STATE) states.push(O.decodePayload(fr.type, fr.payload)); });
  const send = (type, fields) => r.receive(O.encode(type, ++seq, fields), 0);
  send(O.T.HELLO, { major: O.VERSION.major, minor: O.VERSION.minor, max_payload: O.PAYLOAD_MAX, name: 'test' });
  send(O.T.CONTROL, { want: 1 }); r.operatorAccept();
  const h = new Hub(), sender = new Cw.Sender(w => { send(O.T.TEXT_SEND, { target: 1, flags: 0, text: w }); return true; });
  const show = now => { for (const f of states.splice(0)) if (f.target === 1) sender.radio(f); h.report('cw', !!(sender.queued || sender.sending(now)), null, now); };
  sender.add('cq'); sender.tick(0); show(0);
  assert.equal(h.label(), 'Sending CW. Stop');
  let t = 0, sawQ = false;
  for (; t < 10000 && r.cwq; t += 10) {
    r.sendCw(t); show(t);
    if (r.cwq === ' ') { sawQ = true; assert.equal(h.label(), 'Sending CW. Stop', 'the Q is out, the space is not: still sending at ' + t); }
  }
  assert.ok(sawQ && !r.cwq, 'the demo keyer emptied');
  assert.equal(h.current(), null);
  assert.equal(h.label(), 'Hold to transmit');
  assert.equal(h.take(), 'Sending CW ended.');
  h.source('ptt', () => {});
  assert.ok(h.report('ptt', true, null, t + 20));   // the hold keys: PTT is the source now, not a stop of CW
  assert.equal(h.label(), 'Transmitting. Release to stop');
});

test('a press reads the CW queue again before it decides between a stop and a key-up', () => {
  const app = read('app.js');
  assert.match(app, /function stopFirst\(\) \{ cwShowQueue\(\); const c = txHub\.current\(\);/);
  // the smoke's hold waits for the CW send to end first
  const smoke = fs.readFileSync(path.join(__dirname, '..', '..', 'tools', 'web-smoke.js'), 'utf8');
  const cq = smoke.indexOf("check('CW sent goes to the demo keyer"), idle = smoke.indexOf("check('the CW send ends and the button is idle again'"),
    press = smoke.indexOf("type: 'mousePressed'");
  assert.ok(cq > 0 && idle > cq && press > idle);
});

test('FT8, JS8 and SSTV panels: the radio\'s report names the source, the one stop sends its stop, an end says so', () => {
  const cases = [['ft8tx', { run: 1, step: 1, stop: 0, parity: 0, hz: 1000, wd_s: 0, text: 'CQ X1DEMO FN74' }, 'FT8', 'FT8_SEND', f => f.action === 0],
    ['js8tx', { run: 1, step: 1, stop: 0, parity: 0, hz: 1000, wd_s: 0, text: 'X1DEMO: HB' }, 'JS8', 'JS8_SEND', f => f.action === 0],
    ['sstvtx', { state: 2, mode: 0, row: 3, late: 0 }, 'SSTV', 'SSTV_SEND', f => f.action === 0]];
  for (const [ev, on, name, type, isStop] of cases) {
    const { O, s, hub } = page();
    s.emit(ev, on);
    assert.equal(hub.label(), 'Sending ' + name + '. Stop', ev);
    hub.stop();
    // the stop is sent (JS8's automatic replies off may follow it: question 39)
    assert.ok(s.sent.some(([t, f]) => t === O.T[type] && isStop(f)), ev + ' sends a stop');
    assert.equal(hub.sending(), true, ev + ': on until the radio confirms');
    assert.equal(hub.take(), 'Stop sent to ' + name + ', waiting for the radio.', ev);
    s.emit(ev, Object.assign({}, on, { run: 0, state: 0 }));   // the radio confirms
    assert.equal(hub.sending(), false);
    assert.equal(hub.take(), 'Stopped ' + name + '.', ev);
    s.emit(ev, on); hub.take();
    s.emit(ev, Object.assign({}, on, { run: 0, state: 0 }));   // the radio ends it
    assert.equal(hub.take(), 'Sending ' + name + ' ended.', ev);
  }
});

// #285: the front panel's PTT key is a second transmit button: Space or Enter on it only stops, as on #ptt
test('a PTT key added to the one stop\'s keys only stops on Space or Enter, never keys', () => {
  let fn;
  const doc = { addEventListener(t, f) { if (t === 'keydown') fn = f; } };
  const ptt = { tagName: 'BUTTON' }, panel = { tagName: 'BUTTON' }, other = { tagName: 'BUTTON' }, acts = [];
  const k = keys(doc, ptt, { stop: () => acts.push('stop'), stopFirst: () => acts.push('stopFirst') });
  const ev = (key, target) => ({ key, target, prevented: false, stopped: false,
    preventDefault() { this.prevented = true; }, stopPropagation() { this.stopped = true; } });
  acts.length = 0; let e = ev(' ', panel); fn(e);
  assert.deepEqual(acts, [], 'not yet added: the key is the page\'s');
  k.add(panel);
  for (const key of [' ', 'Enter']) {
    acts.length = 0; e = ev(key, panel); fn(e);
    assert.deepEqual(acts, ['stopFirst'], key + ' on the panel key');
    assert.ok(e.prevented && e.stopped, key + ' on the panel key never reaches the page\'s Space-for-PTT');
  }
  acts.length = 0; e = ev(' ', other); fn(e);
  assert.deepEqual(acts, []); assert.equal(e.prevented, false, 'another button keeps its own Space');
  const app = read('app.js');
  assert.match(app, /function bindPtt\(b\) \{\n    pttKeys\.add\(b\);/, 'every key bindPtt binds, #ptt and the panel\'s, is added');
  assert.ok(app.indexOf('const pttKeys = PmrTxStop.keys(') < app.indexOf('bindPtt(ui.ptt);'), 'the keys exist before the first bind');
});

// #276 review item 4: Olivia and RTTY/PSK read off once the radio holds all their text; the radio keys on
test('Olivia and RTTY/PSK stay on while the radio still keys their text, until it unkeys', () => {
  const h = new Hub({ timer: null });
  h.report('text', true, null, 0);
  h.keyed(100);
  assert.equal(h.report('text', false, null, 200), false, 'the queue is empty but the radio still keys');
  assert.equal(h.current().id, 'text');
  h.keyed(1500);
  assert.equal(h.current().id, 'text', 'never Keyed elsewhere while its own text goes out');
  assert.equal(h.unkeyed(2600), true);
  assert.equal(h.sending(), false);
  assert.equal(h.take(), 'Sending ' + NAMES.text + ' ended.');
  h.report('olivia', true, null, 3000);
  assert.equal(h.report('olivia', false, null, 3100), true, 'the radio not keyed: off at once');
  // the one stop is confirmed when the radio unkeys, not when the queue reads empty
  h.report('olivia', true, null, 5000); h.keyed(5100);
  h.source('olivia', () => { h.report('olivia', false, null, 5200); return true; });
  assert.deepEqual(h.stop(5200).sent, ['olivia']);
  assert.equal(h.take(), 'Stop sent to ' + NAMES.olivia + ', waiting for the radio.');
  h.unkeyed(6300);
  assert.equal(h.take(), 'Stopped ' + NAMES.olivia + '.');
  // FT8 has the radio's own push: not held
  h.report('ft8', true, null, 7000); h.keyed(7100);
  assert.equal(h.report('ft8', false, null, 7200), true);
  const app = read('app.js');
  assert.match(app, /for \(const id of \['ptt', 'tune'\]\) txHub\.report\(id, false\);\n    txHub\.unkeyed\(\);/, 'a closed link ends held sources');
});

// #276 review item 5: the CW stop clears the radio's queue with or without control
test('the CW stop sends the radio\'s clear without control', () => {
  const app = read('app.js');
  assert.match(app, /if \(!session \|\| !session\.connected\) \{ cwStop\(\); return false; \}\n    const n = cwSender\.clear\(\), cancel = session\.has\(O\.Cap\.TEXT_STATE\);/);
  assert.doesNotMatch(app, /cancel = control\(\) &&/);
});

// Aram's review of #414: nothing the link throws may skip a stop
test('a transport that throws in the one stop skips none of the stops after it', () => {
  for (const bad of ['stopStart', 'takeBack', 'keyJustSent']) {
    const { h, called } = hubWith();
    const starts = [{ id: 'ft8', sent: true, shown: true }, { id: 'cw', sent: true, shown: true }];
    const link = { starts, stopStart: () => false, takeBack: () => [], keyJustSent: () => false, [bad]: () => { throw new Error('the port is gone'); } };
    h.link = () => link;
    for (const id of ['ft8', 'cw', 'sstv']) h.report(id, true, null, 0);
    let r;
    assert.doesNotThrow(() => { r = h.stop(1); }, bad);
    assert.deepEqual(called, ['ft8', 'cw', 'sstv'], bad);
    assert.deepEqual([r.failed, r.cannot], [[], []], bad);
  }
});

test('a held Enter presses any key once, and sends a form once; a text box keeps its own', () => {
  const T = require('../txstop.js'); let down = null;
  T.keys({ addEventListener: (n, f) => { if (n === 'keydown') down = f; } }, {}, { stop() {}, stopFirst() {} });
  const press = (tagName, repeat, key) => { let used = 0; down({ key: key || 'Enter', repeat, target: { tagName }, preventDefault() { used++; }, stopPropagation() {} }); return used; };
  assert.deepEqual([press('BUTTON', false), press('BUTTON', true), press('INPUT', false), press('INPUT', true)], [0, 1, 0, 1]);
  assert.deepEqual([press('TEXTAREA', true), press('BUTTON', true, 'ArrowUp')], [0, 0]);
});

test('the stop sets its 3 s look the way a browser allows: setTimeout is the page\'s, never the hub\'s', () => {
  const T = require('../txstop.js'), real = globalThis.setTimeout, set = [];
  globalThis.setTimeout = function (fn, ms) { 'use strict'; if (this !== undefined && this !== globalThis) throw new TypeError('Illegal invocation'); set.push(ms); };
  try {
    const hub = new T.Hub(); hub.source('ft8', () => true); hub.report('ft8', true);
    assert.deepEqual(hub.stop().sent, ['ft8']); assert.deepEqual(set, [T.CONFIRM_MS]);
  } finally { globalThis.setTimeout = real; }
});

test('a held Enter with Ctrl, Alt or the like presses a key once too, and Esc with them is still not the stop', () => {
  const T = require('../txstop.js'); let down = null, stops = 0;
  T.keys({ addEventListener: (n, f) => { if (n === 'keydown') down = f; } }, {}, { stop() { stops++; }, stopFirst() {} });
  const press = (mod, repeat, key) => { let used = 0; down({ key, repeat, [mod]: true, target: { tagName: 'BUTTON' }, preventDefault() { used++; }, stopPropagation() {} }); return used; };
  for (const m of ['ctrlKey', 'metaKey', 'altKey', 'shiftKey']) assert.deepEqual([press(m, false, 'Enter'), press(m, true, 'Enter')], [0, 1], m);
  press('ctrlKey', false, 'Escape'); assert.equal(stops, 0);
});

test('Space meant for a key that has just gone keys nothing, once', () => {
  const T = require('../txstop.js'), on = {}, went = T.lostKey({ addEventListener: (n, f) => { on[n] = f; } });
  assert.equal(went(), false, 'nothing had the focus');
  const key = { isConnected: true, disabled: false };
  on.focusin({ target: key }); on.focusout({}); assert.equal(went(), false, 'the key is still there: you left it yourself');
  on.focusin({ target: key }); key.disabled = true; on.focusout({}); key.disabled = false; assert.equal(went(), true, 'switched off and on again');
  on.focusin({ target: key }); on.focusout({}); key.isConnected = false; assert.equal(went(), true, 'its list was drawn again'); assert.equal(went(), false, 'the next press is meant');
  key.isConnected = key.disabled = true; on.focusin({ target: key }); on.focusout({}); assert.equal(went(), true, 'switched off');
  on.focusin({ target: key }); on.pointerdown({}); assert.equal(went(), false, 'a tap on the page since');
  const app = require('node:fs').readFileSync(require('node:path').join(__dirname, '..', 'app.js'), 'utf8');
  assert.match(app, /if \(keyWent\(\)\) stopSay\(PmrTxStop\.LOST\); else if \(session && session\.t\.whole\) stopSay\(PmrTxStop\.NO_SPACE\); else pressPtt\(\);/);
});
