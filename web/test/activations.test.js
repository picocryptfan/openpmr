'use strict';
// Activations (log.js): the operator's own references and the other station's, written as ADIF and read back, POTA's
// files split per park and UTC day with their counts, and records stored before these fields read as before.
// Made-up calls and references only. No network.
const test = require('node:test');
const assert = require('node:assert/strict');
const L = require('../log.js');

const T0 = Date.UTC(2026, 5, 1, 14, 0, 0);
const base = (i, extra) => L.makeRecord(Object.assign({ call: 'X1AA' + String.fromCharCode(65 + i), on: T0 + i * 60000, freq_hz: 14285000,
  mode: 'SSB', station_call: 'X9ZZ' }, extra));

test('references: sorted into programmes, mine and theirs, one WWFF and one SOTA at most', () => {
  assert.deepEqual(L.refsOf('xx-9001, XX-9002 XXFF-0001 XX/AB-001 nonsense'),
    { POTA: ['XX-9001', 'XX-9002'], WWFF: ['XXFF-0001'], SOTA: ['XX/AB-001'], bad: ['NONSENSE'] });
  const mine = L.refFields('XX-9001 XX-9002 XXFF-0001', true).fields;
  assert.deepEqual(mine, { my_pota_ref: 'XX-9001,XX-9002', my_wwff_ref: 'XXFF-0001', my_sota_ref: '', my_sig: 'POTA', my_sig_info: 'XX-9001' });
  assert.deepEqual(L.refFields('XXFF-0002', false).fields, { pota_ref: '', wwff_ref: 'XXFF-0002', sota_ref: '', sig: 'WWFF', sig_info: 'XXFF-0002' });
  assert.match(L.refFields('XXFF-0001 XXFF-0002', true).why, /One WWFF/);
  assert.match(L.refFields('XX-12', true).why, /not a POTA/);
  assert.deepEqual(L.refFields('', true).fields.my_sig, '');
  assert.equal(L.refText(L.makeRecord(mine), true), 'XX-9001 XX-9002 XXFF-0001');
});

test('ADIF: the activation fields written and read back', () => {
  const r = base(0, Object.assign({}, L.refFields('XX-9001 XX-9002', true).fields, L.refFields('XX-9100@XX-AB', false).fields));
  const text = L.exportAdif([r], T0);
  for (const f of ['<MY_SIG:4>POTA', '<MY_SIG_INFO:7>XX-9001', '<MY_POTA_REF:15>XX-9001,XX-9002', '<SIG:4>POTA',
    '<SIG_INFO:13>XX-9100@XX-AB', '<POTA_REF:13>XX-9100@XX-AB']) assert.ok(text.includes(f), f);
  assert.ok(!/WWFF|SOTA/.test(text), 'empty fields are not written');
  const back = L.importPlan(text, []).add[0];
  for (const k of L.REF_KEYS) assert.equal(back[k], r[k], k);
  assert.deepEqual(back.extra, {});
  assert.equal(L.exportAdif([back], T0), text);
});

test('old records: no activation fields, read and written as before; a field kept in extra is written once', () => {
  const old = { id: 'a1', call: 'X1OLD', on: T0, off: T0, freq_hz: 7074000, band: '40m', mode: 'FT8', submode: '', rst_sent: '-10',
    rst_rcvd: '-12', grid: 'AA00', name: '', comment: '', station_call: 'X9ZZ', my_grid: 'AA11', extra: { MY_SIG: 'IOTA', MY_SIG_INFO: 'XX-001' } };
  const text = L.exportAdif([old], T0);
  assert.ok(!text.includes('undefined'));
  assert.equal(text.match(/<MY_SIG:/g).length, 1);
  assert.ok(text.includes('<MY_SIG:4>IOTA') && text.includes('<MY_SIG_INFO:6>XX-001'));
  assert.equal(L.refText(old, true), '');
  const back = L.importPlan(text, []).add[0];
  assert.equal(back.my_sig, 'IOTA');
  assert.equal(L.refText(back, true), 'XX-001');
});

test('POTA files: one per park and UTC day, named call@park-date, counts and the under-10 warning', () => {
  const two = L.refFields('XX-9001 XX-9002@XX-AB', true).fields;
  const list = [];
  for (let i = 0; i < 12; i++) list.push(base(i, two));
  list.push(base(0, Object.assign({}, two, { on: T0 + 86400000 })));                 // the next UTC day, one QSO
  list.push(base(1, { station_call: 'X9ZZ/P' }));                                      // no park: left out
  const files = L.potaFiles(list, null, T0);
  assert.deepEqual(files.map(f => [f.name, f.count, f.short]), [
    ['X9ZZ@XX-9001-20260602.adi', 1, true], ['X9ZZ@XX-9002-20260602-XX-AB.adi', 1, true],
    ['X9ZZ@XX-9001-20260601.adi', 12, false], ['X9ZZ@XX-9002-20260601-XX-AB.adi', 12, false]]);
  const f = files[3];
  assert.equal(f.text.match(/<EOR>/g).length, 12);
  assert.equal(f.text.match(/<MY_SIG_INFO:7>XX-9002 /g).length, 12);
  assert.equal(f.text.match(/<MY_POTA_REF:13>XX-9002@XX-AB /g).length, 12);
  assert.ok(!f.text.includes('XX-9001'), 'the other park is not in this file');
  assert.deepEqual(L.potaFiles(list, ['XX-9001'], T0).map(x => x.park), ['XX-9001', 'XX-9001']);
  assert.equal(L.potaFiles([base(0, Object.assign({}, two, { station_call: 'X9ZZ/P' }))], ['XX-9001'], T0)[0].name, 'X9ZZ_P@XX-9001-20260601.adi');
  assert.equal(list[0].my_sig_info, 'XX-9001', 'the log itself is unchanged');
});

test('page: the activation inputs and the spot list\'s Log button are wired', () => {
  const fs = require('node:fs'), path = require('node:path');
  const html = fs.readFileSync(path.join(__dirname, '..', 'index.html'), 'utf8');
  for (const id of ['log-act', 'log-act-set', 'log-pota', 'log-myref', 'log-ref']) assert.ok(html.includes('id="' + id + '"'), id);
  const ui = fs.readFileSync(path.join(__dirname, '..', 'spots-ui.js'), 'utf8');
  assert.ok(ui.includes('window.pmrLog.fromSpot(s)'));
});
