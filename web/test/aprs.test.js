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

// Mic-E frames built by hand from APRS 1.0.1 chapter 10's tables; made-up callsigns and places
const close = (a, b, e) => assert.ok(Math.abs(a - b) < (e || 1e-6), a + ' is not ' + b);
const mic = (dest, info) => D.packet({ port: 0, flags: 0, raw: D.ax25Ui(dest, 'X1TEST-9', ['WIDE1-1'], info) }, 1);

test('Mic-E: north and west, standard message, speed, course, symbol, a Kenwood', () => {
  // 49 03.50 N: T(4, std 1) Y(9, std 1) 0(0, 0) S(3, north) 5(5, offset 0) P(0, west); 072 01.75 W; 25 knots at 251
  const p = mic('TY0S5P', '`dYg\x1ePO>/]Hello=');
  const m = p.micE;
  close(p.lat, 49 + 3.5 / 60); close(p.lon, -(72 + 1.75 / 60));
  assert.deepEqual([m.msg, m.current, m.speed, m.course, m.symbol, m.radio, m.comment, m.ambiguity], ['En Route', true, 25, 251, '/>', 'Kenwood TM-D710', 'Hello', 0]);
  assert.equal(p.comment, 'Hello');
});

test('Mic-E: south and west, custom message, two ambiguity digits, old fix, a TinyTrack', () => {
  // 22 54.__ S: C(2, custom 1) 2(2, 0) F(5, custom 1) 4(4, south) L(space, offset 0) Z(space, west); 043 12.34 W cut to 12
  const m = mic('C2F4LZ', "'G(>\x1c\x1c\x1c[/'test|3").micE;
  close(m.lat, -(22 + 54 / 60)); close(m.lon, -(43 + 12 / 60));
  assert.deepEqual([m.msg, m.current, m.speed, m.course, m.symbol, m.ambiguity, m.radio, m.comment], ['Custom-2', false, 0, 0, '/[', 2, 'Byonics TinyTrack3', 'test']);
});

test('Mic-E: north and east past 100 degrees, speed and course wrapped, altitude, a Yaesu', () => {
  // 01 17.20 N, Off Duty (std 111), offset +100, east; 104 30.50 E (104 + 8); speed 80*10 - 800, course 400 - 400
  const m = mic('PQQWR0', '`p:Nl \x1ck/`"4T}Hi_$').micE;
  close(m.lat, 1 + 17.2 / 60); close(m.lon, 104 + 30.5 / 60);
  assert.deepEqual([m.msg, m.speed, m.course, m.symbol, m.alt, m.radio, m.comment], ['Off Duty', 0, 0, '/k', 61, 'Yaesu FT1D', 'Hi']);
  // 0-9 degrees: offset +100, d + 118; mixed standard and custom bits: Unknown
  const n = mic('PA0WR0', '`x\x58\x1c\x1c\x1c\x1c-/').micE;
  close(n.lon, 2, 1e-9);
  assert.equal(n.msg, 'Unknown');
  // not Mic-E: a bad destination character, or a short info field
  assert.equal(D.micE('TY0S5!', Uint8Array.from(Buffer.from('`dYg\x1ePO>/', 'latin1'))), null);
  assert.equal(mic('TY0S5P', '`dYg').micE, undefined);
});

test('station list: one row per callsign, newest first, distance and bearing from a grid', () => {
  close(D.gridLatLon('FN74').lat, 44.5); close(D.gridLatLon('FN74').lon, -65);
  close(D.gridLatLon('fn74ab').lon, -66 + 2.5 / 60, 1e-9);
  assert.equal(D.gridLatLon('ZZ99'), null);
  const e = D.distBearing({ lat: 0, lon: 0 }, { lat: 0, lon: 1 });
  close(e.km, 111.195, 1e-3); close(e.deg, 90);
  const s = new D.Stations();
  const add = (src, info, t, path) => s.add(D.packet({ port: 0, flags: 0, raw: D.ax25Ui('APZ171', src, path || [], info) }, t));
  add('X1AAA-9', '!4903.50N/07201.75W-first', 10, ['WIDE1-1']);
  add('X2BBB', '>just a status', 20);
  add('X1AAA-9', '>moving on', 30, ['X1DIG', 'WIDE2-1']);
  add('X1AAA', '!4500.00N/06300.00W-another SSID', 25);
  const rows = s.list();
  assert.deepEqual(rows.map(r => [r.call, r.count, r.last]), [['X1AAA-9', 2, 30], ['X1AAA', 1, 25], ['X2BBB', 1, 20]]);
  assert.deepEqual([rows[0].comment, rows[0].path, rows[2].comment, rows[2].lat], ['moving on', 'X1DIG,WIDE2-1', 'just a status', undefined]);
  close(rows[0].lat, 49 + 3.5 / 60);
  assert.equal(rows[0].km, undefined);
  const g = s.list('FN74');
  assert.ok(g[0].km > 600 && g[0].km < 800 && g[0].deg > 300 && g[0].deg < 330, g[0].km + ' km ' + g[0].deg);
  assert.equal(g[2].km, undefined);
  s.clear();
  assert.equal(s.list().length, 0);
});
