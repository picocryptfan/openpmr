'use strict';
const test = require('node:test');
const assert = require('node:assert/strict');
const N = require('../nbems.js');

const WHEN = new Date(Date.UTC(2026, 11, 3, 15, 17, 0));
const ics = () => N.buildForm('ics213', { inc: 'Spring flood drill', to: 'Pat Example', fm: 'Sam Sample', subj: 'Shelter supplies',
  msg: 'Shelter at the hall is open.\nWe need 30 cots and 60 blankets by 1800.' }, { call: 've1xyz', when: WHEN });

test('nbems: the checksum, worked by hand and against the catalogued check value', () => {
  // CRC-16, reflected polynomial 0xA001, start 0xFFFF, over "A" (0x41):
  //   0xFFFF ^ 0x41 = 0xFFBE; eight shifts right, XOR 0xA001 when the bit shifted out is 1:
  //   0xFFBE -> 0x7FDF; 0x7FDF -> 0x3FEF ^ 0xA001 = 0x9FEE; 0x9FEE -> 0x4FF7; 0x4FF7 -> 0x27FB ^ 0xA001 = 0x87FA;
  //   0x87FA -> 0x43FD; 0x43FD -> 0x21FE ^ 0xA001 = 0x81FF; 0x81FF -> 0x40FF ^ 0xA001 = 0xE0FE; 0xE0FE -> 0x707F
  assert.equal(N.crc16('A'), '707F');
  assert.equal(N.crc16('123456789'), '4B37', 'CRC-16/MODBUS check value');
  assert.equal(N.crc16(''), 'FFFF');
});

test('nbems: a form wraps and unwraps to the same fields', () => {
  const t = ics();
  assert.match(t, /^<flmsg>[\d.]+\n:hdr_fm:22 \nVE1XYZ 20261203151700\n/);
  assert.match(t, /\n<ics213>\n:inc:18 Spring flood drill\n/);
  assert.doesNotMatch(t, /:p1:/, 'empty fields are left out');
  const w = N.wrap('drill.213', t);
  assert.ok(w.startsWith('[WRAP:beg][WRAP:lf][WRAP:fn drill.213]<flmsg>'));
  assert.match(w, /\[WRAP:chksum [0-9A-F]{4}\]\[WRAP:end\]$/);
  assert.equal(w.slice(-15, -11), N.crc16(w.slice(0, w.indexOf('[WRAP:chksum '))));
  const r = N.unwrap(w);
  assert.equal(r.state, 'good');
  assert.equal(r.name, 'drill.213');
  assert.equal(r.text, t);
  const f = N.parseForm(r.text);
  assert.equal(f.form, 'ics213');
  assert.equal(f.from, 'VE1XYZ 20261203151700');
  assert.deepEqual(f.fields.find(x => x[0] === 'msg'), ['msg', 'Message', 'Shelter at the hall is open.\nWe need 30 cots and 60 blankets by 1800.']);
  const rg = N.parseForm(N.buildForm('radiogram', { nbr: '7', msg: 'ARRIVED SAFELY X LOVE' }, { call: 'VE1XYZ', when: WHEN }));
  assert.deepEqual(rg.fields.find(x => x[0] === 'ck'), ['ck', 'Check', '4'], 'the check counts the words');
  assert.equal(N.parseForm(N.buildForm('plaintext', { mg: 'Test é' }, { when: WHEN })).fields[0][2], 'Test ?', 'ASCII only');
});

test('nbems: a block split across text pushes, with noise before and after', () => {
  const w = N.wrap('drill.213', ics()), s = new N.Scanner(), noisy = 'e5t CQ CQ de VE1ABC [WRAP' + w + 'tnx 73 [WRAP:end]';
  const got = [];
  for (let i = 0; i < noisy.length; i += 7) got.push(...s.push(3, noisy.slice(i, i + 7), 0));
  assert.equal(got.length, 1);
  assert.equal(got[0].state, 'good');
  assert.equal(got[0].source, 3);
  assert.equal(got[0].form.fields[0][2], 'Spring flood drill');
  assert.equal(s.partial(3), '');
  // CR LF as a decoder may give it still checks; a line end flag counts as LF
  const crlf = w.replace(/\n/g, '\r\n'), cut = crlf.indexOf('\r\n');
  const s2 = new N.Scanner();
  assert.equal(s2.push(2, crlf.slice(0, cut), 1).length, 0);
  const r2 = s2.push(2, crlf.slice(cut + 2), 0);
  assert.equal(r2.length, 1);
  assert.equal(r2[0].state, 'good');
});

test('nbems: a bad checksum and a cut-short block show as such', () => {
  const w = N.wrap('drill.213', ics());
  const bad = N.unwrap(w.replace('cots', 'cats'));
  assert.equal(bad.state, 'bad');
  assert.notEqual(bad.sum, bad.want);
  const s = new N.Scanner();
  assert.deepEqual(s.push(3, w.slice(0, 200), 0), []);
  assert.ok(s.partial(3).startsWith('[WRAP:beg]'), 'coming in');
  const r = s.push(3, 'qrm ' + w, 0);
  assert.deepEqual(r.map(x => x.state), ['short', 'good'], 'a new start cuts the first short');
  assert.equal(r[0].form.form, 'ics213');
  assert.deepEqual(s.push(3, w.slice(0, 120), 0), []);
  assert.deepEqual(s.flush(3).map(x => x.state), ['short'], 'the stream ended');
  assert.equal(N.unwrap(w.replace(/\[WRAP:chksum [0-9A-F]{4}\]/, '')).state, 'short', 'no checksum');
  const big = new N.Scanner(100);
  assert.deepEqual(big.push(3, w.slice(0, 150), 0).map(x => x.state), ['short'], 'no end mark past what a stream holds');
});

test('nbems: which modes carry a form, and its time on the air', () => {
  assert.match(N.carries(2), /RTTY can't/);
  assert.equal(N.carries(3), '');
  assert.match(N.carries(0), /PSK/);
  assert.equal(N.airtime(' ', 'psk31'), 3 / 31.25, 'space: varicode 1, then the 00 gap');
  assert.equal(N.airtime('e', 'psk63'), 4 / 62.5);
  assert.equal(N.airtime('\n', 'psk31'), (5 + 2 + 5 + 2) / 31.25, 'LF goes as CR LF');
  assert.equal(N.airtime('abcd', 'olivia-8-250'), 2 * 64 / 31.25, 'three characters a block');
  assert.equal(N.airtime('x', 'rtty'), null);
});

test('nbems: nothing goes to the radio before Send, then pieces fit its room', async () => {
  const sent = [];
  let room = 50;
  const session = { request: async (t, f) => { sent.push(f); room -= f.text.length; return { target: f.target, queued: 126 - room, room }; } };
  const feed = new N.Feeder((target, text, flags) => session.request(0x51, { target, flags, text }));
  assert.equal(feed.state({ target: 3, queued: 0, room: 126 }), false, 'a state before Send is not this send\'s');
  assert.equal(sent.length, 0);
  const w = N.wrap('drill.213', ics());
  assert.equal(await feed.start(3, w, room), true);
  assert.equal(sent.length, 1);
  assert.deepEqual([sent[0].target, sent[0].flags, sent[0].text.length], [3, 1, 50]);
  assert.equal(feed.active, true, 'waits for room');
  room = 126;
  let t = Date.now(); feed.now = () => (t += 5000);   // time to key them: empty with room, or empty too soon, is a stop (stop-empties.test.js)
  await feed.state({ target: 3, queued: 1, room });
  room = 126;
  while (feed.active) { room = 125; await feed.state({ target: 3, queued: 1, room }); }
  assert.equal(feed.error, null);
  assert.equal(sent.map(f => f.text).join(''), w);
  assert.ok(sent.every(f => f.text.length <= 126));
  // the radio ending the send with text left, and the operator's stop
  sent.length = 0; room = 20;
  await feed.start(3, w, room);
  await feed.state({ target: 3, queued: 0, room: 0 });
  assert.equal(feed.error, 'ended');
  assert.equal(sent.length, 1);
  room = 20;
  await feed.start(3, w, room);
  assert.equal(feed.stop(), true);
  await feed.state({ target: 3, queued: 0, room: 126 });
  assert.equal(sent.length, 2, 'nothing after a stop');
  const fail = new N.Feeder(async () => { throw { code: 7 }; });
  assert.equal(await fail.start(3, w, 126), false);
  assert.equal(fail.error, 7);
});
