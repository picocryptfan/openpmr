'use strict';
const test = require('node:test');
const assert = require('node:assert/strict');
const O = require('../oproto.js');
const V = require('../olivia.js');

test('pair values match the radio: 0-7 Olivia, 8-15 Contestia', () => {
  assert.equal(V.pairName(V.PAIR_DEFAULT), 'Olivia 32/1000');
  assert.equal(V.pairName(0), 'Olivia 4/125');
  assert.equal(V.pairName(10), 'Contestia 8/250');
  assert.equal(V.pairName(15), 'Contestia 64/2000');
  assert.equal(V.pairValue(false, 16, 500), 4);
  assert.equal(V.pairValue(true, 8, 250), 10);
  assert.equal(V.pairValue(false, 8, 125), -1);
  assert.ok(V.centreOk(1500) && V.centreOk(500) && V.centreOk(2500));
  assert.ok(!V.centreOk(499) && !V.centreOk(2501) && !V.centreOk(1500.5));
});

test('TEXT source 8 is the text, a source 7 OLIVIA line the reason, others ignored', () => {
  const p = Uint8Array.from([8, 1, ...Buffer.from('CQ DE VE1XYZ')]);
  const f = O.decodePayload(O.T.TEXT, p);
  assert.equal(f.source, 8);
  const rx = new V.Rx();
  assert.equal(rx.add(f), 'text');
  assert.equal(rx.add({ source: 8, flags: 0, text: 'K\r' }), 'text');
  assert.equal(rx.text, 'CQ DE VE1XYZ\nK\n');
  assert.equal(rx.add({ source: 1, flags: 1, text: 'CW' }), null);
  assert.equal(rx.add({ source: 7, flags: 0, text: 'OLIVIA: MODE ARENA ' }), null);
  assert.equal(rx.add({ source: 7, flags: 1, text: 'HELD BY SSTV' }), 'notice');
  assert.equal(rx.notice, 'MODE ARENA HELD BY SSTV');
  assert.equal(rx.add({ source: 7, flags: 1, text: 'SOMETHING ELSE' }), null);
  assert.equal(rx.notice, 'MODE ARENA HELD BY SSTV');
});

test('find, send and run use the menu items and FT8_CTL mode 8', async () => {
  const items = V.find([{ kind: 1, label: 'Olivia Pair', item: 41 }, { kind: 1, label: 'OLIVIA CENTRE', item: 42 }, { kind: 0, label: 'OLIVIA PAIR', item: 9 }]);
  assert.equal(items.pair.item, 41); assert.equal(items.centre.item, 42);
  const sent = [];
  const session = { request: async (t, body, want) => { sent.push([t, body, want]); return { value: body.value }; } };
  await V.send(session, items, 'pair', 10);
  await V.send(session, items, 'centre', 1200);
  await V.run(session, true);
  await V.run(session, false);
  assert.deepEqual(sent, [[O.T.SET_VALUE, { item: 41, value: 10 }, [O.T.SETTING]], [O.T.SET_VALUE, { item: 42, value: 1200 }, [O.T.SETTING]],
    [O.T.FT8_CTL, { mode: 8 }, [O.T.FT8_STATE]], [O.T.FT8_CTL, { mode: 0 }, [O.T.FT8_STATE]]]);
  await assert.rejects(V.send(session, items, 'centre', 3000));
  await assert.rejects(V.send(session, items, 'pair', 16));
  await assert.rejects(V.send(session, {}, 'pair', 1));
  assert.equal(sent.length, 4);
  assert.deepEqual(O.decodePayload(O.T.FT8_CTL, O.encodePayload ? O.encodePayload(O.T.FT8_CTL, { mode: 8 }) : Uint8Array.from([8])), { mode: 8 });
});

test('the air time is the sender\'s samples at 8 kHz, with the TX timer\'s warning', () => {
  // ol_tx_total's figures from firmware/olivia (one nul block first, one after, half a symbol)
  assert.equal(V.airTime(2, 1) * 8000, 49408);       // Olivia 8/250, 1 character
  assert.equal(V.airTime(2, 5) * 8000, 65792);
  assert.equal(V.airTime(2, 17) * 8000, 131328);
  assert.equal(V.airTime(6, 255) * 8000, 868608);    // Olivia 32/1000, a full burst: about 1 min 49 s
  assert.equal(V.airTime(8, 1) * 8000, 24832);       // Contestia 4/125
  assert.equal(V.airTime(6, 0), 0);
  assert.equal(V.airLine(2, 0, 60), '');
  assert.equal(V.airLine(2, 7, 60), 'About 10 s on air in Olivia 8/250 for 7 characters.');
  const long = V.airLine(6, 255, 60);
  assert.match(long, /^About 1 min 49 s on air in Olivia 32\/1000 for 255 characters\. Warning: the TX timer \(60 s\)/);
  assert.doesNotMatch(V.airLine(6, 255, 0), /Warning/);    // TOT-TIMER off: no warning
  assert.doesNotMatch(V.airLine(6, 255, 120), /Warning/);
  // the timer's words in the radio's table are the seconds read here, for every value (tx-timer-long)
  const row = require('../settings-table.js').rows.find(r => r[0] === 0x4000 + 437);
  assert.deepEqual([row[5], row[6], row[11].length], [40, 65, 26]);
  row[11].forEach((w, n) => {
    const s = V.totSeconds(row[5] + n);
    assert.equal(w, s === 0 ? 'off' : s <= 60 ? s + ' s' : s / 60 + ' min');
  });
  assert.equal(V.totSeconds(66), 0);
  assert.equal(V.totSeconds(40), 40); assert.equal(V.totSeconds(61), 0); assert.equal(V.totSeconds(undefined), 0);
  assert.equal(V.findTot([{ item: 9, kind: 1, label: 'TOT-TIMER' }]).item, 9);
  assert.equal(V.findTot([{ item: 9, kind: 1, label: 'Beep' }, { item: 0x41B5, kind: 1, label: 'TX timer' }]).item, 0x41B5);   // the table's row, by id
  assert.equal(V.findTot([{ item: 9, kind: 1, label: 'TUNER TIME' }]), null);
});

test('the send box: the echo is what the radio says went out, a drop is "Not sent", a burst on air is busy', () => {
  const tx = new V.Send(), on = { connected: true, textSend: true, control: true };
  assert.match(tx.why(on), /Turn Olivia on/);
  assert.equal(tx.state({ target: 2, queued: 0, room: 126 }), false);   // RTTY's state is not Olivia's
  assert.equal(tx.mode, 0);
  assert.equal(tx.state({ target: 4, queued: 0, room: 255 }), true);
  assert.equal(tx.mode, 4); assert.equal(tx.why(on), ''); assert.equal(tx.busy(), '');
  assert.match(tx.why({ connected: true, textSend: true, control: false }), /control/);
  tx.add(4, 'CQ VE0XYZ');
  tx.state({ target: 4, queued: 9, room: 0 });                          // on air, nothing out yet
  assert.equal(tx.out, ''); assert.equal(tx.pending, 'CQ VE0XYZ');
  assert.ok(tx.onAir); assert.match(tx.busy(), /^Busy: a burst is on air/);
  tx.state({ target: 4, queued: 4, room: 0 });
  assert.equal(tx.out, 'CQ VE'); assert.equal(tx.pending, '0XYZ');
  tx.state({ target: 4, queued: 0, room: 0 });                          // the EOT push: all of it went out
  assert.equal(tx.out, 'CQ VE0XYZ'); assert.equal(tx.mode, 4); assert.ok(tx.onAir);
  tx.state({ target: 4, queued: 0, room: 255 });                        // back to idle
  assert.equal(tx.busy(), ''); assert.equal(tx.lost, '');
  tx.add(4, 'TEST 123');
  tx.state({ target: 4, queued: 8, room: 0 });
  tx.state({ target: 4, queued: 5, room: 0 });
  tx.state({ target: 4, queued: 0, room: 255 });                        // stopped: the drop push
  assert.equal(tx.out, 'CQ VE0XYZTES'); assert.equal(tx.lost, 'T 123');
  tx.state({ target: 4, queued: 0, room: 0 });                          // out of the mode
  assert.equal(tx.mode, 0);
  assert.match(V.sendError(O.Err.BUSY), /^Busy: a burst is on air .*a PTT is held/);
  assert.match(V.sendError(O.Err.TX_REFUSED), /USB or LSB, or Crypt.*test\.15 or before/);
});
