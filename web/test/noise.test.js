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

test('the DSP sends: each state on or off as DSP mode, the rest each its own row; on an older radio by UHSDR\'s words', async () => {
  const menu = Object.entries(N.KEYS).map(([k, key], i) => ({ item: 900 + i, kind: 2, label: O.ROWS[key][2], key: k }));   // UHSDR's
  menu[0].label = 'DSP Mode';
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
    [[O.T.SET_VALUE, 900, 3, O.T.SETTING], [O.T.SET_VALUE, 901, 1, O.T.SETTING], [O.T.SET_VALUE, 908, 120, O.T.SETTING]]);
  await assert.rejects(N.send(session, {}, 'tc', 10), /NB time is not in/);
});

test('the demo radio has the noise cap and answers a DSP change with NOISE_STATE', () => {
  const D = require('../demo.js');
  const r = new (D.DemoRadio || D)();
  assert.ok(r.caps & O.Cap.NOISE);
  const s0 = r.noiseState();
  assert.deepEqual([s0.flags, s0.nr_type, s0.notch_hz, s0.notch_bw_hz], [0, 0, 800, 80]);
  const row = k => r.menu.find(x => x.item === O.ROWS[k][0]);
  row('dsp_mode').value = 3; row('nb').value = 1;
  const s1 = r.noiseState();
  assert.equal(s1.flags, F_ALL());
  assert.ok(s1.nb_pulses > s0.nb_pulses);
  function F_ALL() { return N.F.NR | N.F.AUTO | N.F.NB; }
});

// The page's own code (noise-ui.js) against the demo radio, on a page of stand-in elements
const fs = require('node:fs'), vm = require('node:vm');
const { DemoRadio, DemoTransport } = require('../demo.js');
const { Session } = require('../link.js');
const flush = async () => { for (let i = 0; i < 60; i++) await new Promise(r => setImmediate(r)); };
async function page(change) {
  const els = {}, el = id => els[id] || (els[id] = { id, on: {}, disabled: false, hidden: false, checked: false, value: '', textContent: '',
    addEventListener(t, f) { this.on[t] = f; } });
  const window = { Oproto: O, OprotoNoise: N, pmrOpenAt() { } }, clock = { t: 1000 }, radio = new DemoRadio();
  if (change) change(radio);
  const ctx = vm.createContext({ window, document: { getElementById: el } });
  vm.runInContext(fs.readFileSync(require.resolve('../noise-ui.js'), 'utf8'), ctx);
  const s = new Session(new DemoTransport({ radio, now: () => clock.t, auto: false }), { name: 'node test', now: () => clock.t });
  await s.open(); await flush();
  s.askControl(); await flush(); radio.operatorAccept(); await flush();
  const done = window.pmrViews.connected(s); await flush(); await done;
  const set = async (id, v) => { const e = el(id); if (typeof v === 'boolean') e.checked = v; else e.value = String(v); e.on.change({ target: e }); await flush(); };
  return { el, radio, s, set, keys: window.pmrAppKeys, row: k => radio.menu.find(x => x.item === O.ROWS[k][0]) };
}
const CONTROLS = { 'dsp-type': ['nr_type', 1], 'dsp-strength': ['nr_strength', 90], 'dsp-gain': ['lms_gain', 70], 'dsp-level': ['nb_level', 9], 'dsp-tc': ['nb_time', 20], 'dsp-hz': ['notch_hz', 1200], 'dsp-width': ['notch_width', 150] };

test('app-noise: every control of the DSP section changes its row on the radio and shows what the radio holds', async () => {
  const p = await page();
  assert.deepEqual(['dsp-strength', 'dsp-gain', 'dsp-level', 'dsp-tc'].map(id => Number(p.el(id).value)), [160, 50, 0, 0], 'read at connect');
  assert.equal(p.el('dsp-note').textContent, '');
  for (const [id, [key, v]] of Object.entries(CONTROLS)) {
    assert.equal(p.el(id).disabled, false, id);
    await p.set(id, v);
    assert.equal(p.row(key).value, v, id); assert.equal(Number(p.el(id).value), v, id);
  }
  for (const [id, mode] of [['dsp-nr', 1], ['dsp-auto', 3], ['dsp-manual', 4], ['dsp-tone', 5]]) {
    await p.set(id, true);
    assert.equal(p.row('dsp_mode').value, mode, id); assert.ok(p.el(id).checked, id);
  }
  await p.set('dsp-tone', false); assert.equal(p.row('dsp_mode').value, 0);
  p.row('nb_level').value = 0;
  await p.set('dsp-nb', true);
  assert.equal(p.row('nb').value, 1); assert.ok(p.el('dsp-nb').checked);
  assert.deepEqual([p.row('nb_level').value, Number(p.el('dsp-level').value)], [6, 6], 'on at level 0');
  p.radio.operatorSet(O.ROWS.nb_level[0], 4); await flush();
  assert.equal(Number(p.el('dsp-level').value), 4, 'changed at the radio');
  await p.set('dsp-hz', 9000);
  assert.equal(Number(p.el('dsp-hz').value), 5000); assert.match(p.el('dsp-note').textContent, /The radio took 5000 Hz/);
  await p.s.close();
});

test('app-noise: the front panel\'s NR and DSP keys, and FM', async () => {
  const p = await page();
  assert.equal(await p.keys.NR.press(), 'NR on.'); assert.equal(p.row('dsp_mode').value, 1);
  assert.equal(await p.keys.DSP.hold(), 'DSP off.'); assert.equal(p.row('dsp_mode').value, 0);
  assert.equal(await p.keys.DSP.hold(), 'DSP on: NR.');
  p.s.state = Object.assign({}, p.s.state, { mode: O.MODES.indexOf('FM') }); p.radio.state.mode = O.MODES.indexOf('FM');
  await assert.rejects(p.keys.NR.press(), /don't run in FM/);
  await p.set('dsp-tone', true);
  assert.match(p.el('dsp-note').textContent, /don't run in FM/); assert.equal(p.el('dsp-tone').checked, false, 'back to what the radio holds');
  await p.s.close();
});

test('app-noise: a radio without the three new rows: those controls are shut, with one line, and the rest work', async () => {
  const p = await page(r => { const no = ['dsp_mode', 'nb', 'notch_hz'].map(k => O.ROWS[k][0]); r.menu = r.menu.filter(m => !no.includes(m.item)); r.noiseState = () => ({ flags: 0, nr_type: 0, nb_pulses: 0, notch_hz: 800, notch_bw_hz: 80 }); });
  for (const id of ['dsp-nr', 'dsp-auto', 'dsp-manual', 'dsp-tone', 'dsp-nb', 'dsp-hz']) assert.equal(p.el(id).disabled, true, id);
  for (const id of ['dsp-type', 'dsp-strength', 'dsp-gain', 'dsp-level', 'dsp-tc', 'dsp-width']) assert.equal(p.el(id).disabled, false, id);
  assert.equal(p.el('dsp-note').textContent, "This radio's firmware doesn't let the app set NR, the notches and TONE on or off, NB on or off or the notch's frequency. Use its DSP key, or update it.");
  await p.set('dsp-strength', 100); assert.equal(p.row('nr_strength').value, 100);
  await assert.rejects(p.keys.NR.press(), /update it/);
  await p.s.close();
});

test('app-noise: a settings file holds NB, DSP mode and the notch once each, and a restore sets DSP mode outside FM', async () => {
  const S = require('../settings.js'), FM = 4, USB = 1;
  const saved = async mode => {
    const p = await page(r => { r.menu.find(m => m.item === O.MODE_ROW).value = mode; r.state.mode = O.MODES.indexOf(O.RADIO_MODES[mode]); });
    const st = new S.Settings(); await st.read(p.s);
    return { p, st };
  };
  for (const [from, to] of [[FM, USB], [USB, FM]]) {
    const { p, st } = await saved(from), list = st.backup(), put = (id, v) => { const l = list.filter(x => x.item === id); assert.equal(l.length, 1, 'once: ' + id); Object.assign(l[0], { value: v, text: '' }); };
    put(O.MODE_ROW, to); put(O.ROWS.dsp_mode[0], 1); put(O.ROWS.nb[0], 1); put(O.ROWS.nb_level[0], 3); put(O.ROWS.notch_hz[0], 1500);
    const r = await st.restore(p.s, st.plan(list), true);
    assert.deepEqual([r.errors, r.held], [[], []], 'from mode ' + from);
    assert.deepEqual(['dsp_mode', 'nb', 'nb_level', 'notch_hz', 'mode'].map(k => p.row(k).value), [1, 1, 3, 1500, to]);
    await p.s.close();
  }
});
