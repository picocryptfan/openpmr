'use strict';
const test = require('node:test');
const assert = require('node:assert/strict');
const { SerialTransport } = require('../link.js');

// A stand-in Web Serial port that logs what the transport does to it, in order.
function fakePort(log) {
  let release;
  const ended = new Promise(r => { release = r; });
  return {
    async open(o) { log.push('open ' + o.baudRate); },
    async setSignals(o) { log.push('lines ' + o.dataTerminalReady + ' ' + o.requestToSend); },
    async close() { log.push('close'); },
    writable: { getWriter() { log.push('writer'); return { ready: Promise.resolve(), releaseLock() {}, write: async () => {} }; } },
    readable: { getReader() { return { read: () => ended.then(() => ({ done: true })), cancel: async () => release(), releaseLock() {} }; } },
  };
}

test('Serial transport: RTS is set low twice before the writer opens (one call left RTS high on Windows), and both lines low at close', async () => {
  const log = [];
  const t = new SerialTransport(fakePort(log));
  await t.open();
  assert.deepEqual(log, ['open 115200', 'lines true false', 'lines true false', 'writer']);
  await t.close();
  assert.deepEqual(log.slice(4), ['lines false false', 'close']);
});
