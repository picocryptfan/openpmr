'use strict';
// Contests in the logbook (contest.js): the dupe rule, serials counted per contest, the exchange text, the ADIF
// contest fields and the Cabrillo 3.0 lines. Made-up calls; no radio.
const test = require('node:test');
const assert = require('node:assert/strict');
const L = require('../log.js');
const C = require('../contest.js');

const t0 = Date.UTC(2026, 10, 28, 0, 2, 0);
const wpx = Object.assign(C.preset('serial'), { start: t0 - 60000 });
const qso = (c, call, min, o, rcvd, serial) => C.makeQso(c, Object.assign({ call, on: t0 + min * 60000, freq_hz: 14025300, mode: 'CW',
  station_call: 'X7DEMO' }, o), rcvd || { rst: '599', serial: '7' }, serial);

test('the dupe rule: per band and mode, per band, once; only this contest\'s records', () => {
  const list = [qso(wpx, 'X1ABC', 0, {}, null, 1), qso(wpx, 'X2DEF', 1, { freq_hz: 7012000 }, null, 2),
    L.makeRecord({ call: 'X3GHI', on: t0 + 120000, freq_hz: 14025000, mode: 'CW' }),            // not a contest QSO
    qso(Object.assign({}, wpx, { start: 0, name: 'CQ-WPX-CW' }), 'X4JKL', -120, {}, null, 1)];    // before the start
  assert.equal(C.dupeOf(wpx, list, 'x1abc', '20m', 'CW').id, list[0].id);
  assert.equal(C.dupeOf(wpx, list, 'X1ABC', '40m', 'CW'), null);
  assert.equal(C.dupeOf(wpx, list, 'X1ABC', '20m', 'SSB'), null);
  assert.equal(C.dupeOf(wpx, list, 'X3GHI', '20m', 'CW'), null);
  assert.equal(C.dupeOf(wpx, list, 'X4JKL', '20m', 'CW'), null);
  assert.equal(C.dupeOf(wpx, list, 'X1ABC', '20m', 'CW', list[0].id), null, 'a record is not its own dupe');
  assert.equal(C.dupeOf(Object.assign({}, wpx, { dupes: 'band' }), list, 'X1ABC', '20m', 'SSB').id, list[0].id);
  assert.equal(C.dupeOf(Object.assign({}, wpx, { dupes: 'once' }), list, 'X1ABC', '40m', 'SSB').id, list[0].id);
  assert.equal(C.dupeOf(wpx, list, '', '20m', 'CW'), null);
});

test('serials count per contest, from the highest sent, and are not reused after a delete', () => {
  assert.equal(C.nextSerial(wpx, []), 1);
  const other = Object.assign(C.preset('serial'), { name: 'X-TEST', start: t0 - 60000 });
  const list = [qso(wpx, 'X1ABC', 0, {}, null, 1), qso(wpx, 'X2DEF', 1, {}, null, 2), qso(wpx, 'X5MNO', 3, {}, null, 3),
    qso(other, 'X6PQR', 2, {}, null, 40)];
  assert.equal(C.nextSerial(wpx, list), 4);
  assert.equal(C.nextSerial(wpx, list.filter((r, i) => i !== 1)), 4);
  assert.equal(C.nextSerial(other, list), 41);
  assert.equal(C.nextSerial(Object.assign({}, wpx, { start: t0 + 3600000 }), list), 1, 'a new start counts from 1');
});

test('the exchange text and the received checks', () => {
  assert.equal(C.exchangeText(wpx, 'CW', 14), '599 014');
  assert.equal(C.exchangeText(wpx, 'SSB', 14), '59 014');
  assert.equal(C.exchangeText(wpx, 'SSB', 1234), '59 1234');
  const fd = C.makeContest({ name: 'arrl-fd', fields: ['free', 'section'], my: { free: '1b', section: 'mar' } });
  assert.equal(fd.name, 'ARRL-FD');
  assert.equal(C.exchangeText(fd, 'SSB', 1), '1B MAR');
  assert.equal(C.checkReceived(wpx, { rst: '', serial: '12' }), '');
  assert.equal(C.checkReceived(wpx, { rst: '5x9', serial: 'ab' }), 'Check the RST "5X9", the serial "AB".');
  assert.equal(C.checkReceived(C.preset('zone'), { zone: '41' }), '');
  assert.equal(C.checkReceived(C.preset('zone'), { zone: '91' }), 'Check the zone "91".');
  assert.equal(C.checkReceived(fd, { free: '2A' }), 'Check the section.');
});

test('a contest QSO keeps its contest fields in ADIF', () => {
  const r = qso(wpx, 'X1ABC', 0, {}, { rst: '', serial: '007' }, 14);
  assert.deepEqual([r.rst_sent, r.rst_rcvd], ['599', '599']);
  assert.deepEqual(r.extra, { CONTEST_ID: 'CQ-WPX-CW', STX: '14', SRX: '7', STX_STRING: '14', SRX_STRING: '7' });
  const adif = L.exportAdif([r], t0);
  for (const f of ['<CONTEST_ID:9>CQ-WPX-CW', '<STX:2>14', '<SRX:1>7', '<STX_STRING:2>14', '<SRX_STRING:1>7']) assert.ok(adif.includes(f), f);
  const back = L.importPlan(adif, []).add[0];
  assert.deepEqual(back.extra, r.extra);
  assert.equal(C.nextSerial(wpx, [back]), 15);
});

test('the Cabrillo 3.0 header and QSO lines', () => {
  const zone = Object.assign(C.makeContest({ name: 'CQ-WW-SSB', fields: ['rst', 'zone'], my: { zone: '5' } }), { start: t0 - 60000 });
  const list = [
    C.makeQso(zone, { call: 'X2DEF', on: t0 + 600000, freq_hz: 7150500, mode: 'SSB', submode: 'LSB', station_call: 'X7DEMO' }, { rst: '57', zone: '14' }, 2),
    C.makeQso(zone, { call: 'X1ABC', on: t0, freq_hz: 14205000, mode: 'SSB', submode: 'USB' }, { zone: '33' }, 1),
    C.makeQso(zone, { call: 'X9VHF', on: t0 + 900000, freq_hz: 50125000, mode: 'FM' }, { zone: '5' }, 3),
    L.makeRecord({ call: 'X3GHI', on: t0 + 300000, freq_hz: 14200000, mode: 'SSB' })];
  const text = C.exportCabrillo(zone, list, { CALLSIGN: 'x7demo', 'CATEGORY-OPERATOR': 'SINGLE-OP', 'CATEGORY-POWER': 'LOW',
    SOAPBOX: 'First line\nSecond line', NAME: '', EMAIL: 'a  b' });
  assert.deepEqual(text.split('\r\n'), [
    'START-OF-LOG: 3.0',
    'CALLSIGN: X7DEMO',
    'CONTEST: CQ-WW-SSB',
    'CATEGORY-OPERATOR: SINGLE-OP',
    'CATEGORY-POWER: LOW',
    'EMAIL: a b',
    'SOAPBOX: First line',
    'SOAPBOX: Second line',
    'CREATED-BY: pmr171-web',
    'QSO: 14205 PH 2026-11-28 0002 X7DEMO        59     5      X1ABC         59     33',
    'QSO:  7151 PH 2026-11-28 0012 X7DEMO        59     5      X2DEF         57     14',
    'QSO:    50 FM 2026-11-28 0017 X7DEMO        59     5      X9VHF         59     5',
    'END-OF-LOG:', '']);
  assert.equal(C.cabFreq(L.makeRecord({ band: '20m' })), '14000');
  assert.equal(C.cabFreq(L.makeRecord({ band: '70cm' })), '432');
  assert.deepEqual(['CW', 'SSB', 'AM', 'FM', 'RTTY', 'MFSK'].map(C.cabMode), ['CW', 'PH', 'PH', 'FM', 'RY', 'DG']);
});
