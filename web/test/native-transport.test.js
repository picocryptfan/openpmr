'use strict';
// NativeTransport (link.js) against a fake of the app's bridge: the radio found with no chooser unless there are two,
// DTR on and RTS off asked at open before the first write, bytes both ways, and `lost` when the port goes.
const test = require('node:test');
const assert = require('node:assert/strict');
const { NativeTransport } = require('../link.js');

const RADIO = { path: '/dev/ttyACM0', model: 'PMR-171', vid: 0x5680, pid: 0x5740, serial: 'MADEUP1', product: null };
const RADIO2 = { ...RADIO, path: '/dev/ttyACM1', serial: 'MADEUP2' };

function fakeBridge(ports) {
  const b = {
    calls: [], open: null, failWrites: false,
    Channel: class { constructor() { this.onmessage = null; } },
    async invoke(cmd, args, opts) {
      b.calls.push({ cmd, args, opts });
      if (cmd === 'serial_find') return ports;
      if (cmd === 'hub_open') { b.open = args; return 7; }
      if (cmd === 'hub_write') {   // JSON arguments only, as Linux's postMessage IPC carries (no raw body, no headers)
        if (b.failWrites) throw new Error('gone');
        if (opts || !args || typeof args.port !== 'number' || !Array.isArray(args.data)) throw 'expected { port, data }';
        return null;
      }
      if (cmd === 'hub_close') return null;
      throw new Error('unknown command ' + cmd);
    },
  };
  return b;
}
const noChooser = () => { throw new Error('chooser shown'); };

test('one radio: picked with no chooser, opened with DTR on and RTS off before the first write', async () => {
  const b = fakeBridge([RADIO]);
  const t = await NativeTransport.pick(noChooser, b);
  assert.deepEqual(t.info, { usbVendorId: 0x5680, usbProductId: 0x5740 });
  await t.write(new Uint8Array([9])); // before open: nothing goes out
  await t.open();
  await t.write(new Uint8Array([1, 2, 3]));
  const cmds = b.calls.map(c => c.cmd);
  assert.deepEqual(cmds, ['serial_find', 'hub_open', 'hub_write']);
  const o = b.calls[1].args;
  assert.equal(o.path, '/dev/ttyACM0'); assert.equal(o.baud, 115200);
  assert.equal(o.dtr, true); assert.equal(o.rts, false);
  assert.deepEqual(b.calls[2].args, { port: 7, data: [1, 2, 3] });
  assert.equal(b.calls[2].opts, undefined);   // no raw body or headers: Linux's postMessage IPC drops them
});

test('no radio, or a chooser cancelled: NotFoundError; two radios: the chooser picks', async () => {
  await assert.rejects(NativeTransport.pick(noChooser, fakeBridge([])), { name: 'NotFoundError' });
  await assert.rejects(NativeTransport.pick(() => undefined, fakeBridge([RADIO, RADIO2])), { name: 'NotFoundError' });
  let offered = null;
  const t = await NativeTransport.pick(ps => { offered = ps; return ps[1]; }, fakeBridge([RADIO, RADIO2]));
  assert.equal(offered.length, 2);
  assert.equal(t.port.path, '/dev/ttyACM1');
});

test('bytes from the port reach onData as a Uint8Array', async () => {
  const b = fakeBridge([RADIO]), t = await NativeTransport.pick(noChooser, b), got = [];
  t.onData = d => got.push(d);
  await t.open();
  b.open.data.onmessage(new Uint8Array([0xa5, 0xa5]).buffer);
  b.open.data.onmessage([1, 2]);
  assert.ok(got.every(d => d instanceof Uint8Array));
  assert.deepEqual(got.map(d => [...d]), [[0xa5, 0xa5], [1, 2]]);
});

test('unplugged: onClose("lost") once and the port is freed', async () => {
  const b = fakeBridge([RADIO]), t = await NativeTransport.pick(noChooser, b), why = [];
  t.onClose = w => why.push(w);
  await t.open();
  b.open.events.onmessage({ kind: 'lost', why: 'end of stream' });
  b.open.events.onmessage({ kind: 'lost', why: 'end of stream' });
  await new Promise(r => setImmediate(r));
  assert.deepEqual(why, ['lost']);
  assert.deepEqual(b.calls.filter(c => c.cmd === 'hub_close').map(c => c.args), [{ id: 7 }]);
});

test('a failed write is the port going; a close asked for is not', async () => {
  const b = fakeBridge([RADIO]), t = await NativeTransport.pick(noChooser, b), why = [];
  t.onClose = w => why.push(w);
  await t.open();
  b.failWrites = true;
  await t.write(new Uint8Array([1]));
  assert.deepEqual(why, ['lost']);
  const b2 = fakeBridge([RADIO]), t2 = await NativeTransport.pick(noChooser, b2), why2 = [];
  t2.onClose = w => why2.push(w);
  await t2.open();
  await t2.close();
  b2.open.events.onmessage({ kind: 'lost', why: 'closed' });
  assert.deepEqual(why2, []);
  assert.equal(b2.calls.filter(c => c.cmd === 'hub_close').length, 1);
});

test('outside the app there is no bridge, so the page keeps Web Serial', () => {
  assert.equal(NativeTransport.supported(), false);
});

test('writes reach the app one at a time, in order, and before the close', async () => {
  const b = fakeBridge([RADIO]), t = await NativeTransport.pick(noChooser, b), plain = b.invoke, done = [];
  let busy = 0, most = 0;
  b.invoke = async (cmd, args, opts) => {   // the app's side: each later call is quicker, so overlapping ones would swap
    if (cmd === 'hub_write') {
      most = Math.max(most, ++busy);
      await new Promise(r => setTimeout(r, 12 - 4 * args.data[0]));
      busy--;
    }
    const r = await plain(cmd, args, opts);
    if (cmd !== 'hub_open') done.push(cmd === 'hub_write' ? args.data[0] : cmd);
    return r;
  };
  await t.open();
  const buf = new Uint8Array([1]);
  t.write(buf); buf[0] = 9;   // the bytes are taken when write is called
  t.write(new Uint8Array([2])); t.write(new Uint8Array([3]));
  await t.close();
  assert.deepEqual(done, [1, 2, 3, 'hub_close']);
  assert.equal(most, 1);
});

test('a write that never ends does not keep the port: the close goes after 500 ms, and nothing after it', async () => {
  const b = fakeBridge([RADIO]), t = await NativeTransport.pick(noChooser, b), plain = b.invoke;
  let free;
  b.invoke = (cmd, args, opts) => cmd === 'hub_write' && args.data[0] === 1 ? new Promise(r => { free = r; }) : plain(cmd, args, opts);
  await t.open();
  t.write(new Uint8Array([1])); t.write(new Uint8Array([2]));
  const t0 = Date.now();
  await t.close();
  assert.ok(Date.now() - t0 >= 450);
  free(null); await new Promise(r => setImmediate(r));
  assert.deepEqual(b.calls.map(c => c.cmd), ['serial_find', 'hub_open', 'hub_close']);
});

test('a failed write: lost once, the writes behind it are dropped, the port is freed', async () => {
  const b = fakeBridge([RADIO]), t = await NativeTransport.pick(noChooser, b), why = [];
  t.onClose = w => why.push(w);
  await t.open();
  b.failWrites = true;
  await Promise.all([t.write(new Uint8Array([1])), t.write(new Uint8Array([2]))]);
  await new Promise(r => setImmediate(r));
  assert.deepEqual(why, ['lost']);
  assert.deepEqual(b.calls.map(c => c.cmd), ['serial_find', 'hub_open', 'hub_write', 'hub_close']);
});
