'use strict';
const test = require('node:test');
const assert = require('node:assert/strict');
const O = require('../oproto.js');
const N = require('../noise.js');

test('NOISE_STATE decodes flags, NR type, NB pulses, notch and width', () => {
  assert.equal(O.T.NOISE_STATE, 0xA9); assert.equal(O.NAMES[0xA9], 'NOISE_STATE'); assert.equal(O.Cap.NOISE, 1 << 24);
  assert.ok(O.RADIO_TYPES.has(O.T.NOISE_STATE));
  const p = Uint8Array.from([0x07, 1, 0x04, 0x03, 0x02, 0x01, 0x20, 0x03, 80, 0]);
  const m = O.decodePayload(O.T.NOISE_STATE, p);
  assert.deepEqual(m, { flags: 7, nr_type: 1, nb_pulses: 0x01020304, notch_hz: 800, notch_bw_hz: 80 });
  assert.deepEqual(Array.from(O.encodePayload(O.T.NOISE_STATE, m)), Array.from(p));
  assert.throws(() => O.decodePayload(O.T.NOISE_STATE, p.subarray(0, 9)));
  const s = N.summary(m);
  assert.deepEqual([s.nr, s.nb, s.auto, s.manual, s.tone, s.mode, s.type, s.pulses], [true, true, true, false, false, 'NR+NOTCH', 'LMS', 0x01020304]);
});

test('the DSP sends: each state on or off as DSP Mode, the rest by label', async () => {
  const menu = Object.entries(N.LABELS).map(([k, label], i) => ({ item: 900 + i, kind: 2, label: label.toUpperCase(), key: k }));
  const items = N.find(menu.concat([{ item: 1, kind: 0, label: 'DSP' }]));
  assert.deepEqual(Object.keys(items).sort(), Object.keys(N.LABELS).sort());
  const sent = [];
  const session = { request(type, f, want) { sent.push([type, f, want]); return Promise.resolve({ item: f.item, value: f.value, text: '' }); } };
  const F = N.F;
  assert.equal(N.modeWith(F.NR, F.AUTO, true), 3);          // NR + auto notch
  assert.equal(N.modeWith(F.NR | F.AUTO, F.NR, false), 2);  // auto notch alone
  assert.equal(N.modeWith(F.NR | F.AUTO | F.NB, F.MANUAL, true), 4);
  assert.equal(N.modeWith(F.MANUAL, F.NR, true), 1);        // NR turns the manual notch off
  assert.equal(N.modeWith(F.TONE, F.TONE, false), 0);
  await N.send(session, items, 'mode', N.modeWith(F.NR, F.AUTO, true));
  await N.send(session, items, 'nb', 1);
  await N.send(session, items, 'width', 120);
  assert.deepEqual(sent.map(([t, f, w]) => [t, f.item, f.value, w[0]]),
    [[O.T.SET_VALUE, 900, 3, O.T.SETTING], [O.T.SET_VALUE, 901, 1, O.T.SETTING], [O.T.SET_VALUE, 904, 120, O.T.SETTING]]);
  await assert.rejects(N.send(session, {}, 'tc', 10), /DSP NB Time/);
});

test('the demo radio has the noise cap and answers a DSP change with NOISE_STATE', () => {
  const D = require('../demo.js');
  const r = new (D.DemoRadio || D)();
  assert.ok(r.caps & O.Cap.NOISE);
  const s0 = r.noiseState();
  assert.deepEqual([s0.flags, s0.nr_type, s0.notch_hz, s0.notch_bw_hz], [0, 0, 800, 80]);
  r.menu.find(x => x.item === 120).value = 3; r.menu.find(x => x.item === 121).value = 1;
  const s1 = r.noiseState();
  assert.equal(s1.flags, F_ALL());
  assert.ok(s1.nb_pulses > s0.nb_pulses);
  function F_ALL() { return N.F.NR | N.F.AUTO | N.F.NB; }
});
