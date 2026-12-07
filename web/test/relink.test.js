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
