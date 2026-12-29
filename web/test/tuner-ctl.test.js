/* The app's Tune and Stop (TUNER_CTL 0xD7, bit 3 of the second capability word): a tune transmits, so a start goes out
 * only from the button's click, once; every refusal is said in words; the one stop shows it and ends it. */
'use strict';
const test = require('node:test');
const assert = require('node:assert/strict');
const fs = require('node:fs');
const path = require('node:path');
const vm = require('node:vm');
const O = require('../oproto.js');
const U = require('../tuner.js');
const { Hub } = require('../txstop.js');
const read = f => fs.readFileSync(path.join(__dirname, '..', f), 'utf8');

function rig(over) {
  const sent = [], said = [], timers = [];
  let seq = 40;
  const s = Object.assign({ connected: true, access: O.Access.CONTROL, caps2: O.Cap2.TUNE, has2(c) { return !!(this.caps2 & c); },
    send(type, f) { sent.push([type, f.action]); return ++seq; } }, over);
  const hub = new Hub({ timer: null });
  const c = new U.Control(s, { hub, say: t => said.push(t), timer: (fn, ms) => { timers.push(fn); return ms; } });
  if (s.has2(O.Cap2.TUNE)) hub.source('tune', () => c.stop());
  return { s, c, hub, sent, said, timers, last: () => said[said.length - 1], seq: () => seq };
}
const TS = (state, end = 0) => ({ state, band: 3, swr_x100: 150, readings: 9, end });
const START = [O.T.TUNER_CTL, 1], STOP = [O.T.TUNER_CTL, 0];

test('a press sends one start; the one stop shows it from the press and Stop ends it', () => {
  const r = rig();
  assert.equal(r.c.press(), true);
  assert.deepEqual(r.sent, [START]);
  assert.equal(r.hub.label(), 'Tuning. Stop', 'shown before the radio has answered');
  assert.equal(r.c.press(), false, 'a second press while it waits');
  r.c.state(TS(2), r.seq());
  assert.equal(r.c.press(), false, 'nor while it tunes');
  assert.deepEqual(r.sent, [START]);
  assert.match(r.last(), /transmitting/);
  assert.deepEqual(r.hub.stop(1).sent, ['tune']);
  assert.deepEqual(r.sent, [START, STOP]);
  assert.equal(r.hub.sending(), true, 'on until the radio says it ended');
  r.c.state(TS(0, 8), 200);
  assert.equal(r.hub.sending(), false);
  assert.match(r.hub.take(), /Stopped the tune/);
  assert.match(r.last(), /The tune ended: Stopped/);
});

test('the carrier for an outside tuner: its end says the SWR; every refusal of its own in words', () => {
  const O7 = O.Err.BUSY, O9 = O.Err.TX_REFUSED;
  for (const [swr, want] of [[140, 'The carrier ended after 3 s: SWR 1.4.'], [600, 'The carrier ended after 3 s: SWR 6.0.'],
    [0, 'The carrier ended after 3 s: SWR not read.'], [0xFFFF, 'The carrier ended after 3 s: SWR over 10.']]) {
    const r = rig();
    r.c.press();
    r.c.state(TS(2), r.seq());
    r.c.state(Object.assign(TS(0, 0), { swr_x100: swr }), 200);
    assert.equal(r.last(), want);
    assert.equal(r.hub.sending(), false);
  }
  for (const [code, detail, want] of [[O7, 5, /under 2 s ago: wait/], [O7, 6, /3 tries without a match: wait 30 s/], [O9, 135, /no 7 W step is known on this band: set the power and key CW/]]) {
    const r = rig();
    r.c.press();
    r.c.error({ about_type: O.T.TUNER_CTL, about_seq: r.seq(), code, detail });
    assert.match(r.last(), want);
    assert.equal(r.c.busy(), false);
  }
});

test('a stop needs no control and works for a tune this page did not start', () => {
  const r = rig({ access: O.Access.LISTEN });
  assert.equal(r.c.press(), false);
  assert.match(r.last(), /Ask for control/);
  assert.deepEqual(r.sent, []);
  r.c.state(TS(2), 7);
  assert.equal(r.hub.label(), 'Tuning. Stop');
  r.hub.stop(1);
  assert.deepEqual(r.sent, [STOP]);
  assert.equal(r.c.leave(), false, 'leaving the page ends only its own tune');
});

test('a stored match: said, nothing shown as sending after the answer', () => {
  const r = rig();
  r.c.press();
  r.c.state(TS(0, 1), 9);
  assert.equal(r.hub.sending(), true, 'a push from before the start is not its answer');
  r.c.state(TS(0, 1), r.seq());
  assert.equal(r.hub.sending(), false);
  assert.match(r.last(), /stored match/);
  assert.equal(r.hub.take(), '');
});

test('every refusal in words, and the button is free again', () => {
  const says = [[7, 1, /transmitting/], [7, 2, /sweep/], [7, 3, /scan/], [7, 4, /change/], [9, 2, /TX lock on/], [9, 50, /TX disabled/],
    [9, 33, /SWR too high/], [9, 64, /channel/], [9, 129, /relays failed/], [9, 130, /not tested/], [9, 131, /range/], [9, 132, /28 MHz/],
    [9, 133, /Watt protection/], [9, 134, /setting/], [9, 136, /PA cools/], [14, 0, /receive-only/], [4, 0, /no control/], [7, 0, /busy/]];
  for (const [code, detail, want] of says) {
    const r = rig();
    r.c.press();
    assert.equal(r.c.error({ code, detail, about_type: O.T.TUNER_CTL, about_seq: r.seq() }), true);
    assert.match(r.last(), want, code + '/' + detail);
    assert.equal(r.hub.sending(), false);
    assert.equal(r.hub.take(), '', 'the one stop does not say a send ended');
    assert.equal(r.c.busy(), false);
    assert.equal(r.sent.length, 1, 'never sent again');
  }
  const r = rig();   // refused after its answer: the second ERROR has the start's sequence too
  r.c.press(); const q = r.seq();
  r.c.state(TS(2), q);
  r.c.error({ code: 7, detail: 3, about_type: O.T.TUNER_CTL, about_seq: q });
  assert.match(r.last(), /scan/);
  r.c.state(TS(0, 0), 3);
  assert.equal(r.hub.sending(), false);
  assert.equal(r.c.error({ code: 7, detail: 1, about_type: O.T.SCAN_CTL, about_seq: 1 }), false, "another message's");
});

test('a start refused after its answer: the reason stays when the TUNER_STATE behind it comes', () => {
  // the relays failed while they were being set (end 8, stopped); a scan started since (end 1, the last tune's own)
  for (const [code, detail, end, want] of [[9, 129, 8, /Not tuning: the tuner's relays failed/], [7, 3, 1, /Not tuning: a scan is running/]]) {
    const r = rig();
    r.c.press(); const q = r.seq();
    r.c.state(TS(2), q);
    r.c.error({ code, detail, about_type: O.T.TUNER_CTL, about_seq: q });
    r.c.state(TS(0, end), 90);
    assert.match(r.last(), want);
    assert.equal(r.hub.sending(), false);
    assert.equal(r.c.busy(), false);
    r.c.press(); r.c.state(TS(2), r.seq()); r.c.state(TS(0, 1), 91);
    assert.match(r.last(), /The tune ended: Matched/, 'the next tune says its own end');
  }
  const r = rig();   // an ERROR about another TUNER_CTL than the start: the tune is still this page's to end
  r.c.press(); r.c.state(TS(2), r.seq());
  r.c.error({ code: 7, detail: 0, about_type: O.T.TUNER_CTL, about_seq: r.seq() + 1 });
  assert.equal(r.c.leave(), true);
});

test('no answer: a stop goes out and the page says to look at the radio', () => {
  const r = rig();
  r.c.press();
  r.timers[0]();
  assert.deepEqual(r.sent, [START, STOP]);
  assert.match(r.last(), /didn't answer/);
  const ok = rig();
  ok.c.press(); ok.c.state(TS(2), ok.seq());
  ok.timers[0]();
  assert.deepEqual(ok.sent, [START], 'answered: the timer does nothing');
});

test('leaving or losing the page ends its tune, and a new session starts none', () => {
  const r = rig();
  r.c.press();
  assert.equal(r.c.leave(), true, 'before the answer too');
  assert.deepEqual(r.sent, [START, STOP]);
  r.c.closed();
  assert.equal(r.hub.sending(), false);
  r.hub.report('tune', true);
  assert.equal(r.hub.label(), 'Tuning. Stop at the radio', 'no stop left once the link closed');
  const n = rig();
  n.c.state(TS(2), -1);   // what a reconnect finds
  n.c.state(TS(0, 1), 5);
  assert.deepEqual(n.sent, []);
});

test('a radio without the capability bit: nothing is sent', () => {
  const r = rig({ caps2: O.Cap2.DIAG });
  assert.equal(r.c.press(), false);
  assert.equal(r.c.stop(), false);
  assert.deepEqual(r.sent, []);
  r.c.state(TS(2), 1);
  assert.equal(r.hub.label(), 'Tuning. Stop at the radio');
});

test('the page has one place that starts a tune, the button\'s own click, and a held Enter does not repeat it', () => {
  const ui = read('tuner-ui.js');
  assert.equal(ui.match(/\.press\(\)/g).length, 1);
  assert.match(ui, /\$\('tun-go'\)\.addEventListener\('click', \(\) => \{ if \(ctl\) \{ ctl\.press\(\)/);
  assert.match(ui, /\$\('tun-go'\)\.addEventListener\('keydown', e => \{ if \(e\.repeat\) e\.preventDefault\(\); \}\)/);
  for (const f of fs.readdirSync(path.join(__dirname, '..')).filter(x => x.endsWith('.js') && !['tuner.js', 'oproto.js', 'js8-words.js'].includes(x))) {
    const src = read(f);
    assert.doesNotMatch(src, /tun-go'\)\.(click|dispatchEvent)/, f);
    if (f !== 'demo.js') assert.doesNotMatch(src, /TUNER_CTL,/, f + ' sends TUNER_CTL');
  }
  const html = read('index.html');
  assert.match(html, /id="tun-go" disabled/);
  assert.match(html, /id="tun-ctl" hidden/);
});

// tuner-ui.js and txstop.js themselves on a stand-in page and session
async function page(caps2) {
  const target = o => { const on = {}; return Object.assign(o, { addEventListener(t, f) { (on[t] = on[t] || []).push(f); },
    fire(t, e) { (on[t] || []).forEach(f => f(Object.assign({ preventDefault() {}, stopPropagation() {} }, e))); } }); };
  const byId = {}, sent = [], fns = {};
  const document = target({ hidden: false, getElementById: id => byId[id] || (byId[id] = target({ textContent: '', dataset: {}, hidden: false, disabled: false, checked: false })) });
  const window = target({ Oproto: O, OprotoTuner: U });
  const ctx = vm.createContext({ window, document, setTimeout: () => ({ unref() {} }), clearTimeout() {} });
  for (const f of ['txstop.js', 'tuner-ui.js']) vm.runInContext(read(f), ctx);
  let seq = 40;
  const s = { connected: true, access: O.Access.CONTROL, has: () => true, has2: c => !!(caps2 & c), tuner: null, tunerSeq: -1,
    on(t, f) { fns[t] = f; }, send(type, f) { sent.push([type, f.action]); return ++seq; }, request: () => Promise.reject(new Error('no menu here')) };
  await window.pmrViews.connected(s);
  // Esc as app.js wires it: the keys of txstop.js on the one stop
  window.PmrTxStop.keys(document, byId['tun-go'], { stop: () => window.pmrTxStop.stop(), stopFirst() {} });
  return { $: document.getElementById, document, window, sent, state(f, q) { s.tunerSeq = q; fns.tuner(f); }, tune() { this.$('tun-go').fire('click'); this.state(TS(2), seq); } };
}

test('hiding or closing the page stops the tune it started, and only that one', async () => {
  const p = await page(O.Cap2.TUNE);
  p.tune();
  assert.deepEqual(p.sent, [START]);
  p.document.fire('visibilitychange');
  assert.deepEqual(p.sent, [START], 'shown again: nothing sent');
  p.document.hidden = true;
  p.document.fire('visibilitychange');
  assert.deepEqual(p.sent, [START, STOP], 'hidden');
  p.document.hidden = false;
  p.state(TS(0, 8), 200);
  p.tune();
  p.window.fire('pagehide');
  assert.deepEqual(p.sent, [START, STOP, START, STOP], 'closed');
  const q = await page(O.Cap2.TUNE);
  q.state(TS(2), 7);   // the radio's own key, or another client
  q.document.hidden = true;
  q.document.fire('visibilitychange');
  q.window.fire('pagehide');
  assert.deepEqual(q.sent, []);
});

test('Esc, the one Stop and the section\'s own Stop end a tune, on a radio that takes TUNER_CTL', async () => {
  for (const stop of [p => p.document.fire('keydown', { key: 'Escape' }), p => p.window.pmrTxStop.stop(), p => p.$('tun-stop').fire('click')]) {
    const p = await page(O.Cap2.TUNE);
    p.state(TS(2), 7);   // whoever started it
    assert.equal(p.window.pmrTxStop.label(), 'Tuning. Stop');
    stop(p);
    assert.deepEqual(p.sent, [STOP]);
  }
  const old = await page(0);
  old.state(TS(2), 7);
  assert.equal(old.window.pmrTxStop.label(), 'Tuning. Stop at the radio');
  old.document.fire('keydown', { key: 'Escape' });
  assert.deepEqual(old.sent, []);
});

test('a tune the radio does not answer is stopped after 2 s in a browser too: setTimeout is the page\'s, never the control\'s', () => {
  const real = globalThis.setTimeout, set = [], sent = [];
  globalThis.setTimeout = function (fn, ms) { 'use strict'; if (this !== undefined && this !== globalThis) throw new TypeError('Illegal invocation'); set.push([fn, ms]); };
  try {
    const s = { connected: true, access: O.Access.CONTROL, has2: () => true, send: (t, f) => { sent.push(f.action); return 1; } };
    const c = new U.Control(s, { hub: new Hub({ timer: null }), say() {} });
    assert.equal(c.press(), true); assert.deepEqual(set.map(x => x[1]), [U.ANSWER_MS]);
    set[0][0](); assert.deepEqual(sent, [1, 0], 'the start, then the stop');
  } finally { globalThis.setTimeout = real; }
});
