'use strict';
// The page as a client of the app's hub (app/src/hub.rs): NativeTransport opens, writes and closes through the hub's
// commands, and a Session on it leaves the 2 s PING to the hub; on any other transport it still sends its own.
const test = require('node:test');
const assert = require('node:assert/strict');
const O = require('../oproto.js');
const { Session, NativeTransport } = require('../link.js');

const RADIO = { path: '/dev/ttyACM0', model: 'PMR-171', vid: 0x5680, pid: 0x5740, serial: 'MADEUP1', product: null };

function session(hubPings) {
  const clock = { t: 1000 };
  const writes = [];
  const t = { hubPings, open: async () => {}, close: async () => {}, write: b => { writes.push(b); return Promise.resolve(); } };
  const s = new Session(t, { now: () => clock.t });
  s.connected = true;
  s.radio = { caps: 0, major: O.VERSION.major, minor: O.VERSION.minor };
  const sent = () => writes.flatMap(b => new O.Decoder().feed(b, 0)).map(f => f.type);
  return { s, clock, sent };
}

test('a Session on the hub sends no PING of its own', () => {
  const { s, clock, sent } = session(true);
  for (let i = 0; i < 200; i++) { clock.t += 50; s.pttTick(); }
  assert.equal(sent().filter(ty => ty === O.T.PING).length, 0);
});

test('a Session on another transport still pings every 2 s', () => {
  const { s, clock, sent } = session(undefined);
  for (let i = 0; i < 200; i++) { clock.t += 50; s.pttTick(); }
  assert.equal(sent().filter(ty => ty === O.T.PING).length, 5);
});

test('NativeTransport goes through the hub and says the hub pings', async () => {
  const calls = [];
  const b = {
    Channel: class { constructor() { this.onmessage = null; } },
    async invoke(cmd, args) { calls.push(cmd); if (cmd === 'hub_open') return 3; if (cmd.startsWith('serial_') && cmd !== 'serial_find') throw new Error('the port is the hub\'s'); return null; },
  };
  const t = new NativeTransport(RADIO, 115200, b);
  assert.equal(t.hubPings, true);
  await t.open();
  await t.write(Uint8Array.of(1, 2));
  await t.close();
  assert.deepEqual(calls, ['hub_open', 'hub_write', 'hub_close']);
});
