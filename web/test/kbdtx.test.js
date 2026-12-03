'use strict';
const test = require('node:test');
const assert = require('node:assert/strict');
const O = require('../oproto.js');
const D = require('../decoders.js');

const st = f => { const d = O.decodePayload(O.T.TEXT_STATE, O.encodePayload(O.T.TEXT_STATE, Object.assign({ wpm: 0 }, f))); return d.fields || d; };

test('kbd-tx: the radio\'s mode, from TEXT_STATE\'s room, turns the box on for RTTY or PSK', () => {
  const s = new D.TextSend();
  const on = { connected: true, textSend: true, control: true };
  assert.equal(s.why({ connected: false }), 'Not connected.');
  assert.match(s.why({ connected: true, textSend: false, control: true }), /no RTTY or PSK/);
  assert.match(s.why({ connected: true, textSend: true, control: false }), /control/);
  assert.match(s.why(on), /RTTY or PSK/, 'off until the radio says a mode takes text');
  s.state(st({ target: 2, queued: 0, room: 0 }));
  s.state(st({ target: 3, queued: 0, room: 126 }));
  assert.equal(s.mode, 3);
  assert.equal(s.why(on), '');
  assert.equal(s.state(st({ target: 3, queued: 0, room: 0 })), true, 'the radio left PSK');
  assert.equal(s.mode, 0);
  assert.equal(s.state(st({ target: 1, queued: 0, room: 200 })), false, 'CW\'s state is not this box\'s');
});

test('kbd-tx: the echo, the sent characters as TEXT_STATE\'s queue counts down', () => {
  const s = new D.TextSend();
  s.state(st({ target: 2, queued: 0, room: 126 }));
  s.add(2, 'CQ CQ DE VE1');
  assert.equal(s.state(st({ target: 2, queued: 12, room: 114 })), false, 'nothing out yet');
  assert.equal(s.state(st({ target: 2, queued: 7, room: 119 })), true);
  assert.equal(s.out, 'CQ CQ');
  assert.equal(s.pending, ' DE VE1');
  s.add(2, ' K');
  s.state(st({ target: 2, queued: 0, room: 0 }));
  assert.equal(s.out, 'CQ CQ DE VE1 K');
  assert.equal(s.pending, '');
  assert.equal(s.mode, 2, 'room 0 at the send\'s end (the radio holds its end mark) keeps the mode');
  s.add(2, 'TEST');
  s.clear();
  s.state(st({ target: 2, queued: 0, room: 126 }));
  assert.equal(s.out, 'CQ CQ DE VE1 K', 'cleared text is not echoed as sent');
  s.reset();
  assert.equal(s.mode, 0);
});

test('kbd-tx: the radio\'s answers say why it refused', () => {
  assert.match(D.textSendError(O.Err.TX_REFUSED, 3), /not in PSK/);
  assert.match(D.textSendError(O.Err.BUSY, 2), /busy/);
  assert.match(D.textSendError(O.Err.BUSY, 2), /TX is up: wait for receive/);
  assert.equal(D.SEND_ROOM, 126);
});

test('review-fix-kbd: text the radio dropped is shown as dropped, not as sent', () => {
  const s = new D.TextSend();
  s.state(st({ target: 2, queued: 0, room: 126 }));
  s.add(2, 'HELLO');
  s.state(st({ target: 2, queued: 5, room: 121 }));
  s.state(st({ target: 2, queued: 3, room: 123 }));
  assert.equal(s.out, 'HE');
  assert.equal(s.state(st({ target: 2, queued: 0, room: 126 })), true, 'the drop\'s push: queued 0 with room, no end mark before it');
  assert.equal(s.out, 'HE');
  assert.equal(s.pending, '');
  assert.equal(s.lost, 'LLO');
  s.state(st({ target: 2, queued: 0, room: 0 }));
  assert.equal(s.mode, 0, 'then the radio out of RTTY');
});

test('review-fix-kbd: the box stays on while the end mark goes out, and goes off when the radio leaves the mode', () => {
  const s = new D.TextSend();
  s.state(st({ target: 3, queued: 0, room: 126 }));
  s.add(3, 'HI');
  s.state(st({ target: 3, queued: 2, room: 124 }));
  s.state(st({ target: 3, queued: 0, room: 0 }));
  assert.equal(s.out, 'HI');
  assert.equal(s.mode, 3, 'the end mark\'s push');
  s.state(st({ target: 3, queued: 0, room: 0 }));
  assert.equal(s.mode, 3, 'PSK\'s postamble');
  s.state(st({ target: 3, queued: 0, room: 126 }));
  assert.equal(s.mode, 3);
  assert.equal(s.lost, '');
  s.state(st({ target: 3, queued: 0, room: 0 }));
  assert.equal(s.mode, 0, 'out of PSK');
});
