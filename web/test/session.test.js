'use strict';
const test = require('node:test');
const assert = require('node:assert/strict');
const O = require('../oproto.js');
const { Session } = require('../link.js');
const { DemoRadio, DemoTransport } = require('../demo.js');

const flush = () => new Promise(r => setImmediate(r));
function setup() {
  const clock = { t: 1000 };
  const radio = new DemoRadio();
  const tr = new DemoTransport({ radio, now: () => clock.t, auto: false });
  const s = new Session(tr, { name: 'node test', now: () => clock.t });
  const ev = { ptt: [], access: [], spectrum: [], close: [] };
  for (const k of Object.keys(ev)) s.on(k, f => ev[k].push(f));
  // advance time in 50 ms steps; the client's worker ticks only while `client` is true
  const run = async (ms, client) => {
    for (let end = clock.t + ms; clock.t < end;) { clock.t += 50; if (client) s.pttTick(); radio.tick(clock.t); await flush(); }
  };
  return { clock, radio, tr, s, ev, run };
}

test('a whole session against the demo radio', async () => {
  const { radio, s, ev, run } = setup();
  const ack = await s.open();
  assert.equal(ack.major, 1);
  assert.ok(s.has(O.Cap.PTT) && s.has(O.Cap.SPECTRUM) && !s.has(O.Cap.AUDIO));
  assert.equal(s.access, O.Access.LISTEN);

  assert.equal((await s.getState()).rx_hz, 14074000);
  await assert.rejects(s.setState({ rx_hz: 7074000 }), e => e.code === O.Err.LISTEN_ONLY);

  for (const n of [512, 100]) {
    const sub = await s.subscribe(O.Stream.SPECTRUM, 10, n);
    assert.deepEqual([sub.rate, sub.points], [10, n]);
    ev.spectrum.length = 0;
    await run(300);
    assert.ok(ev.spectrum.length >= 2, String(n));
    const last = ev.spectrum[ev.spectrum.length - 1];
    assert.equal(last.points.length, n);
    assert.equal(last.centre_hz, 14074000);
  }
  assert.equal(s.gaps, 0);
  await s.subscribe(O.Stream.SPECTRUM, 0, 0);

  assert.equal(s.pttOn(), true);
  await flush();
  assert.deepEqual(ev.ptt.at(-1), { on: 0, reason: 2, txcheck: 0 });
  assert.equal(s.keep.held, false);
  assert.equal(radio.keyed, false);

  s.askControl();
  await flush();
  assert.equal(s.access, O.Access.WAITING);
  radio.operatorAccept();
  await flush();
  assert.deepEqual(ev.access.at(-1), { access: 2, reason: 1 });
  const st = await s.setState({ rx_hz: 7074000, mode: 6 });
  assert.deepEqual([st.rx_hz, st.tx_hz, st.mode], [7074000, 7074000, 6]);

  s.pttOn();
  await flush();
  assert.deepEqual(ev.ptt.at(-1), { on: 1, reason: 0, txcheck: 0 });
  const answers = ev.ptt.length;
  await run(2000, true);
  assert.equal(radio.keyed, true);
  assert.equal(ev.ptt.length, answers, 'the repeats get no answer');
  await run(1100, false); // the tab hangs: no repeats
  assert.equal(radio.keyed, false);
  assert.deepEqual(ev.ptt.at(-1), { on: 0, reason: 3, txcheck: 0 });
  assert.equal(s.keep.held, false);

  s.pttOn();
  await run(100, true);
  assert.equal(radio.keyed, true);
  s.pttOff();
  await flush();
  assert.equal(radio.keyed, false);
  assert.deepEqual(ev.ptt.at(-1), { on: 0, reason: 0, txcheck: 0 });

  await s.close();
  assert.equal(radio.hello, false);
  assert.equal(ev.close.length, 1);
});

test('the demo refuses TX outside its ranges, unkeys on a pulled cable, and wants hello first', async () => {
  const { radio, tr, s, ev, run } = setup();
  radio.reply(O.T.STATE, 0, radio.state); // noise before hello must not upset the client
  await s.open();
  s.askControl(); await flush(); radio.operatorAccept(); await flush();
  await s.setState({ rx_hz: 60000000 });
  s.pttOn(); await flush();
  assert.deepEqual(ev.ptt.at(-1), { on: 0, reason: 1, txcheck: 1 });
  await s.setState({ rx_hz: 145500000 });
  s.pttOn(); await run(100, true);
  assert.equal(radio.keyed, true);
  tr.pull();
  assert.equal(radio.keyed, false);
  assert.deepEqual(ev.close.at(-1), { why: 'lost' });
  assert.equal(s.pttOn(), false);

  const r2 = new DemoRadio(), out = [];
  r2.connect(b => out.push(...new O.Decoder().feed(b)));
  r2.receive(O.encode(O.T.STATE_GET, 3, {}), 0);
  r2.receive(O.encode(O.T.STATE, 4, radio.state), 0);
  assert.deepEqual(out.map(f => O.decodePayload(f.type, f.payload).code), [O.Err.HELLO_FIRST, O.Err.WRONG_SIDE]);
});

test("a page handler that throws is reported once per frame and the link stays up", async () => {
  const { s, ev, run } = setup();
  await s.open();
  const faults = [];
  s.on('spectrum', () => { throw new Error('a display bug'); });
  s.on('fault', f => faults.push(f.ev));
  await s.subscribe(O.Stream.SPECTRUM, 10, 64);
  ev.spectrum.length = 0;
  await run(300);
  assert.ok(ev.spectrum.length >= 2 && faults.length === ev.spectrum.length, faults.length + ' of ' + ev.spectrum.length);
  assert.deepEqual([...new Set(faults)], ['spectrum']);
  assert.equal(s.connected, true);
  assert.equal(ev.close.length, 0);
});
