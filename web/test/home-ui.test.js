'use strict';
// "My radio at home": the transport to it, its place in the Connect choice, and how what isn't available from here reads.
const test = require('node:test');
const assert = require('node:assert');
const O = require('../oproto.js');
const { Session, NativeTransport } = require('../link.js');
const R = require('../relink.js');
const H = require('../home-ui.js');

const USB = { path: '/dev/ttyACM0', vid: 0x5680, pid: 0x5740, serial: 'R1' };
class Channel {}
function bridge(ports) {
  const calls = [];
  return { Channel, calls, invoke: async (cmd, args) => { calls.push([cmd, args]); return cmd === 'serial_find' ? ports : 3; } };
}

test('Connect offers the radios on USB and the ones at home, by name', async () => {
  let asked = null;
  const t = await NativeTransport.pick(async l => { asked = l; return l[1]; }, bridge([USB]), ['House']);
  assert.deepEqual(asked.map(p => p.home || p.path), ['/dev/ttyACM0', 'House']);
  assert.equal(t.label, 'radio at home (House)');
});
test('with one road there is no question', async () => {
  const no = () => assert.fail('asked');
  assert.equal((await NativeTransport.pick(no, bridge([]), ['House'])).far, true);
  assert.equal((await NativeTransport.pick(no, bridge([USB]), [])).far, false);
  await assert.rejects(NativeTransport.pick(no, bridge([])), /No radio found on USB/);
});
test('a radio at home opens by its name, and the hub at this end takes the rest', async () => {
  const b = bridge([]), t = await NativeTransport.pick(null, b, ['House']);
  await t.open();
  await t.write(new Uint8Array([1]));
  const [cmd, args] = b.calls[1];
  assert.equal(cmd, 'home_open');
  assert.equal(args.name, 'House');
  assert.equal(b.calls[2][0], 'hub_write');
});
test('a line that breaks is found again; one ended at home says why and is not', async () => {
  for (const [e, want] of [[{ kind: 'lost', why: 'The line broke.', again: true }, 'lost'], [{ kind: 'lost', why: 'You were cut off.', again: false }, 'home: You were cut off.']]) {
    const b = bridge([]), t = await NativeTransport.pick(null, b, ['House']);
    let why = null;
    t.onClose = w => { why = w; };
    await t.open();
    b.calls.find(c => c[0] === 'home_open')[1].events.onmessage(e);
    assert.equal(why, want);
  }
  const home = { home: 'House', vid: 'home', pid: 'House' };
  assert.ok(R.findable(home) && R.same(home, { ...home }) && !R.same(home, { home: 'Cabin', vid: 'home', pid: 'Cabin' }) && !R.same(home, USB));
  assert.match(R.dropText(home, true), /at home/);
});
test('while the radio at home is looked for from away the page says so, and a stop reaches the app at once', async () => {
  let no;
  const calls = [], b = { Channel: class {}, invoke: (cmd, args) => { calls.push([cmd, args]); return cmd === 'home_open' ? new Promise((_, r) => { no = r; }) : Promise.resolve(); } };
  const t = new NativeTransport({ home: 'House', vid: 'home', pid: 'House' }, 115200, b), said = [];
  t.onLooks = w => said.push(w);
  const opened = t.open();
  assert.equal(calls[0][1].byHand, true);
  calls[0][1].events.onmessage({ kind: 'looks', why: 'Looking.' });
  assert.deepEqual(said, ['Looking.']);
  t.halt();
  assert.deepEqual(calls.at(-1), ['home_stop', {}]);
  await t.close();
  assert.equal(calls.filter(c => c[0] === 'home_stop').length, 2);
  calls[0][1].events.onmessage({ kind: 'looks', why: 'Late.' });
  assert.equal(said.length, 1);
  no({ why: 'Stopped.', again: false });
  await assert.rejects(opened, e => e.closed && e.over);
  // once the line is there it ends as ever, and a cable has nothing to stop
  const open = new NativeTransport({ home: 'House', vid: 'home', pid: 'House' }, 115200, { Channel: class {}, invoke: async (cmd, a) => { calls.push([cmd, a]); return 7; } });
  open.quiet = true;
  await open.open();
  assert.equal(calls.at(-1)[1].byHand, false);
  await open.close();
  assert.equal(calls.at(-1)[0], 'hub_close');
  const app = require('node:fs').readFileSync(require('node:path').join(__dirname, '../app.js'), 'utf8');
  assert.match(app, /const stopAuto = [^;]*;\s*if \(session && session\.t\.far\) session\.t\.halt\(\);/, 'Disconnect during a try of its own');
  assert.match(app, /transport\.onLooks = /);
});
test('a pairing that could not be saved for connecting from away says so', async () => {
  const el = () => ({ value: '', textContent: '', append() {}, replaceChildren() {}, setAttribute() {}, addEventListener() {} });
  const els = {}, get = id => (els[id] = els[id] || el());
  const ui = H.setup({ getElementById: get, createElement: el }, { invoke: cmd => Promise.resolve(cmd === 'home_pair' ? { homes: ['House'], note: 'Paired, for the home network only.' } : []) }, () => null);
  Object.assign(get('home-name'), { value: 'House' });
  Object.assign(get('home-address'), { value: '192.168.1.20' });
  get('home-code').value = '12345678';
  await ui.add();
  assert.equal(get('home-text').textContent, 'Paired, for the home network only.');
});
test('a radio at home is tried again after 3, 5, 10, 30, then every 60 s, until the home end says no more', async () => {
  const R = require('../relink.js');
  const run = async (o, had) => {
    const waits = [], o2 = { why: 'lost', had, last: { home: 'House', vid: 'home', pid: 'House' }, ports: () => { throw new Error('no port to watch'); },
      sleep: async ms => { waits.push(ms / 1000); }, reconnect: async () => o.up(waits.length), stop: () => !!o.stop && o.stop(waits.length),
      over: () => !!o.over && o.over(waits.length), session: () => ({ connected: true, access: 0, askControl: async () => {} }) };
    return [await R.rejoin(o2), waits];
  };
  assert.deepEqual(await run({ up: n => n === 7 }, false), ['back', [3, 5, 10, 30, 60, 60, 60]]);
  assert.deepEqual(await run({ up: n => n === 1 }, true), ['asked', [3]]);
  assert.deepEqual(await run({ up: () => false, over: n => n === 2 }, false), ['over', [3, 5]]);
  assert.deepEqual(await run({ up: () => true, stop: n => n === 1 }, false), ['stopped', [3]]);
  const port = { home: 'House' };
  assert.equal(R.dropText(port, true, 'The app on the computer at home was closed.'), 'The app on the computer at home was closed. It reconnects by itself; Disconnect stops that.');
  assert.match(R.dropText(port, true, ''), /^The line to the radio at home broke\. It reconnects/);
});

test('why a line can not be opened comes with whether to try on', async () => {
  const { NativeTransport } = require('../link.js');
  for (const again of [true, false]) {
    const t = new NativeTransport({ home: 'House', vid: 'home', pid: 'House' }, 115200, { Channel: class {}, invoke: async () => { throw { why: 'Because.', again }; } });
    await assert.rejects(t.open(), e => e.message === 'Because.' && e.over === !again);
  }
});

test('over the line one PTT off goes out as the stop, and nothing else that sends', () => {
  const L = require('../link.js'), O = require('../oproto.js'), sent = [];
  const s = far => Object.assign(Object.create(L.Session.prototype), { connected: true, t: { far }, keep: { release: () => false }, has: () => false, has2: () => false,
    send: (ty, f) => { sent.push([ty, f]); return 1; } });
  assert.equal(s(true).stopAny(), true);
  assert.deepEqual(sent, [[O.T.PTT, { on: 0 }]]);
  assert.equal(s(false).stopAny(), false);
  assert.equal(sent.length, 1);
});

test('what the home end refuses is not available from here, no error of the radio', () => {
  const s = new Session({ far: true, open: async () => {}, close: async () => {}, write: async () => {} }, {});
  const say = detail => s.refusal(O.T.STATE_SET, { code: O.Err.NOT_ON_LINK, detail }).message;
  assert.equal(say(2), 'Not available from here: over this line the radio can be listened to and tuned.');
  assert.match(say(3), /May tune/);
  const busy = detail => s.refusal(O.T.CONTROL, { code: O.Err.BUSY, detail });
  assert.equal(busy(0xE9).message, 'The APRS beacon is on at home. Turn it off there to tune from here.');
  assert.equal(busy(0xE9).detail, 0xE9);
  assert.match(busy(0xE5).message, /Stop it from here, or wait/);
  assert.match(busy(1).message, /The radio refused CONTROL/);   // one of the radio's own details
  const near = new Session({ open: async () => {}, close: async () => {}, write: async () => {} }, {});
  assert.match(near.refusal(O.T.STATE_SET, { code: O.Err.NOT_ON_LINK, detail: 2 }).message, /The radio refused/);
  assert.match(near.refusal(O.T.CONTROL, { code: O.Err.BUSY, detail: 0xE9 }).message, /The radio refused/);
});
test('a pairing says what is missing before anything is sent', () => {
  assert.match(H.lacks('', 'x', '12345678'), /name/);
  assert.match(H.lacks('House', ' ', '12345678'), /address/);
  assert.match(H.lacks('House', 'x', '1234 567'), /8 digits/);
  assert.equal(H.lacks('House', '192.168.1.20', '1234 5678'), '');
  assert.equal(H.lacks('House ', '100.64.0.9', ' ', ['House']), '', 'a paired radio gets a new address without a code');
  assert.match(H.lacks('Cabin', '100.64.0.9', '', ['House']), /8 digits/);
  assert.match(H.lacks('House', '100.64.0.9', '1234', ['House']), /8 digits/);
});
test('a paired radio is given its new address, and the page says so', async () => {
  const el = () => ({ value: '', textContent: '', append() {}, replaceChildren() {}, setAttribute() {}, addEventListener() {} });
  const els = {}, calls = [], get = id => (els[id] = els[id] || el());
  const ui = H.setup({ getElementById: get, createElement: el }, { invoke: (cmd, args) => { calls.push([cmd, args]); return Promise.resolve(['House']); } }, () => null);
  await new Promise(r => setImmediate(r));
  Object.assign(get('home-name'), { value: 'House' });
  Object.assign(get('home-address'), { value: ' 100.64.0.9 ' });
  await ui.add();
  assert.deepEqual(calls.at(-1), ['home_pair', { name: 'House', address: '100.64.0.9', code: '' }]);
  assert.match(get('home-text').textContent, /^Saved\./);
  get('home-code').value = '1234 5678';
  await ui.add();
  assert.match(get('home-text').textContent, /^Paired\./);
});
test('each row that sends by itself has its words at both ends, by the settings table\'s own name', () => {
  const { AT_HOME } = require('../link.js'), { ROWS } = require('../remote-ui.js'), fs = require('node:fs'), path = require('node:path');
  const read = f => fs.readFileSync(path.join(__dirname, '..', f), 'utf8');
  const ids = /STARTS_TX: &\[u16\] = &\[([\d, ]+)\]/.exec(read('../app/link/src/hub.rs'))[1].split(', ').map(Number);
  assert.equal(ids.length, 5);
  assert.deepEqual(Object.keys(ROWS).map(Number).sort(), [...ids].sort());
  assert.deepEqual(Object.keys(AT_HOME).map(Number), [0xE4, 0xE5, 0xE6, ...ids.map((_, i) => 0xE8 + i)]);
  ids.forEach((id, i) => {
    const name = new RegExp('^ *\\[' + id + ',\\d+,\\d+,\\d+,"([^"]+)"', 'm').exec(read('settings-table.js'))[1];
    assert.ok(ROWS[id].endsWith(name), id + ': ' + name);
    assert.ok(AT_HOME[0xE8 + i].replace(/^The /, '').startsWith(name + ' is on at home.'), id + ': ' + name);
  });
});

test('how long control stays at home is read from the answer and counted down', () => {
  assert.deepEqual(O.decodePayload(O.T.ACCESS, [0, 6, 100]), { access: 0, reason: 6, wait: 100 });
  assert.deepEqual(O.decodePayload(O.T.ACCESS, [0, 6]), { access: 0, reason: 6 });
  let now = 0, next = null, dropped = 0;
  const said = [], count = H.counter(t => said.push(t), { now: () => now, later: f => { next = f; return 7; }, drop: () => { next = null; dropped++; } });
  const pass = ms => { now += ms; const f = next; next = null; f(); };
  count({ access: 0, reason: 6, wait: 100 });
  assert.equal(said.at(-1), 'Your radio was used at home. Tuning from here in 1:40.');
  pass(1000);
  assert.match(said.at(-1), / in 1:39\.$/);
  pass(95500);   // a computer that slept a while
  assert.match(said.at(-1), / in 0:04\.$/);
  pass(3500);
  assert.equal(said.at(-1), 'You can ask for control again now.');
  assert.equal(next, null);
  for (const end of [null, { access: 2, reason: 0 }, { access: 0, reason: 3 }]) {   // over, control, another holds it: no count goes on
    count({ access: 0, reason: 6, wait: 9 });
    const n = said.length, d = dropped;
    count(end);
    assert.deepEqual([said.length, dropped, next], [n, d + 1, null]);
  }
  count({ access: 0, reason: 6 });   // control went back home a moment ago
  assert.match(said.at(-1), /^Your radio was used at home, so control went back there\. Press Ask for control/);
  assert.equal(next, null);
});
test('in Dashboard, where home-ui.js is null, a far radio\'s access and its refusal still show', () => {
  const app = require('node:fs').readFileSync(require('node:path').join(__dirname, '..', 'app.js'), 'utf8');
  assert.equal(H.setup({ getElementById: () => null }, null, () => null), null, 'nothing of ours outside the app');
  const cut = /function controlRefused\(f\) \{[\s\S]*?\n  \}/.exec(app)[0], ui = { 'access-text': {} };
  const session = { t: { far: true }, refusal: () => ({ message: 'Another app has control.' }) };
  new Function('window', 'session', 'O', 'ui', cut + '; controlRefused({ about_type: O.T.CONTROL });')({ pmrHome: null }, session, O, ui);
  assert.equal(ui['access-text'].textContent, 'Another app has control.');
  const line = app.split('\n').find(l => l.includes('window.pmrHome.count({ access'));
  new Function('window', 'session', 'access', 'reason', 'wait', line)({ pmrHome: null }, session, 1, 0, 0);
});
