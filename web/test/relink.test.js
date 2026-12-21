'use strict';
// relink.js after a restart: the radio takes about 2.5 s to answer HELLO; the page waits quietly and says nothing
// unless it never answers (app-fixes, 7 Dec 2026).
const test = require('node:test');
const assert = require('node:assert/strict');
const R = require('../relink.js');

// a fake page: connect(port, opts) says its failure unless opts.quiet, like app.js; the radio answers from answerAt
function page(answerAt) {
  let t = 0, up = false;
  const said = [], port = { vid: 0x0483, pid: 0x5740, serial: 'A1' };
  const connect = async (p, opts = {}) => {
    if (!opts.quiet) said.push('Connecting...');
    if (t >= answerAt) { up = true; return; }
    t += 1000; // HELLO's wait for a reply
    if (!opts.quiet) said.push('The radio did not answer HELLO within 1000 ms.');
  };
  const reconnect = () => R.reconnect({ last: port, ports: async () => [port], session: () => (up ? { connected: true } : null), connect });
  return { said, reconnect, open: () => up, now: () => t, sleep: async ms => { t += ms; }, at: () => t };
}

test('one reconnect at a time: a second caller while one runs shares it, so two loops never open the port at once', async () => {
  let opens = 0, release;
  const one = R.single(() => { opens++; return new Promise(r => { release = r; }); });
  const a = one(), b = one();
  assert.equal(opens, 1);
  release(true);
  assert.deepEqual(await Promise.all([a, b]), [true, true]);
  const c = one();
  assert.equal(opens, 2, 'a new try once the last one ended');
  release(false);
  assert.equal(await c, false);
});

test('a radio that answers HELLO 2.5 s after its restart: connected, nothing said before', async () => {
  const p = page(2500);
  assert.equal(await R.comeBack({ reconnect: p.reconnect, open: p.open, now: p.now, sleep: p.sleep }), true);
  assert.deepEqual(p.said, []);
});

test('a radio that never answers: tried quietly for at least 10 s, then false for the caller to say so', async () => {
  const p = page(Infinity);
  let tries = 0;
  const reconnect = () => { tries++; return p.reconnect(); };
  assert.equal(await R.comeBack({ reconnect, open: p.open, capMs: 3000, now: p.now, sleep: p.sleep }), false);
  assert.ok(p.at() >= R.RESTART_MS && R.RESTART_MS >= 10000, 'gave up after ' + p.at() + ' ms');
  assert.ok(tries > 3);
  assert.deepEqual(p.said, []);
});

test('comeBack: already up, nothing tried', async () => {
  let tries = 0;
  assert.equal(await R.comeBack({ reconnect: async () => { tries++; return true; }, open: () => true }), true);
  assert.equal(tries, 0);
});

// usb-control: after a restart the page that held control comes back and asks for it again by itself
function held(answerAt, access = 0) {
  const p = page(answerAt), asked = [];
  let s = null;
  const reconnect = async () => { const ok = await p.reconnect(); if (ok) s = { connected: true, access, askControl: async () => asked.push(1) }; return ok; };
  return { p, asked, o: { reconnect, open: () => !!(s && s.connected), session: () => s, now: p.now, sleep: p.sleep } };
}
test('rejoin: held control, the link lost: back and control asked again', async () => {
  const h = held(2500);
  assert.equal(await R.rejoin({ ...h.o, had: true, why: 'lost' }), 'asked');
  assert.equal(h.asked.length, 1);
});
test('rejoin: no control held: nothing tried', async () => {
  const h = held(2500);
  assert.equal(await R.rejoin({ ...h.o, had: false, why: 'lost' }), 'none');
  assert.equal(h.asked.length, 0);
});
test('rejoin: the page closed it: nothing tried', async () => {
  const h = held(2500);
  assert.equal(await R.rejoin({ ...h.o, had: true, why: 'closed' }), 'none');
});
test('rejoin: the radio never back: gone, nothing asked', async () => {
  const h = held(1e9);
  assert.equal(await R.rejoin({ ...h.o, had: true, why: 'lost', capMs: 3000 }), 'gone');
  assert.equal(h.asked.length, 0);
});
test('rejoin: control already given back by the radio: not asked twice', async () => {
  const h = held(2500, 2);
  assert.equal(await R.rejoin({ ...h.o, had: true, why: 'lost' }), 'asked');
  assert.equal(h.asked.length, 0);
});
