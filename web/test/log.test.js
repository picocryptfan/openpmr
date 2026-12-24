'use strict';
const test = require('node:test');
const assert = require('node:assert/strict');
const O = require('../oproto.js');
const F = require('../ft8.js');
const L = require('../log.js');
const { Session } = require('../link.js');
const { DemoRadio, DemoTransport } = require('../demo.js');

const t0 = Date.UTC(2026, 10, 30, 14, 24, 5);
const qso = (o) => L.makeRecord(Object.assign({ call: 'X1ABC', on: t0, off: t0 + 90000, freq_hz: 14074000, mode: 'FT8',
  rst_sent: '-07', rst_rcvd: '-12', grid: 'FN74', name: 'Jo Ann', comment: 'a <tag> in text', station_call: 'X7DEMO', my_grid: 'FN20' }, o));

test('a record: band from frequency, the band table edges from 160 m to 70 cm', () => {
  const edges = [[1800000, '160m'], [2000000, '160m'], [1799999, ''], [3500000, '80m'], [4000000, '80m'], [5060000, '60m'],
    [5450000, '60m'], [7000000, '40m'], [7300000, '40m'], [7300001, ''], [10100000, '30m'], [10150000, '30m'], [14000000, '20m'],
    [14350000, '20m'], [18068000, '17m'], [18168000, '17m'], [21000000, '15m'], [21450000, '15m'], [24890000, '12m'],
    [24990000, '12m'], [28000000, '10m'], [29700000, '10m'], [50000000, '6m'], [54000000, '6m'], [144000000, '2m'],
    [148000000, '2m'], [148000001, ''], [222000000, '1.25m'], [420000000, '70cm'], [450000000, '70cm'], [450000001, '']];
  for (const [hz, band] of edges) assert.equal(L.bandOf(hz), band, hz + ' Hz');
  const r = qso();
  assert.equal(r.band, '20m');
  assert.equal(L.check(r), '');
  assert.match(L.check(qso({ call: 'hello' })), /not a callsign/);
  assert.match(L.check(qso({ grid: 'ZZ99' })), /not a grid/);
  assert.deepEqual(L.modeOf('ft4'), { mode: 'MFSK', submode: 'FT4' });
  assert.deepEqual(L.modeOf('usb'), { mode: 'SSB', submode: 'USB' });
  assert.deepEqual(L.modeOf('CW'), { mode: 'CW', submode: '' });
  assert.equal(L.radioMode('CW-R'), 'CW');
  assert.equal(L.radioMode('DIG-U'), '');
});

test('ADIF round trip: every field, unknown fields kept, times to the second', () => {
  const a = qso({ extra: { MY_RIG: 'PMR-171' } }), b = qso({ call: 'X2DEF', on: t0 + 3600000, off: 0, freq_hz: 7074000, mode: 'MFSK', submode: 'FT4', name: 'Zoë' });
  const text = L.exportAdif([b, a], t0);
  assert.match(text, /^ADIF export[^<]*<ADIF_VER:5>3\.1\.4 /);
  assert.match(text, /<EOH>\r\n<CALL:5>X1ABC <QSO_DATE:8>20261130 <TIME_ON:6>142405 /, 'oldest first');
  assert.match(text, /<FREQ:6>14.074 /);
  assert.match(text, /<COMMENT:15>a <tag> in text /);
  assert.match(text, /<MY_RIG:7>PMR-171 <EOR>/);
  const plan = L.importPlan(text, []);
  assert.deepEqual(plan.refused, []);
  assert.equal(plan.add.length, 2);
  const strip = r => Object.assign({}, r, { id: '' });
  assert.deepEqual(strip(plan.add[0]), strip(a));
  assert.deepEqual(strip(plan.add[1]), strip(b));
  const again = L.importPlan(text, plan.add);
  assert.deepEqual([again.add.length, again.dup.length], [0, 2], 'the same file twice: all duplicates');
});

test("ADIF import in another program's style: lower case, extra fields, CRLF, no header, no seconds", () => {
  const text = '<call:4>x3zz <qso_date:8>20261129\r\n<time_on:4>2359 <time_off:4>0001 <band:3>40M <mode:3>SSB <submode:3>LSB'
    + ' <rst_sent:2>59 <rst_rcvd:2>57 <app_n1mm_exchange1:3>ABC <freq:8>7.150000 <eor>\r\n'
    + '<CALL:5>X4QQQ <QSO_DATE:8>20261130 <TIME_ON:6>010203 <FREQ:9>145.50000 <MODE:2>FM <EOR>\r\n';
  const plan = L.importPlan(text, []);
  assert.deepEqual(plan.refused, []);
  const [a, b] = plan.add;
  assert.equal(a.call, 'X3ZZ');
  assert.equal(a.on, Date.UTC(2026, 10, 29, 23, 59));
  assert.equal(a.off, Date.UTC(2026, 10, 30, 0, 1), 'past midnight with no date off');
  assert.deepEqual([a.band, a.freq_hz, a.mode, a.submode, a.rst_sent, a.rst_rcvd], ['40m', 7150000, 'SSB', 'LSB', '59', '57']);
  assert.deepEqual(a.extra, { APP_N1MM_EXCHANGE1: 'ABC' });
  assert.deepEqual([b.band, b.mode, b.off], ['2m', 'FM', b.on]);
});

test('ADIF import: a bad length refuses its record with the line named, and the rest still come in', () => {
  const text = 'header\n<EOH>\n<CALL:5>X1ABC <QSO_DATE:8>20261130 <TIME_ON:4>1200 <MODE:2>CW <BAND:3>20m <EOR>\n'
    + '<CALL:9>X2DEF <QSO_DATE:8>20261130 <TIME_ON:4>1201 <MODE:2>CW <BAND:3>20m <EOR>\n'
    + '<CALL:3>X3GHI <QSO_DATE:8>20261130 <TIME_ON:4>1202 <MODE:2>CW <BAND:3>20m <EOR>\n'
    + '<CALL:5>X4JKL <QSO_DATE:8>20261130 <MODE:2>CW <BAND:3>20m <EOR>\n'
    + '<CALL:5>X5MNO <QSO_DATE:8>20261130 <TIME_ON:4>1203 <MODE:2>CW <BAND:3>20m <EOR>\n'
    + '<CALL:99>X6PQR <EOR>';
  const plan = L.importPlan(text, []);
  assert.deepEqual(plan.add.map(r => r.call), ['X1ABC', 'X5MNO']);
  assert.deepEqual(plan.refused, ['Line 4: CALL says 9 characters, which runs into the next field.',
    'Line 5: CALL says 3 characters, but more follow.', 'Line 6: The time on is missing.',
    'Line 8: CALL says 99 characters, past the end of the file.']);
  assert.deepEqual(L.importPlan('<CALL:5>X1ABC <QSO_DATE:8>20261130', []).refused, ['Line 1: the last record has no <EOR>.']);
});

test('duplicates: same call, band and mode within 2 minutes', () => {
  const a = qso();
  assert.equal(L.dupOf([a], qso({ call: 'x1abc', on: t0 + 120000 })), a);
  assert.equal(L.dupOf([a], qso({ on: t0 + 120001 })), null);
  assert.equal(L.dupOf([a], qso({ freq_hz: 7074000 })), null, 'another band');
  assert.equal(L.dupOf([a], qso({ mode: 'MFSK', submode: 'FT4' })), null, 'another mode');
  assert.equal(L.dupOf([a], a), null, 'not its own duplicate');
});

test('FT8: a scripted answer logs once, with both reports, the grid and dial plus offset; FT4 as MFSK', () => {
  const k = new L.Ft8Tracker(), ctx = { dial_hz: 14074000, mode: 1 };
  const tx = (step, text, run) => k.sent({ run: run === undefined ? 3 : run, step, stop: 0, hz: 1200, text }, ctx, t0 + step * 15000);
  k.heard('CQ X2TEST EM12', t0);
  assert.equal(tx(2, 'X2TEST X1DEMO FN74'), null);
  k.heard('X1DEMO X2TEST -09', t0 + 30000);
  assert.equal(tx(4, 'X2TEST X1DEMO R-12'), null);
  k.heard('X1DEMO X2TEST RR73', t0 + 60000);
  const r = tx(6, 'X2TEST X1DEMO 73');
  assert.deepEqual([r.call, r.grid, r.rst_sent, r.rst_rcvd, r.freq_hz, r.band, r.mode, r.submode, r.station_call, r.my_grid],
    ['X2TEST', 'EM12', '-12', '-09', 14075200, '20m', 'FT8', '', 'X1DEMO', 'FN74']);
  assert.equal(r.on, t0 + 30000, 'time on: the first call');
  assert.equal(tx(6, 'X2TEST X1DEMO 73'), null, '73 again');
  assert.equal(k.sent({ run: 0, step: 7, stop: 8, hz: 1200, text: 'X2TEST X1DEMO 73' }, ctx, t0 + 120000), null, 'done after');
  ctx.mode = 2;
  assert.equal(tx(1, 'CQ X1DEMO FN74'), null);
  k.heard('X1DEMO X3NEW -03', t0);
  assert.equal(tx(3, 'X3NEW X1DEMO +02'), null);
  const f4 = tx(5, 'X3NEW X1DEMO RR73');
  assert.deepEqual([f4.call, f4.mode, f4.submode, f4.rst_sent, f4.rst_rcvd], ['X3NEW', 'MFSK', 'FT4', '+02', '-03']);
  assert.equal(tx(2, 'X2TEST X1DEMO FN74'), null, 'a new contact with an earlier call starts again');
  assert.equal(k.sent({ run: 0, step: 7, stop: 8, hz: 1200, text: 'X2TEST X1DEMO FN74' }, ctx, t0).call, 'X2TEST', 'done logs it');
});

test("FT8: the demo radio's CQ run reaches done and logs one QSO", async () => {
  const clock = { t: 1000 }, flush = () => new Promise(r => setImmediate(r));
  const radio = new DemoRadio();
  const s = new Session(new DemoTransport({ radio, now: () => clock.t, auto: false }), { name: 'node test', now: () => clock.t });
  await s.open();
  s.askControl(); await flush(); radio.operatorAccept(); await flush();
  await F.setStation(s, 'X1DEMO', 'FN74'); await F.setMode(s, 1);
  const k = new L.Ft8Tracker(), log = [];
  s.on('ft8list', f => f.lines.forEach(l => k.heard(l.text, clock.t)));
  s.on('ft8tx', f => { const r = k.sent(f, { dial_hz: radio.state.rx_hz, mode: 1 }, clock.t); if (r) log.push(r); });
  await F.send(s, O.Ft8Send.CQ, 0, 1500);
  for (let i = 0; i < 15000 * 7 / 10; i++) { clock.t += 10; radio.tick(clock.t); if (i % 100 === 0) await flush(); }
  await flush();
  assert.equal(log.length, 1);
  assert.deepEqual([log[0].call, log[0].rst_sent, log[0].mode, log[0].station_call, log[0].my_grid], ['X7DEMO', '-07', 'FT8', 'X1DEMO', 'FN74']);
  assert.equal(log[0].freq_hz, radio.state.rx_hz + 1500);
});

test('the store falls back to memory with a warning when IndexedDB is missing or refuses', async () => {
  const st = await L.openStore(undefined);
  assert.match(st.warning, /memory only/);
  const r = qso();
  await st.put(r); assert.deepEqual(await st.all(), [r]);
  await st.del(r.id); assert.deepEqual(await st.all(), []);
  const refused = await L.openStore({ open() { throw new Error('denied'); } });
  assert.match(refused.warning, /denied/);
});

// The page's wiring (log-ui.js) against the demo radio: a CQ run and an answer, each logged once.
test('FT8 runs against the demo radio are logged once each, as log-ui.js wires them', async () => {
  const O = require('../oproto.js'), F = require('../ft8.js'), { Session } = require('../link.js'), { DemoRadio, DemoTransport } = require('../demo.js');
  const flush = () => new Promise(r => setImmediate(r));
  const clock = { t: Date.UTC(2026, 10, 30, 12, 0, 1) };
  const radio = new DemoRadio();
  const s = new Session(new DemoTransport({ radio, now: () => clock.t, auto: false }), { name: 'node test', now: () => clock.t });
  const run = async ms => { for (let i = 0; i < ms / 10; i++) { clock.t += 10; radio.tick(clock.t); } await flush(); };
  await s.open();
  await s.getState(); // as app.js does at connect: the session keeps it, and log-ui.js reads the dial from it
  assert.ok(s.state && s.state.rx_hz > 0);
  s.askControl(); await flush(); radio.operatorAccept(); await flush();
  const k = new L.Ft8Tracker(), logged = [];
  let mode = 1;
  s.on('ft8state', st => { if (st.mode) mode = st.mode; })
    .on('ft8list', l => { for (const x of l.lines || []) k.heard(x.text, clock.t); })
    .on('ft8tx', t => { const r = k.sent(t, { dial_hz: s.state ? s.state.rx_hz : 0, mode }, clock.t); if (r) logged.push(r); });
  await F.setStation(s, 'X1DEMO', 'FN74'); await F.setMode(s, 1); await F.setClock(s, clock.t);
  await F.send(s, O.Ft8Send.CQ, 0, 1500);
  await run(180000);
  assert.equal(logged.length, 1, 'CQ run: one QSO');
  const dial = s.state.rx_hz;
  assert.deepEqual([logged[0].call, logged[0].mode, logged[0].submode, logged[0].rst_sent, logged[0].station_call, logged[0].my_grid, logged[0].freq_hz],
    ['X7DEMO', 'FT8', '', '-07', 'X1DEMO', 'FN74', dial + 1500]);
  assert.equal(L.check(logged[0]), '');
  await F.send(s, O.Ft8Send.ANSWER, 1, 1200, 'CQ X2TEST JO22'); // the demo's X2TEST calls from JO22
  await run(180000);
  assert.equal(logged.length, 2, 'answer: one more QSO, not one per 73');
  assert.deepEqual([logged[1].call, logged[1].grid, logged[1].rst_sent, logged[1].freq_hz], ['X2TEST', 'JO22', '-12', dial + 1200]);
  await s.close();
});

// --- a large file: the time grows with its size, not with the square of it, and past ADIF_MAX it is refused ---
// The text a parse reads by slices and searches is counted, not the clock: the count is the same on every machine.
function charsRead(run) {
  const S = String.prototype, was = { slice: S.slice, indexOf: S.indexOf, split: S.split };
  let n = 0;
  S.split = function (...a) { n += this.length; return was.split.apply(this, a); };
  S.indexOf = function (x, from) { const at = was.indexOf.call(this, x, from); n += (at < 0 ? this.length : at) - Math.max(0, from || 0); return at; };
  try { run(); } finally { Object.assign(S, was); }
  return n;
}
const many = (n, rec) => 'x<EOH>\n' + Array.from({ length: n }, (_, i) => rec(i)).join('');
const good = i => '<CALL:5>X' + (1 + i % 9) + 'ABC <QSO_DATE:8>20261130 <TIME_ON:6>' + String(Math.floor(i / 3600) % 24).padStart(2, '0') + String(Math.floor(i / 60) % 60).padStart(2, '0')
  + String(i % 60).padStart(2, '0') + ' <BAND:3>20M <MODE:2>CW <EOR>\n';

test('a large ADIF file is read once, whatever is in it', () => {
  for (const [name, rec] of [['good records', good], ['a length past the next record', () => '<CALL:900>X1ABC <EOR>\n'], ['a length to the last line', () => '<A:1>x <CALL:3>X1A <EOR>\n']]) {
    const text = many(4000, rec) + ' '.repeat(50000), read = charsRead(() => L.parseAdif(text));
    assert.ok(read < 4 * text.length, name + ': read ' + (read / text.length).toFixed(1) + ' times its size');
  }
  const p = L.parseAdif('\n\n' + many(3, () => '<CALL:5>X1ABC\n<FREQ>7\n<EOR>\n'));
  assert.deepEqual(p.refused.map(r => r.why), [4, 7, 10].map((n, i) => 'Line ' + (n + 1) + ': FREQ has no length.'), 'the lines are still right');
});

test('a file with no line ends, or with one far on, is read once too: 80,000 QSOs on one line', () => {
  const one = i => good(i).replace('\n', ' '), bad = () => '<CALL:5>X1ABC <FREQ>7 <EOR> ';
  for (const [name, text] of [['good records', many(4000, one).replace('\n', ' ')], ['bad ones', many(4000, bad).replace('\n', ' ')], ['one line end, last', many(4000, one).replace('\n', ' ') + '\n']]) {
    const read = charsRead(() => L.parseAdif(text));
    assert.ok(read < 4 * text.length, name + ': read ' + (read / text.length).toFixed(1) + ' times its size');
  }
  // the clock too, against the same records with line ends, so a busy or a slow machine tells the same
  const cpu = text => {
    const from = process.cpuUsage(), plan = L.importPlan(text, []);
    assert.deepEqual([plan.add.length + plan.dup.length, plan.refused.length], [80000, 0]);
    return process.cpuUsage(from).user / 1e6;
  };
  const lines = cpu(many(80000, good)), line = cpu(many(80000, one).replace('\n', ' '));
  assert.ok(line < 3 * lines + 1, 'one line ' + line.toFixed(1) + ' s of CPU, with line ends ' + lines.toFixed(1) + ' s');
  assert.deepEqual(L.parseAdif('x<EOH> ' + bad() + bad() + '\n' + bad()).refused.map(r => r.line), [1, 1, 2]);
});

test('an import looks a duplicate up, and still finds each one', () => {
  let looked = 0;
  const list = Array.from({ length: 3000 }, (_, i) => qso({ call: 'X' + (i % 10) + 'QQ' + String.fromCharCode(65 + i % 26), on: t0 + i * 3600000 }));
  for (const r of list) { const c = r.call; Object.defineProperty(r, 'call', { get() { looked++; return c; }, enumerable: true }); }
  const plan = L.importPlan(L.exportAdif(list, t0), list);
  assert.deepEqual([plan.add.length, plan.dup.length], [0, 3000]);
  assert.ok(looked < 20 * list.length, 'each record looked at ' + (looked / list.length).toFixed(0) + ' times');
  // within 2 minutes either way of a record, across the edge of a step
  for (const [d, dup] of [[-120000, 1], [120000, 1], [-121000, 0], [121000, 0], [0, 1]]) for (const base of [t0, t0 + 60000, t0 + 119000]) {
    const p = L.importPlan(L.exportAdif([qso({ on: base + d })], t0), [qso({ on: base })]);
    assert.equal(p.dup.length, dup, d + ' ms');
  }
});

test('a file past the size this page reads is refused with a message, before it is read', () => {
  assert.equal(L.tooLarge(L.ADIF_MAX), '');
  assert.match(L.tooLarge(L.ADIF_MAX + 1), /MB.*at most.*Nothing was added/);
  const ui = require('node:fs').readFileSync(require('node:path').join(__dirname, '../log-ui.js'), 'utf8');
  assert.ok(ui.indexOf('L.tooLarge(file.size)') > 0 && ui.indexOf('L.tooLarge(file.size)') < ui.indexOf('await file.text()'));
});
