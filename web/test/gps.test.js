'use strict';
const test = require('node:test');
const assert = require('node:assert/strict');
const G = require('../gps.js');

// a made-up place in open sea, not anyone's position
const base = { fix: 1, flags: 0x3F, sats: 9, lat_e7: -123456789, lon_e7: 456789012, alt_dm: 1234, speed_dkmh: 125,
  course_dd: 2705, year: 2027, month: 3, day: 1, utc_ms: 3723004, grid: 'LG07ki55' };

test('a fix: quality, satellites, grid, UTC and the position apart', () => {
  const s = G.summary(base);
  assert.equal(s.fix, 'GPS');
  assert.equal(s.sats, 9);
  assert.equal(s.grid, 'LG07ki55');
  assert.equal(s.utc, '2027-03-01 01:02:03 UTC');
  assert.deepEqual(s.position, [['Latitude', '12.34568° S'], ['Longitude', '45.67890° E'],
    ['Altitude', '123.4 m'], ['Speed', '12.5 km/h'], ['Course', '270.5°']]);
});

test('no fix: no grid and no position, the time still shown', () => {
  const s = G.summary(Object.assign({}, base, { fix: 0, flags: 0x30, grid: '' }));
  assert.equal(s.fix, 'No fix');
  assert.equal(s.grid, '');
  assert.equal(s.position, null);
  assert.equal(s.utc, '2027-03-01 01:02:03 UTC');
});

test('flags missing: no date, no altitude, speed or course; grid from bytes', () => {
  const s = G.summary(Object.assign({}, base, { fix: 2, flags: 0x21, grid: Uint8Array.from(Buffer.from('JJ00aa')) }));
  assert.equal(s.fix, 'DGPS');
  assert.equal(s.grid, 'JJ00aa');
  assert.equal(s.utc, '01:02:03 UTC');
  assert.equal(s.position.length, 2);
  assert.equal(G.summary(Object.assign({}, base, { flags: 0 })).utc, '');
});

test('west and north, and an unknown quality', () => {
  const s = G.summary(Object.assign({}, base, { fix: 12, lat_e7: 1, lon_e7: -1800000000 }));
  assert.equal(s.fix, 'Fix 12');
  assert.equal(s.position[0][1], '0.00000° N');
  assert.equal(s.position[1][1], '180.00000° W');
});
