'use strict';
const test = require('node:test');
const assert = require('node:assert/strict');
const O = require('../oproto.js');
const J = require('../js8.js');
const { Session } = require('../link.js');
const { DemoRadio, DemoTransport } = require('../demo.js');
const T = O.T;
const code = fn => { try { fn(); } catch (e) { return e.code; } return 0; };
const flush = () => new Promise(r => setImmediate(r));

test('JS8 payloads both ways, refused as firmware/oproto refuses them', () => {
  const ctl = { mode: 4, offset_ms: -5000 };
  assert.deepEqual(O.decodePayload(T.JS8_CTL, O.encodePayload(T.JS8_CTL, ctl)), ctl);
  assert.equal(code(() => O.decodePayload(T.JS8_CTL, Uint8Array.of(5, 0, 0))), O.Err.BAD_VALUE);
  assert.equal(code(() => O.decodePayload(T.JS8_CTL, Uint8Array.of(1, 0x89, 0x13))), O.Err.BAD_VALUE, '5001 ms');
  const list = { slot: 7, sub: 2, flags: 1, lines: [{ snr: -3, dt_cs: 4, hz: 1000, bits: 3, text: 'X1DEMO: X2TE' }] };
  assert.deepEqual(O.decodePayload(T.JS8_LIST, O.encodePayload(T.JS8_LIST, list)), list);
  assert.equal(code(() => O.decodePayload(T.JS8_LIST, Uint8Array.of(0, 0, 4, 0, 0))), O.Err.BAD_VALUE, 'submode 4');
  const msg = { sub: 3, flags: 3, snr: 5, hz: 2000, slot: 9, cmd: 255, num: -12, from: 'X1DEMO', to: '@ALLCALL', grid: 'FN74', text: 'CQ CQ CQ' };
  assert.deepEqual(O.decodePayload(T.JS8_MSG, O.encodePayload(T.JS8_MSG, msg)), msg);
  assert.equal(code(() => O.encodePayload(T.JS8_MSG, Object.assign({}, msg, { grid: 'FN74AA' }))), O.Err.BAD_VALUE);
  assert.equal(code(() => O.decodePayload(T.JS8_MSG, Uint8Array.of(4, 0, 0, 0, 0, 0, 0, 255, 0, 0, 0, 0, 0))), O.Err.BAD_VALUE, 'submode 4');
  const tab = { table: 2, ask: false, flags: 0, rows: [{ cmd: 255, flags: 1, snr: -20, hz: 900, age_s: 4000, call: 'X3FAKE', text: 'HELLO' }] };
  assert.deepEqual(O.decodePayload(T.JS8_TABLE, O.encodePayload(T.JS8_TABLE, tab)), tab);
  assert.equal(code(() => O.decodePayload(T.JS8_TABLE, Uint8Array.of(0, 1, 1))), O.Err.BAD_LENGTH, 'a row missing');
  assert.equal(O.needsControl(T.JS8_CTL, ctl), true);
  assert.equal(O.needsControl(T.JS8_TABLE, { table: 0, ask: true }), false, 'listen-only may ask');
});

test('the frames, messages and tables as the panel keeps them', () => {
  assert.deepEqual([J.slotTime(10, 2), J.slotTime(2880, 0), J.slotTime(1, 3), J.slotTime(6, 1)], ['00:01:00', '12:00:00', '00:00:30', '00:01:00']);
  assert.deepEqual([J.age(45), J.age(720), J.age(10800), J.age(172800)], ['45 s', '12 min', '3 h', '2 d']);
  const f = new J.Frames({ maxSlots: 2 }), line = text => ({ snr: 1, dt_cs: 0, hz: 1000, bits: 0, text });
  f.add({ slot: 1, sub: 0, flags: 0, lines: [line('A')] });
  f.add({ slot: 1, sub: 0, flags: 1, lines: [line('B')] });
  assert.deepEqual([f.slots.length, f.slots[0].lines.map(l => l.text), f.slots[0].done], [1, ['A', 'B'], true]);
  f.add({ slot: 2, sub: 0, flags: 1, lines: [] }); f.add({ slot: 3, sub: 0, flags: 1, lines: [] });
  assert.deepEqual(f.slots.map(s => s.slot), [3, 2]);
  const m = new J.Messages(), base = { sub: 0, snr: -8, hz: 1500, slot: 5759, cmd: 255, num: 0, grid: '' };
  m.add(Object.assign({}, base, { flags: 4, from: 'X1DEMO', to: 'X9TEST', text: 'HELLO' }));
  m.add(Object.assign({}, base, { flags: 2, from: 'X2TEST', to: '@ALLCALL', grid: 'FN74', text: 'CQ CQ CQ' }));
  m.add(Object.assign({}, base, { flags: 0, from: 'X3FAKE', to: 'X9TEST', cmd: 25, num: -12, text: '' }));
  assert.equal(m.mine('x9test').length, 2);
  assert.equal(m.mine('').length, 0);
  assert.deepEqual(m.list.map(J.msgText), ['X3FAKE: X9TEST [command 25 -12]', 'X2TEST: @ALLCALL CQ CQ CQ FN74', 'X1DEMO: X9TEST HELLO (a frame lost)']);
  assert.equal(m.list[2].time, '23:59:45');
  const t = new J.Tables(), row = call => ({ cmd: 255, flags: 0, snr: 0, hz: 1000, age_s: 5, call, text: 'FN74' });
  t.add({ table: 0, ask: false, flags: 0, rows: [row('X1DEMO')] });
  assert.deepEqual(t.rows(0), [], 'not shown until the last part');
  t.add({ table: 0, ask: false, flags: 1, rows: [row('X2TEST')] });
  assert.deepEqual(t.rows(0).map(r => r.call), ['X1DEMO', 'X2TEST']);
  t.add({ table: 0, ask: false, flags: 1, rows: [] });
  assert.deepEqual(t.rows(0), [], 'a new answer starts afresh');
});

test('JS8 against the demo radio: tables listen-only, the submode, frames and messages', async () => {
  const clock = { t: 1000 }, radio = new DemoRadio();
  const s = new Session(new DemoTransport({ radio, now: () => clock.t, auto: false }), { name: 'node test', now: () => clock.t });
  await s.open();
  assert.ok(s.has(O.Cap.JS8));
  const lists = [], msgs = [], tabs = [], states = [];
  s.on('js8list', f => lists.push(f)).on('js8msg', f => msgs.push(f)).on('js8table', f => tabs.push(f)).on('ft8state', f => states.push(f));
  assert.ok(J.askTable(s, O.Js8Table.ACTIVITY) >= 0); await flush();
  assert.deepEqual(tabs.map(x => [x.table, x.flags, x.rows.length]), [[0, 1, 0]]);
  await assert.rejects(J.setMode(s, 1, 0), e => e.code === O.Err.LISTEN_ONLY, 'needs control');
  s.askControl(); await flush(); radio.operatorAccept(); await flush();
  await assert.rejects(J.setMode(s, 3, 6000), /offset/);
  assert.deepEqual(await J.setMode(s, 3, -250), { mode: 3, offset_ms: -250 }); // Turbo, 6 s slots
  await flush();
  assert.equal(states.at(-1).mode, 5, 'FT8_STATE reads JS8 Turbo as 5');
  for (let i = 0; i < 1300; i++) { clock.t += 10; radio.tick(clock.t); } // 13 s: two Turbo slots end
  await flush();
  assert.equal(lists.length, 2); assert.equal(msgs.length, 2);
  assert.deepEqual(lists.map(l => l.slot), [0, 1]);
  assert.ok(lists.every(l => l.sub === 2 && l.lines.length && l.lines.every(x => x.text.length <= O.JS8_FRAME_MAX)));
  assert.ok(msgs.every(m => /^X\d(DEMO|TEST|FAKE)$/.test(m.from) && m.sub === 2));
  for (let i = 0; i < 600; i++) { clock.t += 10; radio.tick(clock.t); }   // and a third: with it one of Slow's, heard beside it
  await flush();
  assert.deepEqual([lists.length, msgs.length, lists[3].sub, msgs[3].sub, lists[3].lines.length], [4, 4, 3, 3, 1]);
  tabs.length = 0; J.askTable(s, O.Js8Table.ACTIVITY); await flush();
  const t = new J.Tables(); tabs.forEach(x => t.add(x));
  assert.ok(t.rows(0).length >= 1 && t.rows(0).every(r => /^X\d/.test(r.call)));
  assert.deepEqual(await J.setMode(s, 0, 0), { mode: 0, offset_ms: 0 });
});

test('JS8 sending: the TX line and the refusals made here', async () => {
  assert.equal(J.txLine({ run: 0, frame: 0, frames: 0, stop: 0, flags: 0, hz: 0, wd_s: 0, text: '' }), 'Not sending.');
  assert.equal(J.txLine({ run: 3, frame: 2, frames: 3, stop: 0, flags: 0, hz: 1500, wd_s: 300, text: '@ALLCALL HELLO' }),
    'Sending frame 2 of 3 at 1500 Hz. Watchdog: 5:00 left. On the air: @ALLCALL HELLO');
  assert.equal(J.txLine({ run: 1, frame: 1, frames: 1, stop: 0, flags: J.JS8_TX_AUTO, hz: 1200, wd_s: 61, text: 'X1AB SNR -05' }),
    'Automatic reply. Waiting for its slot, frame 1 of 1 next at 1200 Hz. Watchdog: 1:01 left. On the air: X1AB SNR -05');
  assert.equal(J.txLine({ run: 0, frame: 2, frames: 3, stop: 2, flags: 0, hz: 1500, wd_s: 0, text: 'HI' }), 'Not sending. Last stop: TX refused. Last sent: HI');
  assert.equal(J.txLine({ run: 0, frame: 2, frames: 3, stop: 10, flags: 0, hz: 1500, wd_s: 0, text: 'HI' }), 'Not sending. Last stop: a PTT stopped it. Last sent: HI');
  const s = { request: () => Promise.resolve('sent') };
  await assert.rejects(J.send(s, J.Js8Send.MSG, 1500, '  '), /No message/);
  await assert.rejects(J.send(s, J.Js8Send.MSG, 1500, 'A'.repeat(160)), /159 characters/);
  await assert.rejects(J.send(s, J.Js8Send.MSG, 1500, '\u00C9'.repeat(80)), /accented letter counts as two/);
  const sent = { request: (t, m) => Promise.resolve(m.text) };
  assert.equal(await J.send(sent, J.Js8Send.MSG, 1500, '\u00E9'.repeat(79)), '\u00C9'.repeat(79));
  assert.equal(await J.send(sent, J.Js8Send.MSG, 1500, 'ole\u0301'), 'OL\u00C9');   // a separate accent joined to its letter
  await assert.rejects(J.send(s, J.Js8Send.CQ, 100, ''), /200 to 2900/);
  await assert.rejects(J.send(s, J.Js8Send.AUTO, 1500, ''), /No JS8 send action/);
  assert.equal(await J.send(s, J.Js8Send.HB, 1500, 'ignored'), 'sent');
});

async function demo(opts) {
  const clock = { t: 1000 };
  const radio = new DemoRadio(opts);
  const s = new Session(new DemoTransport({ radio, now: () => clock.t, auto: false }), { name: 'node test', now: () => clock.t });
  await s.open();
  const run = async ms => { for (let i = 0; i < ms / 10; i++) { clock.t += 10; radio.tick(clock.t); } await flush(); };
  s.askControl(); await flush(); radio.operatorAccept(); await flush();
  return { radio, s, run };
}
const F = require('../ft8.js');

test('JS8 sending against the demo radio: frames, stop at once, automatic replies, receive-only', async () => {
  const { s, run } = await demo();
  assert.ok(s.has(O.Cap.JS8_TX));
  await F.setStation(s, 'X1DEMO', 'FN74');
  await assert.rejects(J.send(s, J.Js8Send.MSG, 1500, 'hi'), e => e.code === O.Err.TX_REFUSED, 'JS8 off');
  await J.setMode(s, 1, 0);
  const tx = [];
  s.on('js8tx', f => tx.push(f));
  let f = await J.send(s, J.Js8Send.MSG, 1500, '@allcall  hello there friends');
  assert.deepEqual([f.run, f.frame, f.frames, f.text], [1, 1, 3, '@ALLCALL HELLO THERE FRIENDS']);
  await run(15000 * 5);
  assert.deepEqual([...new Set(tx.filter(x => x.run === 3).map(x => x.frame + '/' + x.frames))], ['1/3', '2/3', '3/3']);
  assert.deepEqual([tx[tx.length - 1].run, tx[tx.length - 1].stop], [0, 8]);
  f = await J.send(s, J.Js8Send.CQ, 1200);
  await run(15000);
  assert.equal(tx[tx.length - 1].run, 3);
  tx.length = 0;
  assert.ok(J.stop(s) >= 0, 'sent at once');
  await flush();
  assert.deepEqual([tx[0].run, tx[0].stop], [0, 1], 'the stop answered with no wait');
  f = await J.setAuto(s, true);
  tx.length = 0;
  await run(15000 * 40);
  const auto = tx.find(x => x.flags & J.JS8_TX_AUTO);
  assert.ok(auto && /^X\S+ SNR [+-]\d+$/.test(auto.text), 'an automatic reply to a message to us');
  await J.setAuto(s, false);
  await run(15000 * 3);
  tx.length = 0;
  await run(15000 * 40);
  assert.ok(!tx.some(x => x.flags & J.JS8_TX_AUTO && x.run === 1 && x.frame === 1 && x.stop === 0), 'none with the setting off');
  const ro = await demo({ rxOnly: true });
  assert.ok(!ro.s.has(O.Cap.JS8_TX));
  await assert.rejects(J.send(ro.s, J.Js8Send.MSG, 1500, 'hi'), e => e.code === O.Err.RX_ONLY);
  await s.close(); await ro.s.close();
});
