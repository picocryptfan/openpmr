'use strict';
// Spots (spots.js): made-up spots in POTA's and WWFF's shapes (no calls or references from the real feeds), the
// filters, the fields a tap sets, nothing tuned while listen-only, the tune link's checks, and a tap's fields taken
// by the demo radio through the same setState the page uses. No network.
const test = require('node:test');
const assert = require('node:assert/strict');
const O = require('../oproto.js');
const S = require('../spots.js');
const { Session } = require('../link.js');
const { DemoRadio, DemoTransport } = require('../demo.js');

const NOW = Date.UTC(2026, 11, 3, 15, 0, 0);
const POTA = [
  { spotId: 1, activator: 'XX1AAA', frequency: '14062', mode: 'CW', reference: 'ZZ-0001', spotTime: '2026-12-03T14:55:00', comments: 'test cw', source: 'RBN', invalid: null },
  { spotId: 2, activator: 'XX2BBB', frequency: '7185.5', mode: 'SSB', reference: 'ZZ-0002', spotTime: '2026-12-03T14:20:00', comments: '', invalid: null },
  { spotId: 3, activator: 'XX3CCC', frequency: '14075.2', mode: 'FT8', reference: 'ZZ-0003', spotTime: '2026-12-03T14:58:00', comments: '<b>x</b>', invalid: null },
  { spotId: 4, activator: 'XX4DDD', frequency: '', mode: 'CW', reference: 'ZZ-0004', spotTime: '2026-12-03T14:58:00', invalid: null },
  { spotId: 5, activator: 'XX5EEE', frequency: '146520', mode: 'FM', reference: 'ZZ-0005', spotTime: '2026-12-03T14:59:00', invalid: true },
];
const WWFF = [
  { id: 10, activator: 'XX6FFF', frequency_khz: 146520, mode: 'FM', reference: 'ZZFF-0001', remarks: 'made up', spot_time: NOW / 1000 - 120 },
  { id: 11, activator: 'XX7GGG', frequency_khz: 5357.5, mode: 'SSB', reference: 'ZZFF-0002', remarks: '', spot_time: NOW / 1000 - 7200 },
  { id: 12, activator: 'XX8HHH', frequency_khz: 21080, mode: 'RTTY', reference: 'ZZFF-0003', remarks: '', spot_time: NOW / 1000 - 60 },
  { id: 13, activator: 'XX9III', frequency_khz: 10120, mode: 'WEIRD', reference: 'ZZFF-0004', remarks: '', spot_time: NOW / 1000 - 60 },
];

test('each feed parses into one shape; bad and invalid spots are dropped', () => {
  const p = S.fromPota(POTA), w = S.fromWwff(WWFF);
  assert.equal(p.length, 3);
  assert.deepEqual(p[0], { call: 'XX1AAA', ref: 'ZZ-0001', hz: 14062000, mode: 'CW', time_ms: Date.UTC(2026, 11, 3, 14, 55), comment: 'test cw', source: 'POTA' });
  assert.equal(p[1].hz, 7185500);
  assert.equal(p[2].comment, '<b>x</b>');   // kept as text; the page shows it with textContent
  assert.equal(w.length, 4);
  assert.deepEqual(w[0], { call: 'XX6FFF', ref: 'ZZFF-0001', hz: 146520000, mode: 'FM', time_ms: NOW - 120000, comment: 'made up', source: 'WWFF' });
  assert.deepEqual(S.fromPota({ not: 'a list' }), []);
});

test('fetchAll reads each feed with GET and no credentials, names a failed one, keeps the others', async () => {
  const seen = [];
  const fetchFn = async (url, opt) => {
    seen.push([url, opt.method, opt.credentials, opt.referrerPolicy]);
    if (url === S.FEEDS.WWFF) return { ok: false, status: 503 };
    return { ok: true, json: async () => POTA };
  };
  const r = await S.fetchAll(fetchFn);
  assert.equal(r.spots.length, 3);
  assert.deepEqual(r.errors, ['WWFF: HTTP 503']);
  assert.equal(r.spots[0].call, 'XX3CCC');   // newest first
  assert.deepEqual(seen.map(x => x.slice(1)), [['GET', 'omit', 'no-referrer'], ['GET', 'omit', 'no-referrer']]);
});

test('filters by band, mode, source and age', () => {
  const all = S.fromPota(POTA).concat(S.fromWwff(WWFF));
  const calls = by => S.filter(all, by, NOW).map(s => s.call).sort();
  assert.deepEqual(calls({ band: '20 m' }), ['XX1AAA', 'XX3CCC']);
  assert.deepEqual(calls({ mode: 'SSB' }), ['XX2BBB', 'XX7GGG']);
  assert.deepEqual(calls({ mode: 'data' }), ['XX3CCC', 'XX8HHH']);
  assert.deepEqual(calls({ mode: 'other' }), ['XX9III']);
  assert.deepEqual(calls({ source: 'WWFF', max_age_min: 30 }), ['XX6FFF', 'XX8HHH', 'XX9III']);
  assert.deepEqual(calls({ band: '2 m', mode: 'FM', source: 'POTA' }), []);
  assert.equal(calls({}).length, 7);
});

test('refresh limits: the timer once a minute, the press every 15 s', () => {
  assert.ok(S.due(0, NOW, true));
  assert.ok(!S.due(NOW, NOW + 59999, true) && S.due(NOW, NOW + 60000, true));
  assert.ok(!S.due(NOW, NOW + 14999, false) && S.due(NOW, NOW + 15000, false));
});

test('what each spot mode tunes to', () => {
  const M = m => O.MODES.indexOf(m);
  assert.deepEqual(S.tuneFields('CW', 14062000), { rx_hz: 14062000, mode: M('CW') });
  assert.deepEqual(S.tuneFields('SSB', 7185500), { rx_hz: 7185500, mode: M('LSB') });
  assert.deepEqual(S.tuneFields('SSB', 5357500), { rx_hz: 5357500, mode: M('USB') });   // 60 m is USB
  assert.deepEqual(S.tuneFields('SSB', 14250000), { rx_hz: 14250000, mode: M('USB') });
  assert.deepEqual(S.tuneFields('FM', 146520000), { rx_hz: 146520000, mode: M('FM') });
  assert.deepEqual(S.tuneFields('AM', 3885000), { rx_hz: 3885000, mode: M('AM') });
  assert.deepEqual(S.tuneFields('FT8', 14075200), { rx_hz: 14074000, mode: M('DIG-U') });   // to the dial
  assert.deepEqual(S.tuneFields('FT4', 7049000), { rx_hz: 7047500, mode: M('DIG-U') });
  assert.deepEqual(S.tuneFields('FT8', 14090000), { rx_hz: 14090000, mode: M('DIG-U') });   // off a dial: as spotted
  assert.deepEqual(S.tuneFields('PSK31', 14070000), { rx_hz: 14070000, mode: M('DIG-U') });
  assert.deepEqual(S.tuneFields('RTTY', 21080000), { rx_hz: 21080000, mode: M('DIG-L') });
  assert.deepEqual(S.tuneFields('WEIRD', 10120000), { rx_hz: 10120000 });   // mode unchanged
});

test('a tap tunes only with control, with the right fields, and never keys', () => {
  const sets = [];
  const spot = S.fromPota(POTA)[2];
  let control = false;
  const ctl = { may: () => control, set: f => sets.push(f) };
  const r1 = S.tune(spot, ctl);
  assert.equal(r1.ok, false);
  assert.match(r1.text, /control/);
  assert.equal(sets.length, 0);
  control = true;
  const r2 = S.tune(spot, ctl);
  assert.ok(r2.ok);
  assert.deepEqual(sets, [{ rx_hz: 14074000, mode: 7 }]);
  assert.ok(!('ptt' in sets[0]) && !('on' in sets[0]));
});

test('the tune link: shown, refused with its reason, tuned only on the press and only with control', () => {
  assert.equal(S.parseLink(''), null);
  assert.equal(S.parseLink('#log'), null);
  const ok = S.parseLink('#tune=14074000&mode=ft8');
  assert.deepEqual([ok.ok, ok.fields], [true, { rx_hz: 14074000, mode: 7 }]);
  assert.match(ok.text, /14\.074 MHz DIG-U/);
  assert.deepEqual(S.parseLink('#tune=7030000&mode=CW-R').fields, { rx_hz: 7030000, mode: 3 });
  assert.deepEqual(S.parseLink('#tune=7030000').fields, { rx_hz: 7030000 });
  for (const [h, re] of [['#tune=14.074', /whole number/], ['#tune=-5', /whole number/], ['#tune=', /whole number/],
    ['#tune=50000', /outside/], ['#tune=5000000000', /outside/], ['#tune=14074000&mode=<script>', /not a mode/],
    ['#tune=14074000&mode=BOGUS', /not one/], ['#tune=%E0%A4%A', /not readable/]]) {
    const r = S.parseLink(h);
    assert.equal(r.ok, false, h);
    assert.match(r.text, re, h);
  }
  const sets = [];
  assert.equal(S.tuneLink(ok, { may: () => false, set: f => sets.push(f) }).ok, false);
  assert.equal(S.tuneLink(S.parseLink('#tune=x'), { may: () => true, set: f => sets.push(f) }).ok, false);
  assert.equal(sets.length, 0);
  assert.ok(S.tuneLink(ok, { may: () => true, set: f => sets.push(f) }).ok);
  assert.deepEqual(sets, [{ rx_hz: 14074000, mode: 7 }]);
});

test('the demo radio takes a tap\'s fields through setState, refuses them listen-only, and never keys', async () => {
  const clock = { t: 1000 };
  const radio = new DemoRadio();
  const s = new Session(new DemoTransport({ radio, now: () => clock.t, auto: false }), { name: 'node test', now: () => clock.t });
  const ptt = [];
  s.on('ptt', f => ptt.push(f));
  await s.open();
  const pending = [];
  const ctl = () => ({ may: () => s.access === O.Access.CONTROL, set: f => pending.push(s.setState(f)) });
  assert.equal(S.tune({ hz: 7185500, mode: 'SSB' }, ctl()).ok, false);
  assert.equal(pending.length, 0);
  await assert.rejects(s.setState({ rx_hz: 7185500 }), e => e.code === O.Err.LISTEN_ONLY);
  s.askControl();
  for (let i = 0; i < 20 && s.access !== O.Access.CONTROL; i++) {
    clock.t += 50; radio.tick(clock.t); await new Promise(r => setImmediate(r));
    if (radio.access === O.Access.WAITING) radio.operatorAccept();
  }
  assert.equal(s.access, O.Access.CONTROL);
  assert.ok(S.tune({ hz: 7185500, mode: 'SSB' }, ctl()).ok);
  const st = await pending[0];
  assert.deepEqual([st.rx_hz, st.mode], [7185500, O.MODES.indexOf('LSB')]);
  assert.equal(ptt.filter(p => p.on).length, 0);
  s.close();
});

test('the page may connect to CelesTrak and the two spot feeds only', () => {
  const html = require('node:fs').readFileSync(require('node:path').join(__dirname, '..', 'index.html'), 'utf8');
  const csp = html.match(/Content-Security-Policy" content="([^"]*)"/)[1];
  assert.match(csp, /(^|; )connect-src https:\/\/celestrak\.org https:\/\/api\.pota\.app https:\/\/spots\.wwff\.co https:\/\/api\.github\.com https:\/\/release-assets\.githubusercontent\.com https:\/\/objects\.githubusercontent\.com;/);
  assert.deepEqual(Object.values(S.FEEDS).map(u => new URL(u).origin), ['https://api.pota.app', 'https://spots.wwff.co']);
});

test('the FT8 page band list and the spots dials are one list (WSJT-X defaults)', () => {
  const F = require('../ft8.js');
  const ft8 = F.DIALS.filter(d => d[1]).map(d => d[1]), ft4 = F.DIALS.filter(d => d[2]).map(d => d[2]);
  // every dial the spots page tunes to is a band-menu entry, and the other way round
  for (const d of ft8) assert.equal(S.tuneFields('FT8', d * 1000 + 500).rx_hz, d * 1000);
  for (const d of ft4) assert.equal(S.tuneFields('FT4', d * 1000 + 500).rx_hz, Math.round(d * 1000));
  assert.equal(ft8.length, 12); assert.equal(ft4.length, 10);
  // the checked values: FT4 80 m 3575 and 2 m 144170 (WSJT-X models/FrequencyList.cpp, commit 2e3c37d7)
  assert.deepEqual(ft4, [3575, 7047.5, 10140, 14080, 18104, 21140, 24919, 28180, 50318, 144170]);
  assert.deepEqual(ft8, [1840, 3573, 5357, 7074, 10136, 14074, 18100, 21074, 24915, 28074, 50313, 144174]);
});
