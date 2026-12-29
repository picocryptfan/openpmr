'use strict';
const test = require('node:test');
const assert = require('node:assert/strict');
const O = require('../oproto.js');
const { Session, cryptLine, hopLine } = require('../link.js');

const flush = () => new Promise(r => setImmediate(r));
// A radio that answers HELLO (with the caps and access given) and PING, and keeps every TIME_SET it hears.
function fakeRadio(caps, access) {
  const dec = new O.Decoder(), times = [];
  const tr = {
    label: 'fake', times,
    open: async () => {}, close: async () => {},
    push(type, fields) { tr.onData(O.encode(type, 0, fields)); },
    write(bytes) {
      for (const fr of dec.feed(bytes, 0)) {
        const f = O.decodePayload(fr.type, fr.payload);
        if (fr.type === O.T.HELLO) queueMicrotask(() => tr.onData(O.encode(O.T.HELLO_ACK, fr.seq,
          { major: 1, minor: 4, max_payload: O.PAYLOAD_MAX, model: 1, variant: 0, caps, access })));
        else if (fr.type === O.T.PING) tr.pingSeq = fr.seq, tr.pingToken = f.token;
        else if (fr.type === O.T.TIME_SET) times.push(f);
      }
    },
  };
  return tr;
}
function setup(caps, access) {
  const clock = { t: 5000, utc: 1796256000000 };
  const tr = fakeRadio(caps, access);
  const s = new Session(tr, { name: 'node test', now: () => clock.t, utc: () => clock.utc + clock.t });
  return { clock, tr, s };
}

test('TIME_SET goes after HELLO, every 30 s and on taking control, with the last PING round trip', async () => {
  const { clock, tr, s } = setup(O.Cap.PTT | O.Cap.HOP, O.Access.CONTROL);
  await s.open();
  assert.equal(tr.times.length, 1, 'after HELLO');
  assert.equal(tr.times[0].utc_ms, 1796256005000);
  clock.t += 2000; s.pttTick();   // a PING goes out; its PONG comes back 120 ms later
  clock.t += 120; tr.onData(O.encode(O.T.PONG, tr.pingSeq, { token: tr.pingToken })); await flush();
  assert.equal(s.rtt, 120);
  for (let i = 0; i < 27000 / 50; i++) { clock.t += 50; s.pttTick(); }
  assert.equal(tr.times.length, 1, 'not before 30 s');
  for (let i = 0; i < 1000 / 50; i++) { clock.t += 50; s.pttTick(); }
  assert.equal(tr.times.length, 2, 'at 30 s');
  assert.equal(tr.times[1].rtt_ms, 120, 'the whole round trip; the radio halves it');
  tr.push(O.T.ACCESS, { access: O.Access.LISTEN, reason: 0 }); await flush();
  clock.t += 40000; s.pttTick();
  assert.equal(tr.times.length, 2, 'none while listening');
  tr.push(O.T.ACCESS, { access: O.Access.CONTROL, reason: 0 }); await flush();
  assert.equal(tr.times.length, 3, 'on taking control');
});

test('no TIME_SET without hop cap bit 20 or without control', async () => {
  for (const [caps, access] of [[O.Cap.PTT, O.Access.CONTROL], [O.Cap.HOP, O.Access.LISTEN]]) {
    const { clock, tr, s } = setup(caps, access);
    await s.open();
    for (let i = 0; i < 40; i++) { clock.t += 1000; s.pttTick(); }
    assert.equal(tr.times.length, 0, String(caps));
  }
});

test('CRYPT_STATE and HOP_STATE pushes reach the page and read in plain words', async () => {
  const { tr, s } = setup(O.Cap.CRYPT | O.Cap.HOP, O.Access.LISTEN);
  const seen = [];
  s.on('crypt', f => seen.push(cryptLine(f))).on('hop', f => seen.push(hopLine(f)));
  await s.open();
  tr.push(O.T.CRYPT_STATE, { on: 1, slot: 2, id: 0x3F2A, last: 2, last_id: 0x3F2A, last_own: 12, bad_tags: 0, replays: 0 });
  tr.push(O.T.HOP_STATE, { on: 1, rate: 10, n: 50, time: 1, synced: 1, slot: 123456, refused: 0 });
  await flush();
  assert.deepEqual(seen, ['Crypt on, key 3F2A, heard sealed 3F2A, OWN 12', 'Hop: synced, GPS, 10 a second, 50 channels']);
  assert.equal(s.crypt.id, 0x3F2A); assert.equal(s.hop.slot, 123456);
});

test('the plain words for each receive and time source', () => {
  const c = (o) => cryptLine(Object.assign({ on: 1, slot: 0, id: 0x00AB, last: 0, last_id: 0, last_own: 0, bad_tags: 0, replays: 0 }, o));
  assert.equal(c({}), 'Crypt on, key 00AB');
  assert.equal(c({ on: 0 }), 'Crypt off');
  assert.equal(c({ last: 3, last_id: 0x1234 }), 'Crypt on, key 00AB, heard key 1234, not held');
  assert.equal(c({ last: 4, bad_tags: 3 }), 'Crypt on, key 00AB, heard a failed tag, 3 failed tags');
  assert.equal(c({ last: 5, replays: 1 }), 'Crypt on, key 00AB, heard a replay, dropped, 1 replay dropped');
  assert.equal(c({ last: 6 }), 'Crypt on, key 00AB, heard clear, dropped (sealed only)');
  assert.equal(cryptLine(null), '');
  const h = (o) => hopLine(Object.assign({ on: 1, rate: 5, n: 20, time: 2, synced: 0, slot: 0, refused: 0 }, o));
  assert.equal(h({}), "Hop: no sync, the app's time, 5 a second, 20 channels");
  assert.equal(h({ time: 4, synced: 1, refused: 2 }), 'Hop: synced, its own clock, 5 a second, 20 channels, 2 TX dwells refused');
  assert.equal(h({ on: 0 }), 'Hop off');
  assert.equal(hopLine(null), '');
});

test('the page\'s line names crypt and hop only while on', () => {
  const { secureLine } = require('../link.js');
  assert.equal(secureLine({ on: 0 }, { on: 0 }), ''); assert.equal(secureLine(null, null), '');
  assert.match(secureLine({ on: 1, id: 0x12 }, { on: 0 }), /^Crypt on, key 0012$/);
  assert.match(secureLine({ on: 1, id: 0x12 }, { on: 1, synced: 1, time: 1, rate: 5, n: 20 }), /^Crypt on, key 0012\. Hop: synced/);
});
