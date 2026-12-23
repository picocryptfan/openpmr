'use strict';
// app-panel-model: the front panel by model and variant, the keys' KEY codes, and the reversed brightness rows.
const test = require('node:test');
const assert = require('node:assert/strict');
const O = require('../oproto.js');
const S = require('../settings.js');
const TABLE = require('../settings-table.js');
const { Session } = require('../link.js');

const keysOf = p => p.blocks.flatMap(g => g.rows.flat());
const linkedOf = p => keysOf(p).filter(S.keyLinked);

test('the PMR-171 (model 6, variant 0) is laid out as on the radio, with every key KEY carries but the encoder, once each', () => {
  const p = S.panelFor({ model: 6, variant: 0 });
  assert.ok(p);
  const [left, right, knob] = p.blocks;
  assert.deepEqual(left.rows, [['POWER', 'BAND', 'SPLIT'], ['1', '2', '3'], ['4', '5', '6'], ['7', '8', '9'], ['PTT', '0', '.']]);
  assert.deepEqual(right.rows, [['AF', 'RF', 'RX'], ['MODE', 'UP', 'TUNE'], ['LEFT', 'MENU', 'RIGHT'], ['AB', 'DOWN', 'NR'], ['DSP', 'PA', 'BW']]);
  assert.deepEqual(knob.rows, [['KNOB']]);
  assert.ok(knob.knob);
  const keys = keysOf(p);
  assert.equal(keys.length, 31);   // 30 keys and the knob press
  assert.equal(new Set(keys).size, keys.length);
  assert.deepEqual([...linkedOf(p)].sort(), Object.keys(O.KEYS).filter(k => k !== 'ENCODER').sort());
  assert.deepEqual(keys.filter(k => !S.keyLinked(k)).sort(), ['.', 'AB', 'DSP', 'NR', 'POWER', 'PTT', 'RX', 'SPLIT', 'TUNE'].sort());
  assert.equal(S.keyLabel('KNOB'), 'Knob press');
  assert.equal(S.keyLabel('RX'), 'R/X');
  assert.ok(!S.keyLinked('ENCODER'));
  for (const g of p.blocks) for (const r of g.rows) assert.ok(r.length <= 3, g.label + ': three keys a row at most, to fit 390 px');
});

test('a key with no link id does nothing and says so; PTT and TUNE never reach the link', async () => {
  const sent = [];
  const panel = new S.Panel({ request(type, f) { sent.push(f); return Promise.resolve({}); } });
  for (const name of ['POWER', 'SPLIT', 'RX', 'AB', 'DSP', 'NR', '.', 'PTT', 'TUNE']) {
    assert.ok(!(name in O.KEYS), name);
    await assert.rejects(panel.press(name), /No key/);
    await assert.rejects(panel.hold(name), /No key/);
    assert.match(S.keyNote(name), /the app has no/);
  }
  assert.equal(sent.length, 0);
  assert.match(S.keyNote('PTT'), /keys up the radio/);
  assert.match(S.keyNote('TUNE'), /keys up the radio/);
});

test('an unknown model or variant has no panel', () => {
  for (const r of [{ model: 0, variant: 0 }, { model: 6, variant: 1 }, { model: 255, variant: 0 }, null, undefined]) assert.equal(S.panelFor(r), null);
});

test('each key sends its KEY code: press, hold and release; the knob turns as ENCODER', async () => {
  const sent = [], radio = { model: 6, variant: 0 };
  const session = { radio, request(type, f, want, item, o) { if (o && o.tag) o.tag.sent = true; sent.push({ type, f, want }); return Promise.resolve({}); } };
  const panel = new S.Panel(session);
  for (const name of linkedOf(S.panelFor(radio))) {
    sent.length = 0;
    await panel.press(name);
    if (S.keyHolds(radio, name)) { await panel.hold(name); await panel.release(name); } else await assert.rejects(panel.hold(name), /short press only/);
    assert.deepEqual(sent.map(m => [m.type, m.f.key, m.f.action]), [[O.T.KEY, O.KEYS[name], O.KeyAction.PRESS],
      ...(S.keyHolds(radio, name) ? [[O.T.KEY, O.KEYS[name], O.KeyAction.HOLD], [O.T.KEY, O.KEYS[name], O.KeyAction.RELEASE]] : [])], name);
    assert.deepEqual(sent[0].want, [O.T.KEY_DONE]);
  }
  assert.equal(O.KEYS.KNOB, 0x21);
  sent.length = 0;
  await panel.turn(-2);
  assert.deepEqual([sent[0].f.key, sent[0].f.action, sent[0].f.steps], [0x20, O.KeyAction.TURN, -2]);
  await assert.rejects(panel.press('PTT'), /No key PTT/);
});

test('Brightness and LED brightness: shown as the top minus the stored value, and typed back the same way', () => {
  const rev = TABLE.rows.filter(r => r[13]).map(r => r[4]).sort();
  assert.deepEqual(rev, ['Brightness', 'LED brightness']);
  const st = new S.Settings();
  for (const id of [0x4000 + 497, 0x4000 + 496]) {
    const i = { item: id, kind: 2, value: { value: 0, min: 0, max: 5 }, desc: { step: 1, unit: '' } };
    assert.equal(S.shownValue(i, 0), 5);          // stored 0 is the brightest, shown 5
    assert.equal(S.shownValue(i, 5), 0);
    assert.equal(S.shownValue(i, 5, true), 0);    // typed 5 stores 0
    assert.equal(S.shownValue(i, 2, true), 3);
    const c = st.controlOf(i);
    assert.deepEqual([c.kind, c.min, c.max, c.step], ['number', 0, 5, 1]);
  }
  const swr = { item: 0x4000 + 426, kind: 2, value: { value: 3, min: 2, max: 10 }, desc: { step: 1 } };   // a row not reversed
  assert.equal(S.shownValue(swr, 3), 3);
  assert.equal(S.shownValue(swr, 4, true), 4);
});

// fix-81-3: a radio that answers KEY as the firmware does (docs/protocol.md, KEY_DONE): a HOLD at its long press
// (holdMs; 1500 ms on the radio) or once another KEY arrives, anything else KEY at once; other requests never.
const HOLD = O.KeyAction.HOLD, RELEASE = O.KeyAction.RELEASE;
const wait = ms => new Promise(r => setTimeout(r, ms));
function fakeRadio(holdMs, replyMs) {
  const r = { keys: [], longPress: false, hold: null, timer: null, dec: new O.Decoder() };
  const t = { onData: null, onClose: null, open: async () => {}, close: async () => {} };
  const reply = (seq, f) => setImmediate(() => t.onData(O.encode(O.T.KEY_DONE, seq, { key: f.key, action: f.action })));
  const answerHold = () => { clearTimeout(r.timer); if (r.hold) { reply(r.hold.seq, r.hold.f); r.hold = null; } };
  t.write = b => {
    for (const fr of r.dec.feed(b, 0)) {
      if (fr.type !== O.T.KEY) continue;
      const f = O.decodePayload(fr.type, fr.payload);
      r.keys.push([f.key, f.action, Date.now()]);
      answerHold();
      if (f.action === HOLD) {
        r.hold = { seq: fr.seq, f };
        r.timer = setTimeout(() => { if (holdMs >= 1500) r.longPress = true; answerHold(); }, holdMs);
      } else reply(fr.seq, f);
    }
  };
  const s = new Session(t, { replyMs: replyMs || 1000 });
  t.onData = b => s.feed(b); s.connected = true; s.radio = { model: 6, variant: 0 };
  return { r, s, p: new S.Panel(s) };
}

test('a HOLD the radio answers after 1.2 s still holds the key: its answer is waited for past the usual 1 s', async () => {
  const { r, p } = fakeRadio(1200);
  await p.hold('MENU');
  assert.deepEqual([...p.held], ['MENU']);
  await p.releaseAll();
  assert.deepEqual(r.keys.map(k => k[1]), [HOLD, RELEASE]);
  assert.deepEqual([...p.held], []);
  assert.ok(S.HOLD_MS > 5000);
});

for (const after of [300, 1200]) {
  test('focus lost ' + after + ' ms into a hold: RELEASE goes at once, before the radio\'s long press', async () => {
    const { r, p } = fakeRadio(1500);
    const h = p.hold('MENU');
    await wait(after);
    assert.deepEqual([...p.held], ['MENU']);
    const t0 = Date.now();
    await p.releaseAll();   // what the window's blur does
    await h;                // the radio answers the HOLD once the RELEASE comes
    assert.deepEqual(r.keys.map(k => [k[0], k[1]]), [[O.KEYS.MENU, HOLD], [O.KEYS.MENU, RELEASE]]);
    assert.ok(r.keys[1][2] - t0 < 100, 'RELEASE ' + (r.keys[1][2] - t0) + ' ms after the blur');
    await wait(1600 - after);
    assert.equal(r.longPress, false);
    assert.deepEqual([...p.held], []);
  });
}

test('a second HOLD of a held key is refused as busy: the first stays held and still gets its RELEASE', async () => {
  const { r, s, p } = fakeRadio(20);
  await p.hold('MENU');
  const write = s.t.write;
  const dec = new O.Decoder();
  s.t.write = b => {   // as the firmware does while the first HOLD runs (docs/protocol.md, KEY_DONE)
    const fr = dec.feed(b, 0)[0];
    r.keys.push(['refused']);
    setImmediate(() => s.t.onData(O.encode(O.T.ERROR, fr.seq, { code: 7, about_type: fr.type, about_seq: fr.seq, detail: 0 })));
  };
  const e = await p.hold('MENU').then(() => null, x => x);
  assert.equal(S.errorText(e), 'busy');
  assert.deepEqual([...p.held], ['MENU']);
  s.t.write = write;
  await p.releaseAll();
  assert.deepEqual(r.keys.map(k => k.length > 1 ? k[1] : k[0]), [HOLD, 'refused', RELEASE]);
  assert.deepEqual([...p.held], []);
});

test('a HOLD refused as busy with no hold of ours before it holds nothing', async () => {
  const { s, p } = fakeRadio(20), dec = new O.Decoder();
  s.t.write = b => {
    const fr = dec.feed(b, 0)[0];
    setImmediate(() => s.t.onData(O.encode(O.T.ERROR, fr.seq, { code: 7, about_type: fr.type, about_seq: fr.seq, detail: 0 })));
  };
  await assert.rejects(p.hold('MENU'), x => x.code === 7);
  assert.deepEqual([...p.held], []);
});

test('a hold let go before its HOLD goes out sends nothing for that key', async () => {
  const { r, s, p } = fakeRadio(1500, 200);
  const busy = s.request(O.T.STATE_GET, {}, [O.T.STATE]).catch(() => null);   // never answered: the queue waits 200 ms
  const h = p.hold('MENU').catch(e => e);
  await wait(50);
  assert.deepEqual([...p.held], ['MENU']);
  await p.releaseAll();
  await busy;
  assert.match((await h).message, /Cancelled/);
  assert.deepEqual(r.keys, []);
});

test('keys 1 to 4 and PA take a short press only from the app: their long press can transmit or switch the TX lock', async () => {
  const radio = { model: 6, variant: 0 };
  assert.deepEqual(Object.keys(S.panelFor(radio).pressOnly).sort(), ['1', '2', '3', '4', 'PA']);
  const sent = [];
  const panel = new S.Panel({ radio, request(type, f, w, i, o) { if (o && o.tag) o.tag.sent = true; sent.push(f.action); return Promise.resolve({}); } });
  for (const n of ['1', '2', '3', '4', 'PA']) {
    assert.ok(!S.keyHolds(radio, n), n);
    assert.match(S.holdNote(radio, n), /short press only/);
    await assert.rejects(panel.hold(n), /short press only/);
    await panel.press(n);
  }
  assert.deepEqual(sent, Array(5).fill(O.KeyAction.PRESS));
  assert.deepEqual([...panel.held], []);
  assert.ok(S.keyHolds(radio, 'MENU'));
  assert.equal(S.holdNote(radio, 'MENU'), null);
  assert.ok(!S.keyHolds(null, 'MENU'));
  assert.ok(!S.keyHolds(radio, 'PTT'));
});
