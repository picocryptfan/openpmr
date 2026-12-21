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
      if (cmd === 'serial_open') { b.open = args; return 7; }
      if (cmd === 'serial_write') {   // JSON arguments only, as Linux's postMessage IPC carries (no raw body, no headers)
        if (b.failWrites) throw new Error('gone');
        if (opts || !args || typeof args.port !== 'number' || !Array.isArray(args.data)) throw 'expected { port, data }';
        return null;
      }
      if (cmd === 'serial_close') return null;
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
  assert.deepEqual(cmds, ['serial_find', 'serial_open', 'serial_write']);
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
  assert.deepEqual(b.calls.filter(c => c.cmd === 'serial_close').map(c => c.args), [{ id: 7 }]);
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
  assert.equal(b2.calls.filter(c => c.cmd === 'serial_close').length, 1);
});

test('writes reach the bridge one at a time, in the order sent: the app runs each command as a task of its own', async () => {
  const b = fakeBridge([RADIO]), t = await NativeTransport.pick(noChooser, b), got = [];
  await t.open();
  let busy = 0, most = 0;
  const inv = b.invoke;
  b.invoke = async (cmd, args, opts) => {
    if (cmd !== 'serial_write') return inv(cmd, args, opts);
    busy++; most = Math.max(most, busy);
    await new Promise(r => setTimeout(r, 16 - args.data[0]));   // run at once, the later writes would finish first
    got.push(args.data[0]); busy--;
    return null;
  };
  const sent = [];
  for (let i = 0; i < 16; i++) sent.push(t.write(new Uint8Array([i])));   // the update's window of 16 chunks
  await Promise.all(sent);
  assert.equal(most, 1, 'one write in flight at a time');
  assert.deepEqual(got, [...Array(16).keys()]);
});

test('a close right after writes: every frame queued before it reaches the port first, then the port closes', async () => {
  const b = fakeBridge([RADIO]);
  const t = await NativeTransport.pick(noChooser, b);
  await t.open();
  t.write(new Uint8Array([1])); t.write(new Uint8Array([2]));
  assert.equal(await t.close(), true, 'drained');
  await t.write(new Uint8Array([3]));                       // after the close: nothing
  const seen = b.calls.filter(c => c.cmd === 'serial_write' || c.cmd === 'serial_close').map(c => c.cmd + (c.args.data ? ':' + c.args.data : ''));
  assert.deepEqual(seen, ['serial_write:1', 'serial_write:2', 'serial_close']);
});

test('a close whose queue never drains: the port closes after the cap, and close says so', async () => {
  const b = fakeBridge([RADIO]);
  const t = await NativeTransport.pick(noChooser, b);
  t.drainMs = 50;
  await t.open();
  const inv = b.invoke;
  b.invoke = (cmd, args, opts) => (cmd === 'serial_write' ? new Promise(() => {}) : inv(cmd, args, opts));   // the port stopped taking bytes
  t.write(new Uint8Array([1]));
  assert.equal(await t.close(), false, 'not drained');
  assert.ok(b.calls.some(c => c.cmd === 'serial_close'));
});

test('Disconnect right after PTT on: PTT off and BYE reach the port before it closes', async () => {
  const O = require('../oproto.js');
  const { Session } = require('../link.js');
  const { DemoRadio } = require('../demo.js');
  const radio = new DemoRadio(), b = fakeBridge([RADIO]), dec = new O.Decoder(), out = [];
  const inv = b.invoke;
  b.invoke = async (cmd, args, opts) => {
    if (cmd === 'serial_open') radio.connect(x => queueMicrotask(() => args.data.onmessage(Array.from(x))));
    if (cmd === 'serial_write') {
      for (const fr of dec.feed(Uint8Array.from(args.data), Date.now())) {
        out.push(fr.type === O.T.PTT ? 'PTT ' + O.decodePayload(fr.type, fr.payload).on : fr.type === O.T.BYE ? 'BYE' : fr.type);
      }
      radio.receive(Uint8Array.from(args.data), Date.now());
    }
    if (cmd === 'serial_close') out.push('close');
    return inv(cmd, args, opts);
  };
  const t = await NativeTransport.pick(noChooser, b);
  const s = new Session(t, { name: 'node test' });
  await s.open();
  assert.ok(s.pttOn());
  await s.close();
  assert.deepEqual(out.slice(-4), ['PTT 1', 'PTT 0', 'BYE', 'close']);
});

test('outside the app there is no bridge, so the page keeps Web Serial', () => {
  assert.equal(NativeTransport.supported(), false);
});
