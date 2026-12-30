'use strict';
// ctl-vfo: VFO_CTL's codec and the strip's VFO controls (web/vfo.js)
const test = require('node:test');
const assert = require('node:assert/strict');
const O = require('../oproto.js');
const V = require('../vfo.js');

test('VFO_CTL is 0xA3, cap bit 21, control, u8 action and s16 value', () => {
  assert.equal(O.T.VFO_CTL, 0xA3); assert.equal(O.NAMES[0xA3], 'VFO_CTL'); assert.equal(O.Cap.VFO, 1 << 21);
  assert.ok(O.needsControl(O.T.VFO_CTL, { action: 0, value: 0 }));
  assert.deepEqual(Array.from(O.encodePayload(O.T.VFO_CTL, { action: 5, value: -340 })), [5, 0xAC, 0xFE]);
  assert.deepEqual(O.decodePayload(O.T.VFO_CTL, Uint8Array.from([4, 1, 0])), { action: 4, value: 1 });
  for (const p of [[7, 0, 0], [4, 2, 0], [6, 0xC4, 0x04]])
    assert.throws(() => O.decodePayload(O.T.VFO_CTL, Uint8Array.from(p)), e => e.code === O.Err.BAD_VALUE, p.join());
  assert.throws(() => O.decodePayload(O.T.VFO_CTL, Uint8Array.from([0, 0])), e => e.code === O.Err.BAD_LENGTH);
});

test("STATE's RIT and XIT are read, as the radio sends them after the power step", () => {
  const base = O.encodePayload(O.T.STATE, { rx_hz: 7100000, tx_hz: 7100060, mode: 1, flags: 0, filter_hz: 2400, power_dw: 0 });
  const state = (...tail) => O.decodePayload(O.T.STATE, Uint8Array.from([...base, ...tail]));
  for (const tops of [[], [30, 25]]) {
    const m = state(0, 0xAC, 0xFE, 60, 0, ...tops);          // not in steps: 0, then -340 and +60 Hz
    assert.equal(m.rit_hz, -340); assert.equal(m.xit_hz, 60);
    assert.equal(V.view(m).rit, -340); assert.equal(V.view(m).xit, 60);
  }
  assert.equal(V.view(state()).xit, 0); assert.equal(V.view(state(12)).xit, 0);   // an older radio, or both off
});

test('the controls ask for what the radio keys do, offsets as the radio keeps them', () => {
  assert.deepEqual(V.request('swap'), { action: 0, value: 0 });
  assert.deepEqual(V.request('b'), { action: 2, value: 0 });
  assert.deepEqual(V.request('copy'), { action: 3, value: 0 });
  assert.deepEqual(V.request('split', true), { action: 4, value: 1 });
  assert.deepEqual(V.request('split', false), { action: 4, value: 0 });
  assert.deepEqual(V.request('rit', '-345'), { action: 5, value: -340 });
  assert.deepEqual(V.request('xit', 5000), { action: 6, value: 1200 });
  assert.deepEqual([V.offset(-10), V.offset(10), V.offset('x'), V.offset(-0)], [-20, 20, 0, 0]);
  assert.throws(() => V.request('band'));
  for (const what of ['swap', 'a', 'b', 'copy', 'split', 'rit', 'xit'])   // every request is one the radio takes
    assert.doesNotThrow(() => O.decodePayload(O.T.VFO_CTL, O.encodePayload(O.T.VFO_CTL, V.request(what, 1300))));
});

test('the strip reads VFO, split, RIT and XIT from STATE', () => {
  assert.equal(V.summary({ flags: 0 }), 'VFO A');
  assert.equal(V.summary({ flags: 0x06, rit_hz: -340, xit_hz: 0 }), 'VFO B, split: TX on VFO A, RIT -340 Hz');
  assert.deepEqual(V.view({ flags: 0x02, xit_hz: 120 }), { vfo: 'A', split: true, rit: 0, xit: 120 });
  assert.equal(V.summary(null), 'VFO A');
});

test('the link asks VFO_CTL and takes STATE back; the page has the controls the keys\' sheets borrow', () => {
  const fs = require('node:fs'), path = require('node:path');
  const link = fs.readFileSync(path.join(__dirname, '..', 'link.js'), 'utf8');
  assert.match(link, /vfo\(fields\) \{ return this\.request\(T\.VFO_CTL, fields, \[T\.STATE\]\); \}/);
  const html = fs.readFileSync(path.join(__dirname, '..', 'index.html'), 'utf8');
  const sheet = html.slice(html.indexOf('id="fk-store"'), html.indexOf('class="scope-col"'));
  assert.match(sheet, /id="vfo-split" aria-pressed="false"/);
  for (const id of ['vfo-row', 'vfo-swap', 'vfo-copy', 'vfo-split', 'vfo-rit', 'vfo-xit']) assert.ok(sheet.includes('id="' + id + '"'), id);
  assert.ok(html.indexOf('src="vfo.js"') > 0 && html.indexOf('src="vfo.js"') < html.indexOf('src="app.js"'));
});

test('the demo radio takes VFO_CTL as the radio does: swap and back, copy, split, and nothing while it transmits', () => {
  const { DemoRadio } = require('../demo.js');
  const r = new DemoRadio();
  assert.ok(r.caps & O.Cap.VFO);
  r.hello = true; r.access = O.Access.CONTROL;
  const got = [];
  r.reply = (type, seq, f) => got.push([type, Object.assign({}, f)]);
  const ask = (what, v) => { got.length = 0; r.receive(O.encode(O.T.VFO_CTL, 1, V.request(what, v)), 0); return got[0]; };
  const a = r.state.rx_hz;
  let [t, s] = ask('swap');
  assert.equal(t, O.T.STATE); assert.equal(s.flags & 4, 4); assert.equal(s.rx_hz, 7074000); assert.equal(s.tx_hz, 7074000);
  [, s] = ask('split', true); assert.equal(s.flags & 2, 2); assert.equal(s.tx_hz, a);
  [, s] = ask('b'); assert.equal(s.rx_hz, 7074000, 'already on B: nothing moves');
  [, s] = ask('copy'); assert.equal(s.tx_hz, 7074000);
  [, s] = ask('a'); assert.equal(s.flags & 4, 0); assert.equal(s.rx_hz, 7074000);
  assert.equal(ask('rit', 100)[0], O.T.ERROR);
  r.keyed = true;
  assert.deepEqual([ask('swap')[0], got[0][1].code], [O.T.ERROR, O.Err.BUSY]);
});

// app.js's own setState, tune and vfo, cut out by name and run over the real Session, on a stand-in radio with two VFOs
// that answers when told to
function dial(rxKey = null) {
  const fs = require('node:fs'), path = require('node:path'), L = require('../link.js');
  const src = fs.readFileSync(path.join(__dirname, '..', 'app.js'), 'utf8');
  const cut = head => { const i = src.indexOf('\n  ' + head); assert.ok(i > 0, head); return src.slice(i, src.indexOf('\n  }\n', i) + 5); };
  const make = new Function('window', 'session', 'O', 'ui', 'state0', 'log', 'may', 'rxKey', 'xit', `
    let state = state0, busy = false, wanted = null, stepDown = 0;
    const control = () => may.on, showState = () => {}, showVfo = () => { if (rxKey) rxKey.see(Object.assign({}, state, { xit_hz: xit() })); }, sayPower = () => {}, say = t => log.push(t), fmtHz = h => String(h);
    ${cut('function setState(fields)') + cut('function tune(dir)') + cut('async function vfo(what, value)')}
    return { setState, tune, vfo, get state() { return state; }, get left() { return [busy, wanted]; } };`);
  const r = { vfos: [14200000, 7100000], filter: 2400, cur: 0, held: [], seen: [], refuse: false };
  const dec = new O.Decoder();
  const st = () => ({ rx_hz: r.vfos[r.cur], tx_hz: r.vfos[r.cur], mode: 1, flags: r.cur ? 4 : 0, filter_hz: r.filter, power_dw: 50, power_step: 1, step_flags: 0, rit_hz: 0, xit_hz: 0 });
  const s = new L.Session({ write(b) {
    for (const fr of dec.feed(b, 0)) r.held.push(() => {
      const f = O.decodePayload(fr.type, fr.payload);
      r.seen.push(O.NAMES[fr.type]);
      if (r.refuse && fr.type === O.T.VFO_CTL) { s.feed(O.encode(O.T.ERROR, fr.seq, { code: O.Err.BUSY, about_type: fr.type, about_seq: fr.seq, detail: 0 })); return; }
      if (fr.type === O.T.VFO_CTL && f.action === 0) r.cur ^= 1;
      if (fr.type === O.T.VFO_CTL && f.action === 6) r.xit = f.value;
      if (fr.type === O.T.VFO_CTL && f.action === 3) r.vfos[r.cur ^ 1] = r.vfos[r.cur];
      if (fr.type === O.T.STATE_SET) { if (f.rx_hz !== undefined) r.vfos[r.cur] = f.rx_hz; if (f.filter_hz !== undefined) r.filter = f.filter_hz; }
      s.feed(O.encode(O.T.STATE, fr.seq, st()));
    });
    return Promise.resolve();
  } });
  s.connected = true; s.radio = { caps: 0xFFFFFFFF, caps2: 0 }; s.access = 2;
  const log = [], may = { on: true }, ui = { step: { value: '1000' }, freq: { value: '' } };
  const a = make({ OprotoVfo: V }, s, O, ui, st(), log, may, rxKey, () => r.xit || 0);   // XIT straight from the radio: oproto.js leaves STATE's RIT and XIT out
  const settle = () => new Promise(ok => setTimeout(ok, 30));   // past vfo()'s own 20 ms look at a frequency on its way
  const answer = async () => { await settle(); while (r.held.length) { r.held.shift()(); await settle(); } };
  return { a, r, log, may, settle, answer };
}

test('a tuning step right after A/B, before the radio has answered, never lands on the other VFO', async () => {
  const d = dial();
  const p = d.a.vfo('swap');
  await d.settle();
  d.a.tune(1); d.a.tune(1);                        // reckoned from VFO A's dial
  d.a.setState({ filter_hz: 1800 });               // the filter is wished all the same
  await d.answer(); assert.equal(await p, true);
  await d.answer();
  assert.deepEqual([d.r.vfos, d.r.filter, d.r.seen], [[14200000, 7100000], 1800, ['VFO_CTL', 'STATE_SET']]);
  assert.deepEqual(d.a.left, [false, null]);
  d.a.tune(1); await d.answer();                   // and from the answer on, B is tuned from B
  assert.deepEqual(d.r.vfos, [14200000, 7101000]);
});

test('A=B, split and the offsets keep the VFO: a step made meanwhile goes out after them; a refusal or lost control leaves the dial free', async () => {
  let d = dial(), p = d.a.vfo('copy');
  await d.settle(); d.a.tune(1);
  await d.answer(); await p; await d.answer();
  assert.deepEqual([d.r.vfos, d.r.seen], [[14201000, 14200000], ['VFO_CTL', 'STATE_SET']]);
  d = dial(); d.r.refuse = true; p = d.a.vfo('swap');
  await d.settle(); d.a.tune(1);
  await d.answer(); assert.equal(await p, false);
  assert.deepEqual([d.log.length, d.a.left], [1, [false, null]]);
  d.a.tune(1); await d.answer();
  assert.deepEqual(d.r.vfos, [14201000, 7100000]);
  d = dial(); p = d.a.vfo('split', true);
  await d.settle(); d.a.tune(1); d.may.on = false;
  await d.answer(); await p; await d.answer();
  assert.deepEqual([d.r.seen, d.a.left], [['VFO_CTL'], [false, null]], 'control gone: nothing kept to go out later');
});

test('an XIT this page turned off is kept for R/X; one that goes to 0 by itself, or after a refused press, is not', async () => {
  const k = new V.RxKey(), d = dial(k);
  const ask = async (what, v) => { const p = d.a.vfo(what, v); await d.answer(); return p; };
  assert.equal(await ask('xit', 300), true); assert.equal(await ask('xit', 0), true);
  assert.deepEqual(k.next({}), { what: 'xit', value: 300 });
  assert.equal(await ask('xit', 300), true);
  d.r.refuse = true; assert.equal(await ask('xit', 0), false);
  assert.equal(k.mine, false, 'the press is over');
  k.see({ xit_hz: 0 });                                // zeroed at the radio
  assert.equal(k.next({}), null);
});
