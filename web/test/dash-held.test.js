'use strict';
// Inside Dashboard the page listens and tunes. What can't work there has no way to it (nav.js AWAY, menu.js), the strip
// says what is true, and red is only for what is on the air. Places and what is really drawn: tools/layout-check.js, the
// sizes with a d (tools/layout-door.js). Each half is asked of the page by itself too, where everything stays.
const test = require('node:test');
const assert = require('node:assert/strict');
const fs = require('node:fs'), path = require('node:path'), vm = require('node:vm');
const read = f => fs.readFileSync(path.join(__dirname, '..', f), 'utf8');
const html = read('index.html');
const S = require('../strip.js');

function nav(door) {
  const w = { radioPage: door ? { send() {} } : undefined };
  vm.runInNewContext(read('nav.js'), { window: w });
  return w.PmrNav;
}
const GONE = ['operate/spots', 'operate/satellites', 'operate/panel', 'digital/wspr', 'digital/pictures', 'settings/radio',
  'radio/connection', 'radio/update', 'radio/gps', 'radio/sweep', 'radio/keys'];

test('inside Dashboard no key or tile leads to a page that cannot work, and Settings opens This app', () => {
  const N = nav(true), M = require('../menu.js');
  assert.deepEqual([...N.AWAY].sort(), [...GONE].sort());
  for (const a of GONE) assert.equal(N.away(a), true, a);
  assert.deepEqual(Array.from(N.kept(N.BAR), t => t.addr),
    ['operate/receive', 'digital/ft8', 'digital/js8', 'digital/keyboard', 'operate/cw', 'channels/channels', 'log/log', 'settings/app']);
  assert.deepEqual(Array.from(N.kept(M.TILES), t => t.name), ['FT8 and FT4', 'JS8', 'Text modes', 'CW', 'Channels', 'Log', 'Settings']);
});

test('inside Dashboard an address of such a page opens Radio, connected or not; the others open as ever', () => {
  const N = nav(true);
  for (const a of GONE.concat('', 'junk')) for (const on of [true, false]) assert.equal(N.start('#' + a, on), 'operate/receive', a + ' ' + on);
  assert.equal(N.start('#log/contest', false), 'log/contest');
});

test('by itself the page has them all', () => {
  const N = nav(false), M = require('../menu.js');
  for (const a of GONE) assert.equal(N.away(a), false, a);
  assert.equal(N.kept(N.BAR), N.BAR);
  assert.equal(N.kept(M.TILES).length, 13);
  assert.equal(N.start('#radio/update', true), 'radio/update');
  assert.equal(N.start('', false), 'radio/connection');
});

test('the strip says a side once, and steps as steps', () => {
  const l = o => S.labels(Object.assign({ filter: '3 kHz' }, o));
  assert.equal(l({ mode: 'USB', sideband: 'USB' }).mode, 'USB');
  assert.equal(l({ mode: 'LSB', sideband: 'LSB' }).mode, 'LSB');
  assert.equal(l({ mode: 'USB', sideband: 'LSB' }).mode, 'USB LSB');
  assert.equal(l({ mode: 'FT8', sideband: 'USB' }).mode, 'FT8 USB');
  assert.equal(l({ power: '5', watts: true }).power, '5 W');
  assert.equal(l({ power: '5', watts: false }).power, 'Step 5');
});

test('control that cannot send is called Listen and tune', () => {
  const app = read('app.js'), at = app.indexOf('if (access === O.Access.CONTROL) {\n      const sends = session.has(O.Cap.PTT);');
  assert.ok(at > 0);
  const part = app.slice(at, app.indexOf('\n    }\n', at) + 7), run = (caps, inDash, whole) => {
    const el = {}, $ = id => (el[id] = el[id] || {}), ui = new Proxy({}, { get: (_, id) => $(id) });
    vm.runInNewContext(part, { access: 2, O: { Access: { CONTROL: 2 }, Cap: { PTT: 4 } }, session: { has: c => !!(caps & c) }, $, ui, inDash, wholeDash: () => !!whole, LATER: 'later' });
    return el;
  };
  assert.equal(run(4, false)['dash-ctl'].textContent, 'You have control');
  assert.equal(run(4, false)['access-text'].textContent, 'You have control of the radio.');
  for (const inDash of [true, false]) {
    const el = run(0, inDash);
    assert.equal(el['dash-ctl'].textContent, 'Listen and tune');
    assert.match(el['access-text'].textContent, /can’t transmit/);
    assert.doesNotMatch(el['ptt-why'].textContent, /control/);
  }
  const cable = run(4, true, true);   // there with the radio on the cable: as in the app's own window
  assert.equal(cable['dash-ctl'].textContent, 'You have control');
  assert.equal(cable['access-text'].textContent, 'You have control of the radio.');
  assert.equal(cable['ptt-why'].textContent, 'You have control.');
});

test('a transmit mark is ink and dashed while quiet, and red only with its slot on the air', () => {
  const rule = sel => { const i = html.indexOf('\n' + sel + ' {'); assert.ok(i > 0, sel); return html.slice(i, html.indexOf('}', i)); };
  assert.match(rule('.ft8-mk.t'), /border-color: var\(--ink\); border-style: dashed/);
  assert.match(rule('.js8-mk'), /dashed var\(--ink\)/);
  assert.match(rule('.js8-mk span'), /color: var\(--ink\)/);
  assert.match(html, /:root:has\(#ft8-slot\.tx\) \.ft8-mk\.t, :root:has\(#js8-slot\.tx\) \.js8-mk \{ border-color: var\(--tx\); border-style: solid; \}/);
  assert.match(html, /:root\[data-held\] :is\(\.ft8-mk, \.js8-mk, \.slot\) \{ --tx: var\(--ink\); --alarm: var\(--ink\); \}/);
});

// The page's own code between two of its lines, run with what it uses made up.
const app = read('app.js');
const part = (from, to) => { const i = app.indexOf(from); assert.ok(i > 0, from); return app.slice(i, app.indexOf(to, i)); };
const rest = () => new Promise(r => setImmediate(r));
function lockKey(value) {
  const k = { setAttribute(n, v) { this[n] = v; } }, w = { k, value, caps: 4, now: 1e6, asked: [], said: [], timers: new Map(), stops: 0, on: null, no: [] };
  const session = { connected: true, has: c => !!(w.caps & c), request: (type, f) => {
    w.asked.push([type, f.value]);
    if (w.no.length) return Promise.reject(w.no.shift());
    if (type === 2) w.value = f.value;
    return Promise.resolve({ item: 16553, value: w.value });
  } };
  w.api = vm.runInNewContext('(() => {' + part('  let locked = null, sure = 0, sureAt = 0;', '  function showAccess(') + ' return { askLock, lockIs }; })()', { TX_LOCK: 16553, session, $: () => k, control: () => true,
    say: t => w.said.push(t), txHub: { current: () => w.on }, oneStop: () => { w.stops++; w.on = null; }, Date: { now: () => w.now },
    setTimeout: (f, ms) => { const id = w.timers.size + 1; w.timers.set(id, [f, ms]); return id; }, clearTimeout: id => w.timers.delete(id),
    O: { Cap: { PTT: 4 }, Err: { BUSY: 7 }, T: { SET_GET: 1, SET_VALUE: 2, SETTING: 3 } } });
  w.fire = ms => { for (const [id, [f, t]] of [...w.timers]) if (t === ms) { w.timers.delete(id); f(); } };
  return w;
}

test('TX lock has its key on every page that may transmit, and says what the radio says', async () => {
  const w = lockKey(1), k = w.k;
  w.api.askLock(); await rest();
  assert.deepEqual([k.hidden, k.textContent, k['aria-pressed'], w.asked[0][0]], [false, 'TX lock on', 'true', 1]);
  w.api.lockIs({ item: 5, value: 0 });
  assert.equal(k.textContent, 'TX lock on', 'another row is not the lock');
  w.caps = 0;
  w.api.askLock();
  assert.equal(k.hidden, true, 'a page that cannot transmit has no such key');
});

test('TX lock goes off at a second tap within 3 s, never at one', async () => {
  const w = lockKey(1), k = w.k, sets = () => w.asked.filter(a => a[0] === 2).length;
  w.api.askLock(); await rest();
  k.onclick(); await rest();
  assert.deepEqual([k.textContent, sets(), w.value], ['Tap again: TX lock off', 0, 1]);
  w.fire(3000);
  assert.equal(k.textContent, 'TX lock on', 'the question goes by itself');
  k.onclick(); await rest();
  assert.equal(sets(), 0, 'and the next tap asks anew');
  w.api.lockIs(null); w.api.lockIs({ item: 16553, value: 1 });   // another radio meanwhile
  k.onclick(); await rest();
  assert.equal(sets(), 0, 'the question was about the radio before');
  w.now += 100;
  k.onclick(); await rest();
  assert.deepEqual([k.textContent, sets(), w.value], ['Tap again: TX lock off', 0, 1], 'a double tap is one tap');
  w.now += 400;
  k.onclick(); await rest();
  assert.deepEqual([k.textContent, sets(), w.value, w.stops], ['TX lock off', 1, 0, 0]);
});

test('TX lock on ends what is sent first, then sets the lock', async () => {
  const busy = () => Object.assign(new Error('busy'), { code: 7 });
  let w = lockKey(0);
  w.api.askLock(); await rest();
  w.on = { id: 'ft8' }; w.no = [busy()];   // the radio still ends it
  w.k.onclick();
  assert.equal(w.stops, 1, 'one tap');
  await rest(); w.fire(300); await rest();
  assert.deepEqual([w.value, w.k.textContent, w.stops, w.said], [1, 'TX lock on', 1, []]);
  w = lockKey(0);   // a send that this page doesn't know of
  w.api.askLock(); await rest();
  w.no = [busy()];
  w.k.onclick(); await rest();
  assert.equal(w.stops, 1);
  w.fire(300); await rest();
  assert.equal(w.value, 1);
  w = lockKey(0);
  w.api.askLock(); await rest();
  w.no = Array.from({ length: 6 }, busy);
  w.k.onclick();
  for (let n = 0; n < 8; n++) { await rest(); w.fire(300); }
  assert.deepEqual([w.value, w.k.textContent, w.said.length], [0, 'TX lock off', 1]);
  assert.match(w.said[0], /was not changed/);
});

test('a talk key held while the page stood still for 2 s: no PTT on goes out, and the key shows let go', () => {
  const O = require('../oproto.js'), sent = [], shown = [];
  let now = 0, timer;
  const keep = new O.PttKeepAlive(on => sent.push(on)), ctx = { session: { keep, pttTick: () => keep.tick(now) }, inDash: true, ticker: null, pttHeld: {}, setInterval: f => { timer = f; return 1; }, clearInterval() {}, txHub: { report: (id, on) => shown.push([id, on]) } };
  vm.runInNewContext(part('  function startTicker() {', '  let pttClient') + '\nstartTicker();', ctx);
  keep.press(0);
  for (now = 0; now <= 1000; now += 250) timer();
  assert.deepEqual([sent, shown], [[1, 1, 1, 1, 1], []]);
  now = 3000;
  for (let n = 0; n < 5; n++) { timer(); now += 250; }
  assert.deepEqual([sent.slice(5), shown, ctx.pttHeld, keep.held], [[0], [['ptt', false]], null, false]);
});
