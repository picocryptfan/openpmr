'use strict';
const test = require('node:test');
const assert = require('node:assert/strict');
const O = require('../oproto.js');
const F = require('../ft8.js');
const D = require('../decoders.js');
const { Session } = require('../link.js');
const { DemoRadio, DemoTransport } = require('../demo.js');
const T = O.T;
const VECTORS = JSON.parse(require('fs').readFileSync(require('path').join(__dirname, '../../firmware/oproto/vectors.json'), 'utf8')).vectors;
const vec = name => VECTORS.find(v => v.name === name);
const hex = h => Uint8Array.from(Buffer.from(h, 'hex'));
const toHex = b => Buffer.from(b).toString('hex');
const code = fn => { try { fn(); } catch (e) { return e.code; } return 0; };
const flush = () => new Promise(r => setImmediate(r));
const payload = name => { const v = vec(name); return O.decodePayload(v.type, new O.Decoder().feed(hex(v.frame))[0].payload); };

test('the sending and decoder types: numbers, sides and the cap', () => {
  assert.deepEqual([T.DECODE, T.FT8_STATION, T.FT8_SEND, T.FT8_TX, O.Cap.FT8_TX, O.Err.RX_ONLY], [0x94, 0x95, 0x96, 0x97, 16384, 14]);
  for (const t of [T.FT8_STATION, T.FT8_SEND]) assert.ok(O.needsControl(t, {}), O.NAMES[t]);
  for (const t of [T.DECODE, T.FT8_TX]) assert.ok(O.RADIO_TYPES.has(t), O.NAMES[t]);
  assert.ok(!O.RADIO_TYPES.has(T.FT8_STATION), 'both ways');
  assert.match(O.ERRORS[14], /receive-only/);
});

test('each new type both ways', () => {
  const cases = [[T.FT8_STATION, { station: 'VE1ABC FN74' }], [T.FT8_STATION, { station: '' }],
    [T.FT8_SEND, { action: 3, parity: 1, hz: 2900, text: 'X1DEMO X2TEST RR73' }], [T.FT8_SEND, { action: 0, parity: 0, hz: 0, text: '' }],
    [T.FT8_TX, { run: 1, step: 9, stop: 6, parity: 0, hz: 200, wd_s: 0, text: '' }],
    [T.DECODE, { decoder: 1, kind: 0, raw: Uint8Array.of(0x41, 0x2A) }], [T.DECODE, { decoder: 2, kind: 0, raw: new Uint8Array(0) }]];
  for (const [t, f] of cases) assert.deepEqual(O.decodePayload(t, O.encodePayload(t, f)), f, O.NAMES[t]);
  assert.equal(toHex(O.encodePayload(T.FT8_SEND, { action: 1, parity: 0, hz: 1500, text: '' })), '0100dc05');
});

test('each refusal, as firmware/oproto gives it', () => {
  const V = O.Err.BAD_VALUE, L = O.Err.BAD_LENGTH;
  const rows = [[T.FT8_STATION, 'VE1ABC/QRP1 FN74XX', V], [T.FT8_SEND, '0400dc05', V], [T.FT8_SEND, '0102dc05', V], [T.FT8_SEND, '0100dc', L],
    [T.FT8_SEND, '0100dc05' + '41'.repeat(36), V], [T.FT8_TX, '00000000dc05', L], [T.FT8_TX, '00000000dc050000' + '41'.repeat(36), V],
    [T.DECODE, '01', L], [T.DECODE, '0000', V], [T.DECODE, '0400', V], [T.DECODE, '0103', V], [T.DECODE, '0201', V], [T.DECODE, '0300', V],
    [T.DECODE, '0108', V], [T.DECODE, '01014b41', L], [T.DECODE, '01014b412a00', L], [T.DECODE, '010201380102', L],
    [T.DECODE, '01020238010200', V], [T.DECODE, '0304' + '00'.repeat(17), L], [T.DECODE, '0304' + '00'.repeat(19), L], [T.DECODE, '0203', L]];
  for (const [t, h, e] of rows) {
    const p = t === T.FT8_STATION ? new TextEncoder().encode(h) : hex(h);
    assert.equal(code(() => O.decodePayload(t, p)), e, O.NAMES[t] + ' ' + h);
  }
  const dsc = hex(vec('decode_dsc_call').fields.raw);
  dsc[dsc.length - 1] = 13; // 13 info, at most 12
  assert.equal(code(() => O.decodeCheck(2, 3, dsc)), V);
  assert.equal(code(() => O.encodePayload(T.FT8_STATION, { station: 'VE1ABC/QRP1 FN74XY' })), V, 'over 17 is not sent');
  assert.equal(code(() => O.encodePayload(T.FT8_SEND, { action: 3, text: 'A'.repeat(36) })), V);
});

test('DECODE records read as the decoders give them', () => {
  assert.deepEqual(D.parse(payload('decode_navtex_start')), { decoder: 1, kind: 1, b1: 'K', b2: 'A', number: 42 });
  assert.equal(D.navtexHeader(D.parse(payload('decode_navtex_start'))), 'KA42');
  assert.deepEqual(D.parse(payload('decode_navtex_end')), { decoder: 1, kind: 2, complete: 1, chars: 312, lost: 2 });
  assert.equal(D.parse(payload('decode_navtex_text')).text, 'GALE WARNING*\n');
  const c = D.parse(payload('decode_dsc_call'));
  assert.deepEqual([c.line, c.format, c.category, c.eos, c.vhf, c.to, c.from, c.pos, c.utc, c.info], ['DISTRESS 2320001230 FIRE', 112, 112, 127, 0, '', '2320001230', '0512345678', '1234', []]);
  assert.deepEqual(Object.fromEntries(D.dscFields(c)), { Format: 'distress (112)', Category: 'distress (112)', From: '2320001230', To: '-',
    Position: "51°23'N 456°78'E", Time: '12:34 UTC', Band: 'HF' });
  const h = D.parse(payload('decode_hell'));
  assert.equal(h.first, 70000); assert.equal(h.cols.length, 2); assert.equal(h.cols[0].length, 14);
  const r = new D.Records();
  for (const n of ['decode_navtex_start', 'decode_navtex_text', 'decode_navtex_end', 'decode_dsc_call', 'decode_hell', 'decode_hell']) r.add(payload(n));
  assert.deepEqual(r.list.map(x => x.type), ['hell', 'dsc', 'navtex']);
  assert.deepEqual([r.list[2].header, r.list[2].text, r.list[2].lost, r.list[2].done], ['KA42', 'GALE WARNING*\n', 2, true]);
  assert.equal(r.list[0].cols.length, 4);
});

test('the send helpers check before they send and say what FT8_TX means', async () => {
  assert.ok(F.checkCall('VE1ABC') && F.checkCall('X1DEMO/P') && !F.checkCall('ABCDEF') && !F.checkCall('V1'));
  assert.ok(F.checkGrid('FN74') && !F.checkGrid('ZZ00') && !F.checkGrid('FN7'));
  assert.equal(F.caller('CQ X1DEMO FN74'), 'X1DEMO'); assert.equal(F.caller('CQ DX X1DEMO FN74'), 'X1DEMO'); assert.equal(F.caller('X2TEST X1DEMO -07'), 'X1DEMO');
  const none = { request() { throw new Error('sent'); } };
  await assert.rejects(F.send(none, O.Ft8Send.CQ, 0, 150, ''), /200 to 2900/);
  await assert.rejects(F.send(none, O.Ft8Send.TEXT, 0, 1500, ''), /No message/);
  await assert.rejects(F.setStation(none, 'ABC', 'FN74'), /callsign/);
  assert.equal(F.txLine({ run: 3, step: 3, stop: 0, parity: 1, hz: 1500, wd_s: 340, text: 'X2TEST X1DEMO -07' }),
    'Sending: report, odd slots at 1500 Hz. Watchdog: 5:40 left. On the air: X2TEST X1DEMO -07');
  assert.equal(F.txLine({ run: 0, step: 9, stop: 6, parity: 0, hz: 1500, wd_s: 0, text: 'CQ X1DEMO FN74' }),
    'Not sending. Last stop: the watchdog. Last sent: CQ X1DEMO FN74');
});

async function demo(opts) {
  const clock = { t: 1000 };
  const radio = new DemoRadio(opts);
  const s = new Session(new DemoTransport({ radio, now: () => clock.t, auto: false }), { name: 'node test', now: () => clock.t });
  await s.open();
  const run = async ms => { for (let i = 0; i < ms / 10; i++) { clock.t += 10; radio.tick(clock.t); } await flush(); };
  return { radio, s, run };
}

test('against the demo radio: station, a CQ walked to the end, stop and the refusals', async () => {
  const { radio, s, run } = await demo();
  assert.ok(s.has(O.Cap.FT8_TX));
  await assert.rejects(F.setStation(s, 'X1DEMO', 'FN74'), e => e.code === O.Err.LISTEN_ONLY, 'needs control');
  s.askControl(); await flush(); radio.operatorAccept(); await flush();
  assert.deepEqual(await F.setStation(s, 'x1demo', 'fn74'), { call: 'X1DEMO', grid: 'FN74' });
  await assert.rejects(F.send(s, O.Ft8Send.CQ, 0, 1500), e => e.code === O.Err.TX_REFUSED && /TX refused/.test(e.message), 'FT8 off');
  await F.setMode(s, 1);
  const tx = [];
  s.on('ft8tx', f => tx.push(f));
  let f = await F.send(s, O.Ft8Send.CQ, 0, 1500);
  assert.deepEqual([f.run, f.step, f.wd_s], [1, 1, 360]);
  await run(15000 * 7);
  const steps = [...new Set(tx.filter(x => x.run === 3).map(x => x.step + ' ' + x.text))]; // a watchdog minute pushes again
  assert.deepEqual(steps, ['1 CQ X1DEMO FN74', '3 X7DEMO X1DEMO -07', '5 X7DEMO X1DEMO RR73']);
  assert.deepEqual([tx[tx.length - 1].run, tx[tx.length - 1].step, tx[tx.length - 1].stop], [0, 7, 8]);
  f = await F.send(s, O.Ft8Send.ANSWER, 1, 1200, 'CQ X2TEST EM12');
  await run(15000 * 2);
  assert.equal(tx[tx.length - 1].text, 'X2TEST X1DEMO FN74');
  // the stop goes out at once, ahead of the requests that wait for their answers
  const sent = [], write = s.t.write.bind(s.t); s.t.write = b => { sent.push(b[3]); return write(b); };
  const slow = [F.setClock(s, 0), F.setClock(s, 0), F.setClock(s, 0)];
  assert.ok(F.stop(s, 1, 1200) >= 0, 'sent at once');
  const before = sent.length;
  await Promise.all(slow); await flush();
  s.t.write = write;
  assert.ok(before <= 2, 'nothing but the first request went before it: ' + before);
  f = tx[tx.length - 1];
  assert.deepEqual([f.run, f.step, f.stop], [0, 9, 1]);
  await assert.rejects(F.send(s, O.Ft8Send.TEXT, 0, 1500, 'good day, friend!'), e => e.code === O.Err.BAD_VALUE, 'free text');
  const ro = await demo({ rxOnly: true });
  ro.s.askControl(); await flush(); ro.radio.operatorAccept(); await flush();
  await F.setStation(ro.s, 'X1DEMO', 'FN74'); await F.setMode(ro.s, 1);
  await assert.rejects(F.send(ro.s, O.Ft8Send.CQ, 0, 1500), e => e.code === O.Err.RX_ONLY && /receive-only/.test(e.message));
  await s.close(); await ro.s.close();
});

test('against the demo radio: the decoder the mode picks, and its records', async () => {
  const { radio, s, run } = await demo();
  s.askControl(); await flush(); radio.operatorAccept(); await flush();
  const recs = new D.Records();
  s.on('decode', f => recs.add(f));
  assert.equal((await D.getDecoder(s)).value, 0);
  await run(30000);
  assert.equal(recs.list.length, 0, 'off sends nothing');
  assert.equal((await D.setDecoder(s, 1)).text, 'NavTex');
  await run(5000);
  assert.equal(recs.list[0].type, 'navtex'); assert.ok(recs.list[0].done); assert.match(recs.list[0].text, /MADE-UP/);
  await assert.rejects(D.setDecoder(s, 0), /pick another mode/);
  radio.state.rx_hz = 156525000;   // DSC from 30 MHz: channel 70
  assert.deepEqual([(await D.setDecoder(s, 3)).value, radio.menu.find(m => m.item === O.MODE_ROW).value], [2, 15]);
  await run(21000);
  assert.equal(recs.list[0].type, 'dsc'); assert.equal(recs.list[0].vhf, 1); assert.equal(recs.list[0].from, '1111111110');
  await s.close();
});

test('against the demo radio: APRS pushes made-up packets', async () => {
  const { radio, s, run } = await demo();
  s.askControl(); await flush(); radio.operatorAccept(); await flush();
  assert.ok(s.has(O.Cap.PACKET));
  const recs = new D.Records();
  s.on('packet', f => recs.addPacket(f));
  assert.equal((await D.setDecoder(s, 5)).text, 'APRS');
  await run(45000);
  assert.ok(recs.list.length >= 2, recs.list.length + ' packets');
  assert.ok(recs.list.every(p => p.from === 'X1DEMO-9' && p.to === 'APZ171' && p.lat !== undefined));
  await s.close();
});
