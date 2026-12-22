'use strict';
const test = require('node:test');
const assert = require('node:assert/strict');
const O = require('../oproto.js');
const U = require('../tuner.js');

const fr = (state, end, band = 5, swr_x100 = 0, readings = 0) => ({ state, band, swr_x100, readings, end });

test('TUNER_STATE decodes state, band, last SWR, readings and the end reason', () => {
  assert.equal(O.T.TUNER_STATE, 0xA8); assert.equal(O.NAMES[0xA8], 'TUNER_STATE'); assert.equal(O.Cap.TUNER, 1 << 23);
  assert.ok(O.RADIO_TYPES.has(O.T.TUNER_STATE));
  const p = Uint8Array.from([1, 5, 0x02, 0x01, 0xE8, 0x03, 1]);   // as firmware/test/test_oproto.c's round trip
  const m = O.decodePayload(O.T.TUNER_STATE, p);
  assert.deepEqual(m, { state: 1, band: 5, swr_x100: 0x0102, readings: 1000, end: 1 });
  assert.deepEqual(Array.from(O.encodePayload(O.T.TUNER_STATE, m)), Array.from(p));
  assert.throws(() => O.decodePayload(O.T.TUNER_STATE, p.subarray(0, 6)));
  const t = new U.Tracker(); t.setOn(1); t.state(m);
  assert.deepEqual(t.summary(), { t: 'matched', text: 'Matched', state: 'matched', band: '20 m', swr: '2.58', readings: 1000, end: 'Matched' });
});

test('each T: unknown, off, on, tuning, matched, failed', () => {
  const t = new U.Tracker();
  assert.equal(t.t(), 'unknown');                       // the on setting not read yet
  assert.equal(t.setOn(0), 'off');
  assert.equal(t.state(fr(0, 0)), 'off');               // off: dim, whatever the relays
  assert.equal(t.setOn(1), 'on');
  assert.equal(t.state(fr(2, 0)), 'tuning');
  assert.equal(t.state(fr(1, 1, 5, 130, 44)), 'matched');
  assert.equal(t.state(fr(2, 0)), 'tuning');
  assert.equal(t.state(fr(0, 3, 5, 410, 160)), 'failed');
  assert.equal(t.summary().end, 'No match: bypassed');
  assert.equal(t.summary().swr, '4.10');
});

test('failed holds until a match, a band change, off, or a later tune ends otherwise', () => {
  for (const e of U.FAILED) {
    const t = new U.Tracker(); t.setOn(1); t.state(fr(2, 0));
    assert.equal(t.state(fr(0, e)), 'failed', 'end ' + e);
  }
  const t = new U.Tracker(); t.setOn(1); t.state(fr(2, 0)); t.state(fr(0, 5));
  assert.equal(t.state(fr(0, 5, 5, 0, 7)), 'failed');   // a readings-only push
  assert.equal(t.state(fr(0, 5, 6)), 'on');             // a band change (the radio's recall clears it)
  t.state(fr(2, 0, 6)); t.state(fr(0, 7, 6));
  assert.equal(t.t(), 'failed');
  assert.equal(t.state(fr(2, 0, 6)), 'tuning');
  assert.equal(t.state(fr(0, 15, 6)), 'failed');        // a start refused (busy): the T as it was
  assert.equal(t.state(fr(1, 2, 6)), 'matched');        // a stored match recalled
  assert.equal(t.state(fr(0, 2, 7)), 'on');
  t.state(fr(2, 0, 7)); t.state(fr(0, 4, 7));
  assert.equal(t.setOn(0), 'off');
  assert.equal(t.setOn(1), 'on');                       // off clears it, as the radio's bypass does
  const n = new U.Tracker(); n.setOn(1);
  assert.equal(n.state(fr(2, 0)), 'tuning');
  assert.equal(n.state(fr(0, 13)), 'on');               // no tuner on this model: a refusal, not a failed tune
  const w = new U.Tracker(); w.setOn(1);
  assert.equal(w.state(fr(2, 0)), 'tuning');
  assert.equal(w.state(fr(0, 19)), 'failed');           // low power: the radio ends it bypassed and marks it failed
  const f = new U.Tracker(); f.setOn(1);
  assert.equal(f.state(fr(0, 20)), 'on');               // FM from 28 MHz: refused at the start, nothing keyed
});

test('end reasons, bands and SWR in words', () => {
  assert.equal(U.ENDS.length, 21);
  assert.equal(U.endText(17), 'Bypass within limit');
  assert.equal(U.endText(18), 'No tune step'); assert.equal(U.endText(19), 'Low power');
  assert.equal(U.endText(20), 'No tune in FM from 28 MHz'); assert.equal(U.endText(21), 'reason 21');
  assert.equal(U.endText(0), 'none'); assert.equal(U.endText(6), 'TX not allowed here'); assert.equal(U.endText(40), 'reason 40');
  assert.equal(U.bandText(0), '160 m'); assert.equal(U.bandText(11), '4 m'); assert.equal(U.bandText(255), 'none');
  assert.equal(U.swrText(0), '-'); assert.equal(U.swrText(150), '1.50');
});

test('on/off sends SET_VALUE on Antenna tuner; a refusal leaves the T as it was', async () => {
  const menu = [{ item: 1, kind: 0, label: 'Tuner' }, { item: 566, kind: 3, label: 'ANTENNA TUNER' }, { item: 568, kind: 4, label: 'Tuner accepts SWR' }];
  const items = U.find(menu);
  assert.deepEqual([items.on.item, items.accept.item], [566, 568]);
  const sent = [];
  let refuse = false;
  const session = { request(type, f, want) {
    sent.push([type, f.item, f.value, want[0]]);
    return refuse ? Promise.reject(new Error('Refused while transmitting')) : Promise.resolve({ item: f.item, value: f.value, text: f.value ? 'ON' : 'OFF' });
  } };
  const t = new U.Tracker(); t.setOn(0);
  const r = await U.setOn(session, items, true);
  t.setOn(r.value);
  assert.equal(t.t(), 'on');
  assert.deepEqual(sent, [[O.T.SET_VALUE, 566, 1, O.T.SETTING]]);
  refuse = true;
  await assert.rejects(U.setOn(session, items, false), /Refused while transmitting/);
  assert.equal(t.t(), 'on');                            // the radio said no: still on
  await assert.rejects(U.setOn(session, {}, true), /Antenna tuner/);
  assert.equal(sent.length, 2);
});

test('the session keeps the last TUNER_STATE and emits it', async () => {
  const { Session } = require('../link.js');
  const dec = new O.Decoder();
  const tr = { label: 'fake', open: async () => {}, close: async () => {},
    write(bytes) {
      for (const f of dec.feed(bytes, 0)) if (f.type === O.T.HELLO) queueMicrotask(() => tr.onData(O.encode(O.T.HELLO_ACK, f.seq,
        { major: 1, minor: 6, max_payload: O.PAYLOAD_MAX, model: 1, variant: 0, caps: O.Cap.TUNER, access: O.Access.LISTEN })));
    } };
  const s = new Session(tr, { name: 'node test', now: () => 5000, utc: () => 0 });
  await s.open();
  assert.equal(s.tuner, null);
  const got = [];
  s.on('tuner', f => got.push(f));
  tr.onData(O.encode(O.T.TUNER_STATE, 0, fr(0, 3, 9, 390, 160)));
  await new Promise(r => setImmediate(r));
  assert.deepEqual(got, [fr(0, 3, 9, 390, 160)]);
  assert.deepEqual(s.tuner, fr(0, 3, 9, 390, 160));
  await s.close();
});

test('menuRead asks again from MENU_END next until a page brings nothing: Antenna tuner at 176 of 283', async () => {
  const menu = Array.from({ length: 283 }, (_, i) => ({ item: 1000 + i, kind: 3, label: 'Item ' + i }));
  menu[176].label = 'Antenna tuner';
  const firsts = [];
  const s = { request(type, f, want, item) {
    assert.deepEqual([type, want[0], item], [O.T.MENU_READ, O.T.MENU_END, O.T.MENU_ITEM]);
    firsts.push(f.first);
    const end = Math.min(menu.length, f.first + Math.min(f.count, 40));   // a short send buffer: 40 a reply
    return Promise.resolve({ items: menu.slice(f.first, end), end: { next: end } });
  } };
  const got = await O.menuRead(s);
  assert.equal(got.length, 283);
  assert.deepEqual(firsts, [0, 40, 80, 120, 160, 200, 240, 280, 283]);
  assert.equal(U.find(got).on.item, 1176);
  assert.equal(await O.menuItem(s, 'antenna tuner'), 1176);   // the shared, cached read pages too
  const stuck = { request: () => Promise.resolve({ items: [menu[0]], end: { next: 0 } }) };   // no progress: stops
  assert.equal((await O.menuRead(stuck)).length, 1);
  await assert.rejects(O.menuRead({ request: () => Promise.reject(new Error('gone')) }), /gone/);
});

test('a refused start (end 6 with no tune before) leaves the T; a running tune the policy stopped fails it', () => {
  const t = new U.Tracker(); t.setOn(1);
  t.state(fr(0, 1)); assert.equal(t.t(), 'on');
  assert.equal(t.state(fr(0, 6)), 'on');                 // tun_start refused: the radio's failed flag unchanged
  t.state(fr(2, 0)); assert.equal(t.state(fr(0, 6)), 'failed');   // stopped in its prep: end_abort sets it
});

test('a SETTING answering a request is emitted too, so the tuner section follows the Settings view', async () => {
  const { Session } = require('../link.js');
  const dec = new O.Decoder();
  const tr = { label: 'fake', open: async () => {}, close: async () => {},
    write(bytes) {
      for (const f of dec.feed(bytes, 0)) {
        if (f.type === O.T.HELLO) queueMicrotask(() => tr.onData(O.encode(O.T.HELLO_ACK, f.seq,
          { major: 1, minor: 6, max_payload: O.PAYLOAD_MAX, model: 1, variant: 0, caps: O.Cap.TUNER, access: O.Access.LISTEN })));
        if (f.type === O.T.SET_GET) queueMicrotask(() => tr.onData(O.encode(O.T.SETTING, f.seq,
          { item: 566, flags: O.SF.NUMBER, value: 1, min: 0, max: 1, text: 'ON' })));
      }
    } };
  const s = new Session(tr, { name: 'node test', now: () => 5000, utc: () => 0 });
  await s.open();
  const got = [];
  s.on('setting', f => got.push([f.item, f.value, f.flags & O.SF.PUSHED]));
  const r = await s.request(O.T.SET_GET, { item: 566 }, [O.T.SETTING]);
  assert.equal(r.value, 1);
  assert.deepEqual(got, [[566, 1, 0]]);
  await s.close();
});

test('end 17, bypass within limit, is a good tune: it clears failed and the T shows on', () => {
  const t = new U.Tracker(); t.setOn(1);
  t.state(fr(2, 0)); assert.equal(t.state(fr(0, 3)), 'failed');
  t.state(fr(2, 3)); assert.equal(t.state(fr(0, 17, 5, 180, 1)), 'on');
  assert.equal(t.summary().end, 'Bypass within limit');
});
