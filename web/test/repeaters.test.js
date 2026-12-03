'use strict';
// The repeater directory import (repeaters.js): made-up lists in JSON, GeoJSON and CSV with Open Repeater-like
// column names, the field mapping, the distance and band filters and the free-slot plan. No network, no radio.
const test = require('node:test');
const assert = require('node:assert/strict');
const R = require('../repeaters.js');

const HOME = { lat: 44.65, lon: -63.57 };
const JSON_FILE = JSON.stringify({ results: [
  { callsign: 'X1RPT', frequency: '146.940', offset: '-0.600', ctcss: '82.5', mode: 'FM', city: 'Haliville', latitude: 44.66, longitude: -63.6, status: 'On-air' },
  { callsign: 'X2RPT', frequency: 444.5, input: 449.5, dcs: 'D023', mode: 'FM, DMR', city: 'Écoleton', latitude: 44.9, longitude: -63.9 },
  { callsign: 'X3DMR', frequency: '442.1', offset: '+5', mode: 'DMR', color_code: 3, latitude: 44.7, longitude: -63.5 },
  { callsign: 'X4DST', frequency: '145.33', offset: '-600', mode: 'D-STAR', latitude: 44.6, longitude: -63.4 },
  { callsign: 'X5FAR', frequency: '147.12', offset: '0.6', ctcss: '100', mode: 'FM', latitude: 46.2, longitude: -60.2 },
  { callsign: 'X6OFF', frequency: '146.67', offset: '-0.6', mode: 'FM', status: 'Off-air', latitude: 44.65, longitude: -63.57 },
  { callsign: 'X7SIX', frequency: '53.05', offset: '-1', mode: 'FM', latitude: 44.65, longitude: -63.58 },
  { callsign: 'X8BAD', frequency: '146.82', offset: '-0.6', ctcss: '99.9', latitude: 44.65, longitude: -63.57 },
  { callsign: 'X9NOF', frequency: '', latitude: 44.65, longitude: -63.57 }] });
const work = n => Array.from({ length: n }, (_, i) => ({ index: i, rx_hz: 0 }));

test('a JSON list: the fields mapped to a channel\'s', () => {
  const { reps, errors, mapped } = R.parse(JSON_FILE);
  assert.deepEqual(errors, [{ line: 9, error: 'No output frequency.' }]);
  assert.ok(mapped.includes('out <- frequency') && mapped.includes('cc <- color_code'), mapped.join());
  const [a, b, c, d] = reps;
  assert.deepEqual([a.rx_hz, a.tx_hz, a.tx_tone, a.rx_tone, a.mode, a.off], [146940000, 146340000, 825, 0, 5, false]);
  assert.deepEqual([b.tx_hz, b.dcs, b.mode], [449500000, 0o23, 5], 'FM or DMR goes in as FM; an input column wins');
  assert.deepEqual([c.tx_hz, c.mode, c.cc], [447100000, 9, 3]);
  assert.ok(Number.isNaN(d.mode));
  assert.equal(R.hzOf('146940000'), 146940000); assert.equal(R.hzOf('146940'), 146940000); assert.equal(R.offsetOf('-600'), -600000);
});

test('the plan: distance and band filters, nearest first, free slots, nothing the radio can\'t hold', () => {
  const { reps } = R.parse(JSON_FILE);
  const w = work(6); w[0] = { index: 0, rx_hz: 146940000, tx_hz: 146340000, mode: 5 }; w[2] = { index: 2, rx_hz: 7100000, tx_hz: 7100000, mode: 0 };
  const p = R.plan(reps, w, Object.assign({ km: 50, bands: ['2 m', '70 cm'], nameMax: 12 }, HOME));
  assert.deepEqual([p.far, p.band, p.off, p.full], [1, 1, 1, 0]);
  assert.deepEqual(p.add.map(x => [x.chan.index, x.chan.name]), [[1, 'X3DMR'], [3, 'X2RPT Ecolet']]);
  assert.deepEqual(p.add[0].chan, { index: 1, rx_hz: 442100000, tx_hz: 447100000, mode: 9, rx_tone: 0, tx_tone: 0, rx_dcs: 0, tx_dcs: 0,
    name: 'X3DMR', flags: 0, dmr_cc: 3 });
  assert.deepEqual([p.add[1].chan.rx_dcs, p.add[1].chan.tx_dcs], [0o23, 0o23]);
  assert.deepEqual(p.skipped.map(s => s.rep.call + ': ' + s.why), ['X8BAD: the tone is not in the radio\'s 55-tone table',
    'X1RPT: already in channel 0', 'X4DST: the mode D-STAR is not one this radio has']);
  assert.ok(p.add[0].km < 10);
  const all = R.plan(reps, work(2), {});
  assert.equal(all.add.length, 2); assert.equal(all.full, 3);
  assert.throws(() => R.plan(reps, work(2), { km: 10 }), /Give a point/);
});

test('a CSV list and a GeoJSON list', () => {
  const csv = 'Callsign,Output Frequency,Input Frequency,Tone,TSQ,Mode,Nearest City,Lat,Lng\r\n'
    + 'X1CSV,146.760,146.160,D125N,,FM,"Town, North",44.6,-63.6\r\n'
    + 'X2CSV,145.290,144.690,123,123,,"Say ""hi""",,\r\n';
  const { reps, errors } = R.parse(csv);
  assert.deepEqual(errors, []);
  assert.deepEqual([reps[0].dcs, reps[0].tx_tone, reps[0].city, reps[0].line], [0o125, 0, 'Town, North', 2]);
  assert.deepEqual([reps[1].tx_tone, reps[1].rx_tone, reps[1].mode, reps[1].city, Number.isNaN(reps[1].lat)], [1230, 1230, 5, 'Say "hi"', true]);
  const geo = JSON.stringify({ type: 'FeatureCollection', features: [{ type: 'Feature', geometry: { type: 'Point', coordinates: [-63.5, 44.7] },
    properties: { call: 'X1GEO', downlink: 145.11, uplink: 144.51, ctcss: 151.4 } }] });
  const g = R.parse(geo).reps[0];
  assert.deepEqual([g.call, g.rx_hz, g.tx_hz, g.tx_tone, g.lat, g.lon], ['X1GEO', 145110000, 144510000, 1514, 44.7, -63.5]);
  assert.throws(() => R.parse('Call,Place\nX1,Y\n'), /No frequency column/);
  assert.throws(() => R.parse('{"a":1}'), /No list of repeaters/);
});
