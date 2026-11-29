'use strict';
const test = require('node:test');
const assert = require('node:assert/strict');
const O = require('../oproto.js');
const { Session } = require('../link.js');
const { DemoRadio, DemoTransport } = require('../demo.js');
const M = require('../memories.js');

const flush = () => new Promise(r => setImmediate(r));
async function connected() {
  const clock = { t: 1000 };
  const radio = new DemoRadio();
  const s = new Session(new DemoTransport({ radio, now: () => clock.t, auto: false }), { name: 'node test', now: () => clock.t });
  await s.open();
  return { radio, s };
}
async function control(radio, s) { s.askControl(); await flush(); radio.operatorAccept(); await flush(); assert.equal(s.access, O.Access.CONTROL); }

test('read, edit and write back a memory against the demo radio', async () => {
  const { radio, s } = await connected();
  assert.ok(s.has(O.Cap.MEMORIES));
  const mems = await M.readAll(s);
  assert.equal(mems.length, 100);
  assert.equal(mems.filter(m => m.flags & 1).length, 5);
  assert.deepEqual([mems[1].rx_hz, mems[1].tx_hz, mems[1].tone_dhz, mems[1].name], [147060000, 147660000, 1000, 'Demo rptr']);
  await assert.rejects(M.write(s, { ...mems[1], name: 'Listen only' }), e => e.code === O.Err.LISTEN_ONLY);
  await control(radio, s);
  const back = await M.write(s, { ...mems[1], name: 'Hilltop', tone_dhz: 1230, flags: 3 });
  assert.deepEqual([back.name, back.tone_dhz, back.flags], ['Hilltop', 1230, 3]);
  const again = await s.request(O.T.MEM_GET, { index: 1 }, [O.T.MEM]);
  assert.deepEqual(again, back);
  await assert.rejects(M.write(s, { ...mems[1], name: 'Thirteen char' }), e => e.code === O.Err.BAD_VALUE);
  assert.equal((await s.request(O.T.MEM_GET, { index: 1 }, [O.T.MEM])).name, 'Hilltop');   // refused whole
});

test('import marks the rows that fail, with the reason', async () => {
  const { radio, s } = await connected();
  await control(radio, s);
  const csv = 'Memory,Name,RX MHz,TX MHz,Mode,Tone Hz,Skip\r\n' +
    '10,Good one,146.94,146.34,FM,100.0,\r\n' +
    '11,Bad mode,146.94,,XYZ,,\r\n' +
    '12,"Too, long name",146.94,,FM,,\r\n' +       // 14 characters: the demo radio holds 12
    '13,Odd tone,146.94,,FM,101.0,\r\n' +
    '200,Past the end,146.94,,FM,,\r\n';
  const rows = await M.importRows(s, M.parseCsv(csv));
  assert.equal(rows.length, 5);
  assert.equal(rows[0].error, undefined);
  assert.deepEqual([rows[0].stored.tx_hz, rows[0].stored.tone_dhz], [146340000, 1000]);
  assert.match(rows[1].error, /Unknown mode/);
  assert.match(rows[2].error, /radio refused/);
  assert.match(rows[3].error, /standard CTCSS/);
  assert.match(rows[4].error, /radio refused/);
  assert.deepEqual(rows.map(r => r.line), [2, 3, 4, 5, 6]);
  assert.equal(radio.mems[12].flags, 0);
});

test("CHIRP's generic columns import", () => {
  const csv = 'Location,Name,Frequency,Duplex,Offset,Tone,rToneFreq,cToneFreq,DtcsCode,DtcsPolarity,Mode,TStep,Skip,Comment\n' +
    '1,VE1 rptr,147.060000,+,0.600000,Tone,100.0,88.5,023,NN,FM,5.00,,\n' +
    '2,Split,445.000000,split,440.000000,TSQL,88.5,123.0,023,NN,NFM,12.50,S,\n' +
    '3,DCS one,446.100000,,0.000000,DTCS,88.5,88.5,023,NN,FM,12.50,,\n';
  const rows = M.parseCsv(csv);
  assert.deepEqual(rows[0].mem, { index: 1, flags: 1, rx_hz: 147060000, tx_hz: 147660000, mode: 5, tone_dhz: 1000, name: 'VE1 rptr' });
  assert.deepEqual([rows[1].mem.tx_hz, rows[1].mem.tone_dhz, rows[1].mem.flags], [440000000, 1230, 3]);
  assert.match(rows[2].error, /DTCS is not carried/);
  assert.match(M.parseCsv('a,b\n1,2\n')[0].error, /Not a memory CSV/);
});

test('export and import round trip', async () => {
  const { s } = await connected();
  const mems = await M.readAll(s);
  const csv = M.exportCsv(mems);
  assert.equal(csv.split('\r\n')[0], M.COLUMNS.join(','));
  const rows = M.parseCsv(csv);
  assert.equal(rows.length, 5);
  assert.deepEqual(rows.map(r => r.mem), mems.filter(m => m.flags & 1));
});
