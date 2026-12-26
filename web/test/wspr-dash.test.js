// SPDX-License-Identifier: GPL-3.0-or-later
// app-small: the WSPR beacon view (wspr.js, wspr-ui.js) against the demo radio. X1TEST in AA00 is made up.
'use strict';
const test = require('node:test');
const assert = require('node:assert/strict');
const fs = require('node:fs');
const path = require('node:path');
const vm = require('node:vm');
const O = require('../oproto.js'), F = require('../ft8.js'), W = require('../wspr.js'), N = require('../nav.js');
const { Session } = require('../link.js'), { DemoRadio, DemoTransport } = require('../demo.js');
const { askRig, pluginWindow, same } = require('./fixtures/ask.js');
const flush = async () => { for (let i = 0; i < 12; i++) await new Promise(r => setImmediate(r)); };
const T = O.T;

// The page's own scripts over a small stand-in document; asked: each question's words (ask.js); say(answer) sets what it answers
function page() {
  const byId = {}, asked = [];
  const el = () => ({ children: [], value: '', disabled: false, hidden: false, className: '', textContent: '', append(...c) { this.children.push(...c); } });
  const document = { getElementById: id => byId[id] || (byId[id] = el()), createElement: el };
  const window = { Oproto: O, OprotoFt8: F, OprotoWspr: W, PmrStrip: require('../strip.js'), answer: true };
  window.pmrAsk = Object.assign(async t => { asked.push(t); return window.answer; }, { same });
  pluginWindow(window);   // as in the desktop app: nothing here may lean on window.confirm
  const ctx = vm.createContext({ window, document, setTimeout, clearTimeout });
  for (const f of ['txstop.js', 'wspr-ui.js']) vm.runInContext(fs.readFileSync(path.join(__dirname, '..', f), 'utf8'), ctx);
  return { $: document.getElementById, window, asked };
}

// opts: the demo radio's; control false leaves the link listen-only. ready: on 20 m WSPR, the clock and the station set
async function start(opts) {
  opts = Object.assign({ control: true, ready: true }, opts);
  const clock = { t: 1000 }, radio = new DemoRadio(opts), p = page(), out = [];
  const join = async () => {
    const t = new DemoTransport({ radio, now: () => clock.t, auto: false }), write = t.write.bind(t);
    const s = new Session(t, { name: 'node test', now: () => clock.t });
    t.write = b => { for (const fr of new O.Decoder().feed(b, 0)) if (fr.type === T.WSPR_CTL) out.push(O.decodePayload(fr.type, fr.payload)); write(b); };
    await s.open();
    if (opts.control) { s.askControl(); await flush(); radio.operatorAccept(); await flush(); }
    p.window.pmrTxStop.link = () => s;
    p.window.pmrViews.connected(s); await flush();
    return s;
  };
  const w = Object.assign(p, { clock, radio, out, join, s: await join() });
  w.run = async sec => { for (let i = 0; i < sec * 10; i++) { clock.t += 100; radio.tick(clock.t); } await flush(); };
  w.set = async (id, v) => { p.$(id).value = String(v); await p.$(id).onchange(); await flush(); };
  if (opts.control && opts.ready) {
    await w.set('wspr-band', 14095600);
    p.$('wspr-call').value = 'x1test'; p.$('wspr-grid').value = 'aa00'; await p.$('wspr-save').onclick();
    await p.$('wspr-clock').onclick(); await w.run(1);
  }
  return w;
}
const press = async (w, id) => { await w.$(id).onclick(); await flush(); };

test('the view: beside FT8 and JS8, shown only when the radio reports the bit, and an empty one says why', async () => {
  const v = N.view('digital/wspr');
  assert.deepEqual([v.name, v.sections, N.parse('#digital/wspr')], ['WSPR', ['wspr'], 'digital/wspr']);
  assert.match(v.none, /older version, or a receive-only one/);
  assert.equal((await start({ ready: false })).$('wspr').hidden, false);
  assert.equal((await start({ ready: false, caps2: 0 })).$('wspr').hidden, true);
  assert.equal((await start({ ready: false, rxOnly: true })).$('wspr').hidden, true);
});

test('the demo radio finds the beacon\'s dials from the start: wspr.js loads before demo.js', () => {
  const html = fs.readFileSync(path.join(__dirname, '../index.html'), 'utf8'), at = f => html.indexOf('<script src="' + f + '"></script>');
  assert.ok(at('oproto.js') >= 0 && at('oproto.js') < at('wspr.js') && at('wspr.js') < at('demo.js') && at('demo.js') < at('wspr-ui.js'));
});

test('the band puts the radio in WSPR mode on the dial; the station and the clock are the radio\'s', async () => {
  const w = await start();
  assert.equal(w.radio.menu.find(m => m.item === O.MODE_ROW).value, W.ROW);
  assert.equal(w.radio.state.rx_hz, 14095600);
  assert.equal(w.$('wspr-dial').textContent, '14.0956 MHz');
  assert.deepEqual(w.radio.station, { call: 'X1TEST', grid: 'AA00' });
  assert.equal(w.$('wspr-station').textContent, 'The radio has X1TEST in AA00.');
  assert.equal(w.$('wspr-why').textContent, '');
  assert.equal(w.$('wspr-start').disabled, false);
});

test('what is missing is said in the order the radio finds it, with Start shut', async () => {
  const w = await start({ ready: false }), why = () => w.$('wspr-why').textContent;
  await w.run(1); assert.match(why(), /not in WSPR mode/); assert.equal(w.$('wspr-start').disabled, true);
  await w.set('wspr-band', 14095600); await w.run(1); assert.match(why(), /clock is not set/);
  await w.$('wspr-clock').onclick(); await w.run(1); assert.match(why(), /no call sign and grid/);
  w.$('wspr-call').value = 'X1TEST'; w.$('wspr-grid').value = 'AA00'; await w.$('wspr-save').onclick();
  await w.s.setState({ rx_hz: 14074000, tx_hz: 14074000 }); await w.run(1); assert.match(why(), /not on a WSPR frequency/);
  await w.set('wspr-band', 14095600); await w.run(1); assert.equal(why(), '');
  assert.equal(w.out.length, 0);
});

test('a start asks once, with the power, the dial, how often and for how long; no sends nothing', async () => {
  const w = await start();
  await w.set('wspr-power', 5); await w.set('wspr-every', 5); await w.set('wspr-hours', 4);
  w.window.answer = false; await press(w, 'wspr-start');
  assert.equal(w.asked.length, 1); assert.equal(w.out.length, 0); assert.equal(w.$('wspr-msg').textContent, 'Not started.');
  for (const part of ['0.5 W', '14.0956 MHz', 'every 5', '4 hours', '1 min 51 s', 'Stop or Esc']) assert.ok(w.asked[0].includes(part), part + ' in: ' + w.asked[0]);
  w.window.answer = true; await press(w, 'wspr-start');
  assert.equal(w.asked.length, 2);
  assert.deepEqual(w.out, [{ action: 1, every: 5, hours: 4, dw: 5, tone: 0 }]);
});

test('waiting, sending with the time left, the last send\'s watts and SWR, and Stop, in words', async () => {
  const w = await start();
  await press(w, 'wspr-start');
  assert.match(w.$('wspr-run').textContent, /^Waiting for the next slot\. Next beacon in \d:\d\d\.$/);
  assert.match(w.$('wspr-plan').textContent, /^One slot in 10 at 1 W, for another 2 hours\. Started from an app\.$/);
  assert.equal(w.window.pmrTxStop.label(), 'Sending WSPR beacons. Stop');
  while (w.radio.wsprPlan.run !== 3) await w.run(1);
  assert.match(w.$('wspr-run').textContent, /^Sending on 1503 Hz: 1:5\d left\.$/);
  await w.run(115);
  assert.match(w.$('wspr-last').textContent, /^Last beacon: 1 W, SWR 1\.30\. 1 sent/);
  await press(w, 'wspr-stop'); await w.run(1);
  assert.equal(w.out[w.out.length - 1].action, 0);
  assert.equal(w.$('wspr-run').textContent, 'Beacon off.');
  assert.equal(w.$('wspr-plan').textContent, 'It stopped: a program stopped it.');
  assert.equal(w.window.pmrTxStop.label(), 'Hold to transmit');
});

test('Send one is action 2, and it ends by itself', async () => {
  const w = await start();
  await press(w, 'wspr-one');
  assert.match(w.asked[0], /^Send one WSPR beacon at up to 1 W on 14\.0956 MHz\?/);
  assert.equal(w.out[0].action, 2);
  assert.match(w.$('wspr-plan').textContent, /^One beacon only, at 1 W\./);
  await w.run(240);
  assert.equal(w.$('wspr-plan').textContent, 'The beacon was sent.');
});

test('the one stop (the bar\'s button and Esc) ends a beacon that waits for its slot', async () => {
  const w = await start();
  await press(w, 'wspr-start');
  const r = w.window.pmrTxStop.stop(); await flush();
  assert.ok(r.sent.includes('wspr'));
  assert.equal(w.radio.wsprPlan, null);
  assert.equal(w.window.pmrTxStop.label(), 'Hold to transmit');
});

test('TX lock on, listen-only and a receive-only build are each refused in words', async () => {
  const w = await start();
  w.radio.menu.find(m => m.item === 16553).value = 1; await w.run(1);
  assert.match(w.$('wspr-why').textContent, /^TX lock is on/); assert.equal(w.$('wspr-start').disabled, true);
  await press(w, 'wspr-start'); assert.deepEqual([w.asked.length, w.out.length], [0, 0]);
  // the lock came on between the page's last word and the press: the radio refuses, and its reason is shown
  w.radio.menu.find(m => m.item === 16553).value = 0; await w.run(1);
  w.radio.menu.find(m => m.item === 16553).value = 1; await press(w, 'wspr-start');
  assert.match(w.$('wspr-msg').textContent, /^Not started\. TX lock is on/); assert.equal(w.radio.wsprPlan, null);

  const l = await start({ control: false });
  await l.run(1);
  assert.match(l.$('wspr-why').textContent, /^Listen only: .*Ask for control first\.$/); assert.equal(l.$('wspr-start').disabled, true);
  await press(l, 'wspr-start'); assert.deepEqual([l.asked.length, l.out.length], [0, 0]);
  assert.equal(l.$('wspr-stop').disabled, false);   // a stop needs no control
  await press(l, 'wspr-stop'); assert.equal(l.out[0].action, 0);

  for (const [code, re] of [[O.Err.RX_ONLY, /receive only/], [O.Err.LISTEN_ONLY, /only listen/], [O.Err.NOT_ON_LINK, /only listen/], [O.Err.BUSY, /busy/]]) {
    assert.match(W.refused({ code }), re);
  }
});

test('nothing starts by itself: not on a connect, a reconnect, or a report from the radio', async () => {
  const w = await start();
  assert.equal(w.out.length, 0);
  await press(w, 'wspr-start'); assert.equal(w.out.length, 1);
  await w.s.t.pull(); w.window.pmrViews.closed(); await flush();
  assert.equal(w.radio.wsprPlan, null); assert.equal(w.$('wspr').hidden, true);
  w.s = await w.join(); await w.run(300);
  assert.deepEqual([w.out.length, w.asked.length], [1, 1]);
  assert.equal(w.$('wspr-run').textContent, 'Beacon off.');
  assert.match(w.$('wspr-plan').textContent, /left or lost control/);
});

test('the dials are the radio\'s own, and the words cover every reason it gives', () => {
  const src = fs.readFileSync(path.join(__dirname, '../../firmware/uikeys/uikeys.c'), 'utf8');
  const own = /1836600, 3568600, 0,[^}]*/.exec(src)[0].split(',').map(x => +x.trim()).filter(Boolean);
  assert.deepEqual(W.DIALS.map(d => d[1]), own);
  const glue = fs.readFileSync(path.join(__dirname, '../../uhsdr/mchf-eclipse/drivers/pmr171/pmr171_wspr_glue.c'), 'utf8')
    + fs.readFileSync(path.join(__dirname, '../../firmware/txrefuse/txrefuse.c'), 'utf8');
  for (const t of W.REASONS.keys()) assert.ok(glue.includes('"' + t + '"'), t);
  assert.match(W.reason('Needs USB or LSB with DIG audio'), /older version needs/);   // a radio on test.15 or before
  assert.equal(W.reason('Not with Crypt on'), 'Not with Crypt on.');   // any other: the radio's words
  assert.equal(W.STOPS.length, 13);
  assert.equal(W.stopLine({ run: 0, stop: 9, flags: 0, text: 'Beacon off: it read 2 W, not 1' }), 'It stopped: it read 2 W, not 1.');
  assert.equal(W.stopLine({ run: 0, stop: 40, flags: 0, text: '' }), 'It stopped: reason 40.');
});

// ---- app-ask: the question is the page's own, and what it was about must still stand at the yes ----
async function asking(opts) {
  const w = await start(opts), a = askRig();
  w.window.pmrAsk = a.ask; w.a = a;
  w.starts = () => w.out.filter(f => f.action).length;
  w.press = async (id, n) => { for (let i = 0; i < (n || 1); i++) w.$(id).onclick(); await flush(); };
  return w;
}
test('a start waits for the page\'s yes; Cancel, Escape and a second press start nothing', async () => {
  for (const [id, yes, action] of [['wspr-start', 'Start the beacons', 1], ['wspr-one', 'Send one beacon', 2]]) {
    const w = await asking();
    await w.press(id, 2); assert.deepEqual([w.a.shown.length, w.starts()], [1, 0], 'a double press asks once');
    w.a.cancel(); await flush(); assert.deepEqual([w.starts(), w.$('wspr-msg').textContent], [0, 'Not started.']);
    await w.press(id); w.a.escape(); await flush(); assert.equal(w.starts(), 0);
    await w.press(id); w.a.press(yes); w.$(id).onclick(); await flush();   // and pressed again while the start is on its way
    assert.equal(w.a.words(), null); assert.deepEqual(w.out.filter(f => f.action).map(f => f.action), [action]);
  }
});

test('a yes to one band never starts on another: the dial is read again after it', async () => {
  const w = await asking();
  await w.press('wspr-start'); assert.match(w.a.words(), /on 14\.0956 MHz/);
  w.radio.state.rx_hz = w.radio.state.tx_hz = 7038600;   // turned at the radio, and the page not told yet
  w.a.press('Start the beacons'); await flush();
  assert.equal(w.starts(), 0); assert.match(w.$('wspr-msg').textContent, /^Not started: the radio is on 7\.0386 MHz now, not 14\.0956 MHz\./);
  await w.press('wspr-start'); assert.match(w.a.words(), /on 7\.0386 MHz/, 'and asked for this one');
  w.a.press('Start the beacons'); await flush(); assert.equal(w.radio.wsprPlan.hz, 7038600);
});

test('control lost, the link gone or Stop pressed behind the question: nothing starts', async () => {
  for (const [what, move, says] of [['control', w => { w.s.access = O.Access.LISTEN; }, /control went/], ['link', w => w.window.pmrViews.closed(), /link or control went/],
    ['the bar\'s Stop', w => w.window.pmrTxStop.stop(), /Stop was pressed/], ['Stop', w => w.$('wspr-stop').onclick(), /Stop was pressed/]]) {
    const w = await asking(); await w.press('wspr-start'); move(w); w.a.press('Start the beacons'); await flush();
    assert.equal(w.starts(), 0, what); assert.match(w.$('wspr-msg').textContent, says, what);
  }
  const w = await asking(); await w.press('wspr-start'); w.a.press('Start the beacons'); w.$('wspr-stop').onclick();   // while the dial is read again
  await flush(); assert.equal(w.starts(), 0, 'Stop just after the yes');
});

test('Start and Send one are shut while a Band change is on its way', async () => {
  const w = await asking(); w.$('wspr-band').value = '7038600';
  const p = w.$('wspr-band').onchange();
  assert.deepEqual([w.$('wspr-start').disabled, w.$('wspr-one').disabled, w.$('wspr-why').textContent], [true, true, 'The band is changing.']);
  w.$('wspr-start').onclick(); await p; await flush(); assert.equal(w.a.words(), null);
  assert.equal(w.$('wspr-start').disabled, false); await w.press('wspr-start'); assert.match(w.a.words(), /on 7\.0386 MHz/);
});

test('the question says that nobody needs to be there, and that the power is the most it sends', () => {
  for (const one of [true, false]) assert.match(W.ask({ one, every: 5, hours: 2, dw: 50, hz: 14095600 }), /at up to 5 W on 14\.0956 MHz\? The radio transmits by itself, also with nobody there,/);
});
