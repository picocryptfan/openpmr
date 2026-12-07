'use strict';
const test = require('node:test');
const assert = require('node:assert/strict');
const O = require('../oproto.js');
const S = require('../sat.js');

const L1 = '1 25544U 98067A   26336.50000000  .00016717  00000-0  10270-3 0  9005'.padEnd(69, '0').slice(0, 69);
const L2 = '2 25544  51.6400 208.9163 0006317  69.9862 290.2045 15.50000000 10001'.padEnd(69, '0').slice(0, 69);

test('satellite types, cap bit 25, directions', () => {
  assert.deepEqual([O.T.SAT_LIST, O.T.SAT_SET, O.T.SAT_CLEAR, O.T.SAT_CTL, O.T.SAT_STATE], [0xAA, 0xAB, 0xAC, 0xAD, 0xAE]);
  assert.equal(O.NAMES[0xAE], 'SAT_STATE'); assert.equal(O.Cap.SAT, 1 << 25);
  assert.ok(O.RADIO_TYPES.has(O.T.SAT_STATE));
  assert.ok(!O.RADIO_TYPES.has(O.T.SAT_CTL));
});

test('SAT_STATE decodes and encodes the radio layout (41 bytes, as test_oproto)', () => {
  const m = { state: 1, slot: 2, time_src: 2, pos_src: 1, az_x10: 3599, el_x10: -12, rate_mms: -6500000, rx_hz: 9493, tx_hz: -3166,
    down_hz: 437800000, up_hz: 145990000, rise_s: 1796256000, peak_s: 1796256300, set_s: 1796256600, peak_el: 41 };
  const p = O.encodePayload(O.T.SAT_STATE, m);
  assert.equal(p.length, 41);
  assert.deepEqual([p[0], p[2], p[3], p[4], p[5], p[6], p[40]], [1, 2, 1, 0x0F, 0x0E, 0xF4, 41]);
  assert.deepEqual(O.decodePayload(O.T.SAT_STATE, p), m);
  assert.throws(() => O.decodePayload(O.T.SAT_STATE, p.subarray(0, 40)));
  const s = S.summary(m);
  assert.deepEqual([s.state, s.az, s.el, s.rate, s.rx, s.tx, s.time, s.pos], ['tracking', '359.9', '-1.2', '-6.500', 9493, -3166, 'the app', 'GPS']);
  assert.match(s.pass, /^00:00:00 UTC to 00:10:00 UTC, peak 41 deg at 00:05:00 UTC$/);
});

test('SAT_CTL encodes 23 bytes, the app position signed', () => {
  const f = { action: 1, slot: 2, down_hz: 437800000, up_hz: 145990000, pos: 1, lat_e7: 446500000, lon_e7: -635700000, alt_dm: -50 };
  const p = O.encodePayload(O.T.SAT_CTL, f);
  assert.equal(p.length, 23);
  assert.deepEqual([p[0], p[1], p[2], p[5], p[10]], [1, 2, 0x40, 0x1A, 1]);
  assert.deepEqual(O.decodePayload(O.T.SAT_CTL, p), f);
  assert.deepEqual(Array.from(O.encodePayload(O.T.SAT_CLEAR, { slot: 0xFF })), [0xFF]);
});

test('SAT_SET payload: slot, name, the two 69-character lines; bad ones refused here', () => {
  const p = S.setPayload(3, 'ISS', L1, L2);
  assert.equal(p.length, 2 + 3 + 138);
  assert.deepEqual([p[0], p[1], String.fromCharCode(p[2], p[3], p[4]), p[5], p[74]], [3, 3, 'ISS', 0x31, 0x32]);
  assert.deepEqual(Array.from(O.encodePayload(O.T.SAT_SET, { raw: p })), Array.from(p));
  assert.throws(() => S.setPayload(3, 'ISS', L1.slice(0, 68), L2));
  assert.throws(() => S.setPayload(16, 'ISS', L1, L2));
  assert.throws(() => S.setPayload(0, 'X'.repeat(25), L1, L2));
  assert.throws(() => S.setPayload(0, '', L1, L2));
});

test('SAT_LIST: the radio list parsed, an ask is empty', () => {
  const p = S.listPayload([{ name: 'ISS', cat: 25544, epoch_s: 1796256000 }, null, { name: 'SO-50', cat: 27607, epoch_s: 1 }]);
  assert.equal(p.length, 1 + 16 * 10 + 3 + 5);
  const l = S.listParse(p);
  assert.equal(l.length, 16);
  assert.deepEqual(l[0], { slot: 0, present: true, cat: 25544, epoch_s: 1796256000, name: 'ISS' });
  assert.deepEqual([l[1].present, l[2].name, l[2].cat], [false, 'SO-50', 27607]);
  assert.equal(S.listParse(new Uint8Array(0)), null);
  assert.throws(() => S.listParse(p.subarray(0, p.length - 1)));
  assert.throws(() => S.listParse(Uint8Array.from([...p, 0])));
});

test('split: named and unnamed sets, CR LF, stray lines skipped', () => {
  const t = 'ISS (ZARYA)\r\n' + L1 + '\r\n' + L2 + '\r\n\r\nnoise\n' + L1.replace('25544', '27607') + '\n' + L2 + '\n';
  const s = S.split(t);
  assert.equal(s.length, 2);
  assert.deepEqual([s[0].name, s[0].l1, s[0].l2], ['ISS (ZARYA)', L1, L2]);
  assert.equal(s[1].name, 'noise');
  assert.deepEqual(S.split(L1 + '\n' + L2).map(x => x.name), ['25544']);
  assert.equal(S.reason(2), 'a line\'s checksum is wrong');
});

test('a fetched group (made-up answer): names, catalogue numbers, periods, deep space marked, stray lines skipped', () => {
  const geo = L2.slice(0, 52) + ' 1.00270000' + L2.slice(63);
  const text = 'TESTSAT-1 (XO-99)   \r\n' + L1 + '\r\n' + L2 + '\r\n' + 'not a set\r\n' + 'GEOSAT\r\n' + L1 + '\r\n' + geo + '\r\n\r\n';
  const g = S.group(text);
  assert.equal(g.length, 2);
  assert.deepEqual([g[0].name, g[0].cat, g[0].deep, g[1].name, g[1].deep], ['TESTSAT-1 (XO-99)', '25544', false, 'GEOSAT', true]);
  assert.equal(g[0].period_min.toFixed(2), '92.90');
  assert.equal(Math.round(g[1].period_min), 1436);
  assert.deepEqual(S.group('No GP data found\n'), []);
  assert.equal(S.FETCH_URL, 'https://celestrak.org/NORAD/elements/gp.php?GROUP=amateur&FORMAT=tle');
});

test('the sets\' age: from each set\'s epoch (line 1, columns 19-32), the oldest shown; none asks for sets, past 7 days asks again', () => {
  const t0 = Date.UTC(2026, 11, 1, 12), day = 86400000;
  const l1 = e => '1 25544U 98067A   ' + e + ' .00016717  00000-0  10270-3 0  9000';   // made up
  assert.equal(S.epochMs(l1('26335.50000000')), t0);
  assert.equal(S.epochMs(l1('99001.00000000')), Date.UTC(1999, 0, 1));
  assert.equal(S.epochMs(l1('56001.00000000')), Date.UTC(2056, 0, 1));
  assert.equal(S.epochMs(l1('26x35.50000000')), null);
  assert.equal(S.epochMs('short'), null);
  assert.deepEqual([S.age([], t0).stale, S.age([], t0).days], [true, null]);
  assert.match(S.age([null], t0).text, /^No sets listed/);
  assert.equal(S.age([t0], t0 + 3600000).text, 'Oldest set\'s epoch: today.');
  assert.equal(S.age([t0, t0 - day, t0 + day], t0).text, 'Oldest set\'s epoch: 1 day ago.');
  assert.deepEqual([S.age([t0], t0 + 7 * day).stale, S.age([t0], t0 + 7 * day).days], [false, 7]);
  assert.equal(S.age([t0], t0 + 7 * day + 1).stale, true);
  assert.equal(S.age([t0 + 5 * day, null, S.epochMs(l1('26335.50000000'))], t0 + 9 * day).text,
    'Oldest set\'s epoch: 9 days ago, older than 7 days: fetch the sets again.');
  assert.equal(S.age([t0 + day], t0).days, 0);   // a clock set back reads as today
});

test('the page may connect to CelesTrak, the fetch address\'s origin (the spots hosts are spots.test.js\'s)', () => {
  const html = require('node:fs').readFileSync(require('node:path').join(__dirname, '..', 'index.html'), 'utf8');
  const csp = html.match(/Content-Security-Policy" content="([^"]*)"/)[1];
  const hosts = csp.match(/(?:^|; )connect-src ([^;]*);/)[1].split(' ');
  assert.deepEqual(hosts, ['https://celestrak.org', 'https://api.pota.app', 'https://spots.wwff.co',
    'https://api.github.com', 'https://release-assets.githubusercontent.com', 'https://objects.githubusercontent.com']);
  assert.equal(new URL(S.FETCH_URL).origin, 'https://celestrak.org');
});
