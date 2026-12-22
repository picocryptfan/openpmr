'use strict';
// Try the demo starts holding control (app-mode-demo-2): the demo radio accepts the page's opening ask at once,
// and a later ask waits on its screen, as a real radio's does.
const test = require('node:test');
const assert = require('node:assert/strict');
const O = require('../oproto.js');
const { DemoRadio } = require('../demo.js');
const T = O.T;

function link() {
  const r = new DemoRadio(), dec = new O.Decoder(), got = [];
  let seq = 0;
  r.connect(b => { for (const fr of dec.feed(b, 0)) got.push({ type: fr.type, f: O.decodePayload(fr.type, fr.payload) }); });
  const send = (type, fields) => r.receive(O.encode(type, ++seq, fields), 0);
  send(T.HELLO, { major: O.VERSION.major, minor: O.VERSION.minor, max_payload: O.PAYLOAD_MAX, name: 'test' });
  const access = () => got.filter(g => g.type === T.ACCESS).map(g => g.f.access);
  return { r, send, access };
}

test('the opening ask is accepted at once: control, so the Mode list works straight away', () => {
  const { r, send, access } = link();
  let asked = 0;
  r.onAsk = () => asked++;
  r.acceptNext = true;
  send(T.CONTROL, { want: 1 });
  assert.equal(r.access, O.Access.CONTROL);
  assert.deepEqual(access(), [O.Access.CONTROL]);
  assert.equal(asked, 0, 'nothing waits on the demo radio\'s screen');
  send(T.STATE_SET, { mode: 4 });   // a control-only message the Mode list sends
  assert.equal(r.state.mode, 4);
});

test('after a take back, the next ask waits on the demo radio\'s screen', () => {
  const { r, send, access } = link();
  r.acceptNext = true;
  send(T.CONTROL, { want: 1 });
  r.operatorTakeBack();
  send(T.CONTROL, { want: 1 });
  assert.equal(r.access, O.Access.WAITING);
  assert.deepEqual(access(), [O.Access.CONTROL, O.Access.LISTEN, O.Access.WAITING]);
});

test('without the switch the demo starts listen-only and asks, as a real radio does', () => {
  const { r, send } = link();
  send(T.CONTROL, { want: 1 });
  assert.equal(r.access, O.Access.WAITING);
});
