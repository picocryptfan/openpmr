'use strict';
const test = require('node:test');
const assert = require('node:assert/strict');
const O = require('../oproto.js');
const { Session, dropsLine, dropsNews } = require('../link.js');

// A session fed PONG frames straight from the radio's side; the transport only records writes.
function setup() {
  const s = new Session({ write() {}, open: async () => {}, close: async () => {} }, { now: () => 0 });
  const ev = [];
  s.on('drops', d => ev.push(d));
  let seq = 0;
  const pong = counts => s.feed(O.encode(O.T.PONG, ++seq, Object.assign({ token: 7 }, counts)));
  return { s, ev, pong };
}
const C = (too_big, bad_crc, bad_len, idle_drops) => ({ too_big, bad_crc, bad_len, idle_drops });

test('a 1.2 PONG: the counts are kept, growth found once, no news while they stay the same', () => {
  const { s, ev, pong } = setup();
  pong(C(0, 0, 0, 0));
  assert.deepEqual(s.drops, C(0, 0, 0, 0));
  assert.deepEqual(s.dropsGrew, C(0, 0, 0, 0));
  assert.equal(ev.length, 0, 'all 0: nothing to say');
  assert.equal(dropsLine(s.drops), '');
  assert.equal(dropsNews(s.dropsGrew), '');

  pong(C(2, 1, 0, 0));
  assert.deepEqual(s.drops, C(2, 1, 0, 0));
  assert.deepEqual(s.dropsGrew, C(2, 1, 0, 0));
  assert.equal(ev.length, 1);
  assert.deepEqual(ev[0], { counts: C(2, 1, 0, 0), grew: C(2, 1, 0, 0) });
  assert.equal(dropsNews(ev[0].grew),
    'The radio held back 2 messages too big for this page. 1 frame arrived damaged: the cable or Bluetooth link is noisy.');
  assert.equal(dropsLine(ev[0].counts), 'Link drops: 2 too big, 1 damaged.');

  pong(C(2, 1, 0, 0));
  assert.equal(ev.length, 1, 'no change: no repeat');
  assert.deepEqual(s.dropsGrew, C(0, 0, 0, 0));
  assert.equal(dropsLine(s.drops), 'Link drops: 2 too big, 1 damaged.', 'the line stays while a count is above 0');

  pong(C(2, 3, 2, 1));
  assert.equal(ev.length, 2);
  assert.deepEqual(ev[1].grew, C(0, 2, 2, 1));
  assert.equal(dropsNews(ev[1].grew), '4 frames arrived damaged: the cable or Bluetooth link is noisy. 1 part frame timed out.');
  assert.equal(dropsLine(ev[1].counts), 'Link drops: 2 too big, 5 damaged, 1 timed out.');
});

test('the first PONG counts from 0, and a wrapped u32 counter still gives its growth', () => {
  const { s, ev, pong } = setup();
  pong(C(0, 0, 0, 3));
  assert.deepEqual(ev[0].grew, C(0, 0, 0, 3));
  assert.equal(dropsNews(ev[0].grew), '3 part frames timed out.');
  pong(C(0, 0, 0, 0xFFFFFFFF));
  pong(C(0, 0, 0, 1));
  assert.equal(s.dropsGrew.idle_drops, 2);
  assert.equal(dropsNews(C(1, 0, 0, 0)), 'The radio held back 1 message too big for this page.');
});

test('a 1.1 radio (PONG with no counts) shows nothing', () => {
  const { s, ev, pong } = setup();
  pong({});
  pong({});
  assert.equal(s.drops, null);
  assert.equal(s.dropsGrew, null);
  assert.equal(ev.length, 0);
  assert.equal(dropsLine(s.drops), '');
  assert.equal(dropsNews(s.dropsGrew), '');
});
