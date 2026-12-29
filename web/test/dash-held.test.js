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
    ['operate/receive', 'digital/ft8', 'digital/js8', 'digital/keyboard', 'operate/cw', 'channels/channels', 'settings/app']);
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

test('TX lock has its key on every page that may transmit, and says what the radio says', async () => {
  const app = read('app.js'), from = app.indexOf('  let locked = null;'), part = app.slice(from, app.indexOf('  function showAccess(', from));
  assert.ok(from > 0);
  const k = { setAttribute(n, v) { this[n] = v; } }, asked = [], said = [];
  let caps = 4, item = { item: 16553, value: 1 };
  const session = { connected: true, has: c => !!(caps & c), request: (type, f) => { asked.push([type, f]); return item ? Promise.resolve(item) : Promise.reject(new Error('no')); } };
  const api = vm.runInNewContext('(() => {' + part + ' return { askLock, lockIs }; })()', { TX_LOCK: 16553, session, $: () => k, control: () => true, say: t => said.push(t), O: { Cap: { PTT: 4 }, T: { SET_GET: 1, SET_VALUE: 2, SETTING: 3 } } });
  const rest = () => new Promise(r => setImmediate(r));
  api.askLock(); await rest();
  assert.deepEqual([k.hidden, k.textContent, k['aria-pressed'], asked[0][0]], [false, 'TX lock on', 'true', 1]);
  item = { item: 16553, value: 0 };
  k.onclick(); await rest();
  assert.equal(asked[1][0], 2); assert.equal(asked[1][1].value, 0);
  assert.deepEqual([k.textContent, k['aria-pressed']], ['TX lock off', 'false']);
  api.lockIs({ item: 5, value: 1 });
  assert.equal(k.textContent, 'TX lock off', 'another row is not the lock');
  item = null;
  k.onclick(); await rest();
  assert.match(said[0], /was not changed/); assert.equal(k.textContent, 'TX lock off');
  caps = 0;
  api.askLock();
  assert.equal(k.hidden, true, 'a page that cannot transmit has no such key');
});
