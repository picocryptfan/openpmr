'use strict';
// Whole JS8 messages: the radio keeps part of JS8Call's 262,144 words and shows "?" for the rest; the app reads each
// message's frames (JS8_LIST) with the full list (web/js8-words.js). The frames' 12 characters are JS8Call's own, from
// tools/js8's corpus; the texts beside them are what a radio with the first 10,800 words sends in JS8_MSG.
const test = require('node:test');
const assert = require('node:assert/strict');
const crypto = require('node:crypto');
const O = require('../oproto.js');
const J = require('../js8.js');
const words = J.wordList(require('../js8-words.js'));

const FIRST = 1, LAST = 2, DATA = 4, A64 = '0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz-+';
const line = (text, bits, hz) => ({ snr: -5, dt_cs: 0, hz: hz || 1000, bits, text });
const list = (slot, lines, sub) => ({ slot, sub: sub || 0, flags: O.FT8_LAST, lines });
const msg = (slot, text, over) => Object.assign({ sub: 0, slot, flags: 0, snr: -5, hz: 1000, cmd: O.JS8_NO_CMD, num: 0, from: '', to: '', grid: '', text }, over);
// the frames, one a slot from slot 10 (null: a slot with none), then the radio's message: the app's text, or null
function read(frames, text, over, w) {
  const j = new J.Joiner();
  frames.forEach((f, i) => j.add(list(10 + i, f ? [line(...f)] : [])));
  const m = msg(10, text, over), parts = j.take(m);
  return parts && J.whole(parts, m, w || words);
}
const bitsOf = t => [...t].map(c => A64.indexOf(c).toString(2).padStart(6, '0')).join('');
const airOf = b => b.match(/.{6}/g).map(x => A64[parseInt(x, 2)]).join('');
const DAVE = [['zqCJOSsLGr++', FIRST], ['tU+B+ZU2xnKF', 0], ['rlKzGd++++++', LAST]];
const LONG = 'GOOD EVENING FROM NEWFOUNDLAND';

test('the word list is JS8Call\'s, every word at its number', () => {
  assert.equal(words.n, 262144);
  const h = crypto.createHash('sha256');
  for (let i = 0; i < words.n; i++) h.update(Buffer.from(words.word(i) + '\0', 'latin1'));
  assert.equal(h.digest('hex'), 'c18169da7a7a4fe1d38a1728c25e63d65bd0ed2c677deef6f4aa22e2f24df13a');
  assert.deepEqual([0, 27, 217, 14528, 68573].map(words.word), ['E', '?', 'RR73', 'FN84', 'MONCTON']);
});

test('a frame whose word the radio shows as "?" reads whole', () => {
  assert.equal(read([['zqDkuTmUPLcV', FIRST | LAST]], 'GOOD EVENING FROM ?'), LONG);
  // the fast submodes' data frame: the same codes without the two leading bits
  const b = bitsOf('zqDkuTmUPLcV'), codes = b.slice(2, b.lastIndexOf('0'));
  assert.equal(read([[airOf((codes + '0').padEnd(72, '1')), FIRST | LAST | DATA]], 'GOOD EVENING FROM ?'), LONG);
});

test('a message of several frames: whole, with letters sent one by one, with a grid, and with a frame missing', () => {
  assert.equal(read(DAVE, 'GOOD MORNING DAVE, COPY YOU 579 HERE IN ?'), 'GOOD MORNING DAVE, COPY YOU 579 HERE IN MONCTON');
  assert.equal(read([['iI3YGSI3t4i8', FIRST], ['ZyufOG+EAA3Z', 0], ['tB5LHP8+++++', LAST]], 'CQ CQ CQ DE W5ABC W5ABC GRID ? K'), 'CQ CQ CQ DE W5ABC W5ABC GRID EM12 K');
  assert.equal(read([['tYdFtDU0xWt+', FIRST], ['usxD3Nr-MXfN', 0], ['tyv1t1uWp+++', LAST]], 'SIGNAL REPORT 559 FROM ?, ANTENNA IS A DIPOLE AT 30 FEET'),
    'SIGNAL REPORT 559 FROM FN84, ANTENNA IS A DIPOLE AT 30 FEET');
  assert.equal(read([DAVE[0], null, DAVE[2]], 'GOOD MORNING DAVE, ...N ?', { flags: O.Js8Flag.LOST }), 'GOOD MORNING DAVE, ...N MONCTON', 'the gap stays marked');
  assert.equal(read([null, DAVE[1], DAVE[2]], 'COPY YOU 579 HERE IN ?', { flags: O.Js8Flag.LOST, slot: 11 }), 'COPY YOU 579 HERE IN MONCTON', 'the first one missing');
});

test('two messages at once are kept apart by their audio offset, and over midnight', () => {
  const j = new J.Joiner(), last = 5759;   // Normal: 5760 slots a day
  j.add(list(last, [line(DAVE[0][0], FIRST, 1000), line('zqDkuTmUPLcV', FIRST, 1500)]));
  j.add(list(0, [line('uRywr3SvjLZ7', LAST, 1504), line(DAVE[2][0], LAST, 996)]));
  const a = msg(last, 'GOOD MORNING DAVE, N ?'), b = msg(last, 'GOOD EVENING FROM ?, SNOW IS COMING TONIGHT', { hz: 1500 });
  assert.equal(J.whole(j.take(a), a, words), 'GOOD MORNING DAVE, N MONCTON');
  assert.equal(J.whole(j.take(b), b, words), LONG + ', SNOW IS COMING TONIGHT');
  assert.equal(j.take(b), null, 'taken once');
});

test('two one-frame messages in the same slot at the same offset can\'t be told apart: the radio\'s text stands', () => {
  const j = new J.Joiner(), ONE = 'zqDkuTmUPLcV', OTHER = 'zqDkuTmRrFK9';
  const say = text => { const m = msg(10, text), parts = j.take(m); return parts && J.whole(parts, m, words); };
  assert.equal(read([[OTHER, FIRST | LAST]], 'GOOD EVENING FROM ?'), 'GOOD EVENING FROM MONCTON', 'each reads whole alone');
  j.add(list(10, [line(ONE, FIRST | LAST), line(OTHER, FIRST | LAST)]));
  assert.equal(say('GOOD EVENING FROM ?'), null);
  assert.equal(say('GOOD EVENING FROM ?'), null, 'nor the second, once the first is taken');
  j.add(list(11, [line(ONE, FIRST | LAST)]));
  const m = msg(11, 'GOOD EVENING FROM ?');
  assert.equal(J.whole(j.take(m), m, words), LONG, 'the next one reads whole');
});

test('a text the radio cut at its 159 characters reads past them', () => {
  const n = 9, frames = Array.from({ length: n }, (_, i) => ['zqDkuTmUPLcV', i === 0 ? FIRST : i === n - 1 ? LAST : 0]);
  const cut = 'GOOD EVENING FROM ?'.repeat(n).slice(0, O.JS8_TEXT_MAX);
  assert.equal(read(frames, cut), LONG.repeat(n));
  assert.equal(read(frames, cut.slice(0, 150)), null, 'shorter than the cut: not the same message');
  // a frame list the app lost past the cut: the radio had that frame, so its text stands; one the radio lost too stays marked
  const far = Array.from({ length: 12 }, (_, i) => (i === 10 ? null : ['zqDkuTmUPLcV', i === 0 ? FIRST : i === 11 ? LAST : 0]));
  assert.equal(read(far, cut), null, 'lost by the app only');
  assert.equal(read(far, cut, { flags: O.Js8Flag.LOST }), LONG.repeat(10) + '...' + LONG, 'lost by the radio too');
});

// frames of word codes for these words (js8_jsc_encode), the fast submodes' data frames, one word a frame
const at = w => { for (let i = 0; i < words.n; i++) if (words.word(i) === w) return i; throw new Error('no word ' + w); };
function dataFrame(w, sep, bits) {
  let r = at(w), k = 0, m = 7;
  while (r >= m) { r -= m; m *= 9; k++; }
  let j = Math.floor(r / 7), b = '';
  for (let i = 0; i < k; i++) { b = (7 + j % 9).toString(2).padStart(4, '0') + b; j = Math.floor(j / 9); }
  b += (r % 7).toString(2).padStart(4, '0') + (sep ? '1' : '0');
  return [airOf((b + '0').padEnd(72, '1')), bits | DATA];
}

test('a text with accents: the radio sends UTF-8, an older one a byte that reads as U+FFFD', () => {
  const f = [dataFrame('O', false, FIRST), dataFrame('L', false, 0), dataFrame('\xc9', true, 0), dataFrame('MONCTON', false, LAST)];
  assert.equal(read(f, 'OL\xc9 ?'), 'OL\xc9 MONCTON');
  assert.equal(read(f, 'OL� ?'), 'OL\xc9 MONCTON', 'an older radio');
  assert.equal(read(f, 'OL\xc8 ?'), null, 'another letter');
  // 159 bytes at most, whole characters: 79 of two bytes, 158, and the last one is cut
  const n = 85, long = Array.from({ length: n }, (_, i) => dataFrame('\xc9', false, i === 0 ? FIRST : i === n - 1 ? LAST : 0));
  assert.equal(read(long, '\xc9'.repeat(79)), '\xc9'.repeat(n));
  assert.equal(read(long, '\xc9'.repeat(78)), null, 'shorter than the cut: not the same message');
});

test('the radio\'s text wins when the app can\'t read the frames', () => {
  const past = '1'.repeat(2) + '1111'.repeat(6) + '0110' + '1';   // a word number past the list
  assert.equal(read([[airOf((past + '0').padEnd(72, '1')), FIRST | LAST]], 'HELLO ?'), null, 'a number past the list');
  assert.equal(read([['X1DEMO: X2TE', FIRST | LAST]], 'HELLO ?'), null, 'characters no frame has');
  assert.equal(read([['zqDk', FIRST | LAST]], 'HELLO ?'), null, 'a short frame');
  assert.equal(read([['zqDkuTmUPLcV', FIRST | LAST]], 'GOOD MORNING FROM ?'), null, 'the texts disagree');
  assert.equal(read(DAVE, 'GOOD MORNING DAVE, COPY YOU 579 HERE IN ?', { slot: 11 }), null, 'another slot');
  assert.equal(read(DAVE, 'GOOD MORNING DAVE, COPY YOU 579 HERE IN ?', { hz: 1010 }), null, 'another offset');
  assert.equal(read([DAVE[0], DAVE[2]], 'GOOD MORNING DAVE, COPY YOU 579 HERE IN ?'), null, 'a frame the app did not get');
  // a heartbeat's text is the radio's; data after it still reads whole
  const hb = airOf('000'.padEnd(72, '0'));
  assert.equal(read([[hb, FIRST | LAST]], 'CQ DX FN84', { flags: O.Js8Flag.HEARTBEAT | O.Js8Flag.CQ | 1 << 4, grid: 'FN84' }), 'CQ DX FN84');
  assert.equal(read([[hb, FIRST], ['zqDkuTmUPLcV', LAST]], 'HEARTBEATGOOD EVENING FROM ?', { flags: O.Js8Flag.HEARTBEAT }), 'HEARTBEAT' + LONG);
});
