'use strict';
// PACKET (0x98) in the web app: the shared vectors parsed into from, to, path, info and an APRS position.
const test = require('node:test');
const assert = require('node:assert/strict');
const O = require('../oproto.js');
const D = require('../decoders.js');
const VECTORS = JSON.parse(require('fs').readFileSync(require('path').join(__dirname, '../../firmware/oproto/vectors.json'), 'utf8')).vectors;
const payload = v => Uint8Array.from(Buffer.from(v.frame, 'hex')).subarray(6, -2);

test('the PACKET vectors parse: plain and compressed positions', () => {
  const get = n => D.packet(O.decodePayload(O.T.PACKET, payload(VECTORS.find(v => v.name === n))), 0);
  const a = get('packet_aprs');
  assert.deepEqual([a.from, a.to, a.path, a.info], ['N0CALL-9', 'APZ171', 'WIDE1-1,WIDE2-1', '!4903.50N/07201.75W-Test 001234']);
  assert.ok(Math.abs(a.lat - 49.058333) < 1e-5 && Math.abs(a.lon + 72.029167) < 1e-5);
  const c = get('packet_compressed');
  assert.deepEqual([c.from, c.path], ['N0CALL-7', 'N0DIGI-1*,WIDE2-1']);
  assert.ok(Math.abs(c.lat - 49.5) < 1e-4 && Math.abs(c.lon + 72.75) < 1e-4);
});

test('PACKET refused: short, port, flags', () => {
  const p = D.ax25Ui('APZ171', 'N0CALL', [], 'hi');
  const msg = (port, flags, f) => Uint8Array.from([port, flags, ...f]);
  assert.throws(() => O.decodePayload(O.T.PACKET, msg(0, 0, p.subarray(0, 14))), e => e.code === O.Err.BAD_LENGTH);
  assert.throws(() => O.decodePayload(O.T.PACKET, msg(1, 0, p)), e => e.code === O.Err.BAD_VALUE);
  assert.throws(() => O.decodePayload(O.T.PACKET, msg(0, 2, p)), e => e.code === O.Err.BAD_VALUE);
  assert.equal(O.decodePayload(O.T.PACKET, msg(0, 0, p)).raw.length, p.length);
});

test('positions: timestamped, southern and eastern, ambiguous; Mic-E and other text give none', () => {
  const t = D.aprsPosition('@092345z3351.  S/15112.  E>');
  assert.ok(Math.abs(t.lat + 33.85) < 1e-6 && Math.abs(t.lon - 151.2) < 1e-6);
  assert.equal(D.aprsPosition("`(_fn\"Oj/]"), null);
  assert.equal(D.aprsPosition(':N0CALL   :hello{1'), null);
  const r = new D.Records();
  const p = r.addPacket({ port: 0, flags: 0, raw: D.ax25Ui('APZ171', 'N0CALL', [], '>status\u0001') }, 5);
  assert.deepEqual([p.info, p.path, p.lat, p.time, r.list.length], ['>status.', '', undefined, 5, 1]);
});
