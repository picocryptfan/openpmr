// app-hand: what a person does in the app goes out as the radio's own keys and dial (STATE_SET's by), and a program's set
// through the app doesn't. An older radio gets the message it always got.
'use strict';
const test = require('node:test'), assert = require('node:assert'), fs = require('node:fs'), path = require('node:path');
const O = require('../oproto.js'), L = require('../link.js'), S = require('../strip.js'), P = require('../spots.js');
const src = f => fs.readFileSync(path.join(__dirname, '..', f), 'utf8');
const app = src('app.js');
const cut = (head, end) => { const i = app.indexOf('\n  ' + head); assert.ok(i > 0, head); return app.slice(i, app.indexOf(end, i) + end.length); };

test('STATE_SET carries by after its other fields, and refuses a value the radio would', () => {
  const p = O.encodePayload(O.T.STATE_SET, { rx_hz: 14230000, mode: 0, by: O.By.KEY });
  assert.deepEqual(Array.from(p), [0x45, 0xF0, 0x21, 0xD9, 0x00, 0, 1]);
  assert.deepEqual(O.decodePayload(O.T.STATE_SET, p), { mask: 0x45, rx_hz: 14230000, mode: 0, by: 1 });
  assert.throws(() => O.decodePayload(O.T.STATE_SET, Uint8Array.from([0x40, 3])), e => e.code === O.Err.BAD_VALUE);
  assert.throws(() => O.decodePayload(O.T.STATE_SET, Uint8Array.from([0x80])), e => e.code === O.Err.BAD_VALUE);
});

test('the link sends by only to a radio that knows it', () => {
  const send = (caps2, f) => { let got; L.Session.prototype.setState.call({ has2: c => !!(caps2 & c), request: (t, x) => { got = x; } }, f); return got; };
  const f = { rx_hz: 7100000, by: O.By.DIAL };
  assert.deepEqual(send(O.Cap2.HAND, f), { rx_hz: 7100000, by: 2 });
  assert.deepEqual(send(O.Cap2.HELL | O.Cap2.WSPR, f), { rx_hz: 7100000 });
  assert.equal(f.by, 2, 'the caller\'s fields stay as they were');
});

// The page's own handlers, cut out of app.js, over a session that keeps what it is sent.
function page(caps2, mode, hz = 7100000, answer = null) {
  const sent = [], rows = [], held = [];
  let at = hz;   // where the radio is: its answers say so
  const session = { has2: c => !!(caps2 & c),
    setState: f => { sent.push(f); return new Promise(r => held.push(() => { at = f.rx_hz || at; r(Object.assign({ mode, rx_hz: at }, f, answer ? answer(f) : {})); })); },
    request: async (t, f) => { rows.push(f.value); return f; } };
  const win = { OprotoSpots: P }, ui = { step: { value: '1000' }, freq: { value: '', addEventListener(ev, fn) { if (ev === 'keydown') this.key = fn; }, blur() {} }, mode: { value: '0' }, sideband: { value: '0' } };
  const line = app.indexOf('  window.pmrTune = {'), tuneLine = app.slice(line, app.indexOf('\n', line)) + '\n';
  const p = new Function('O', 'S', 'ui', 'session', 'state', 'window', 'localStorage', 'SIDE_KEY', `
    let wanted = null, busy = false, stepDown = 0, powerNo = {}, sideKept = {};
    const control = () => true, showState = () => {}, showMode = () => {}, sayPower = () => {}, rowSaid = () => {}, say = () => {}, fmtHz = h => String(h);
    ${cut('function setState(fields)', '\n  }\n')} ${cut('function tune(dir)', '\n  }\n')} ${cut('function parseFreq(text)', '\n  }\n')}
    ${cut("ui.freq.addEventListener('keydown'", '\n  });\n')} ${cut('ui.mode.onchange = ', '\n  };\n')} ${cut('ui.sideband.onchange = ', '\n  };\n')} ${tuneLine}
    return { tune };`)(O, S, ui, session, { mode, rx_hz: hz }, win, { setItem() {} }, 'k');
  const settle = async () => { for (let i = 0; i < 6; i++) { while (held.length) held.shift()(); await new Promise(r => setImmediate(r)); } };
  return { p, ui, win, sent, rows, settle, type: v => { ui.freq.value = v; ui.freq.key({ key: 'Enter', stopPropagation() {} }); } };
}

test('a sideband tap, a typed frequency and a tune link are KEY; the dial is DIAL', async () => {
  const w = page(O.Cap2.HAND, 1);
  w.ui.sideband.value = '0'; w.ui.sideband.onchange(); await w.settle();
  w.type('14.230'); await w.settle();
  w.win.pmrTune.set({ rx_hz: 7185000, mode: 0 }); await w.settle();   // from 20 m: a tune link
  w.win.pmrTune.set({ rx_hz: 7186000, by: 2 }); await w.settle();
  w.p.tune(1); await w.settle();
  assert.deepEqual(w.sent, [{ mode: 0, by: 1 }, { rx_hz: 14230000, by: 1 }, { by: 1, rx_hz: 7185000, mode: 0 }, { by: 2, rx_hz: 7186000 }, { rx_hz: 7187000, by: 2 }]);
});

test('a dial step on a typed frequency that still waits goes out as typed', async () => {
  const w = page(O.Cap2.HAND, 1);
  w.ui.sideband.onchange();   // on its way: the next two wait
  w.type('14.230'); w.p.tune(1); await w.settle();
  assert.deepEqual(w.sent, [{ mode: 0, by: 1 }, { rx_hz: 14231000, by: 1 }]);
});

test('a mode picked: the new radio chooses the side; an older one is still sent USB for FT8', async () => {
  const row = O.RADIO_MODES.indexOf('FT8');
  for (const [caps2, want] of [[O.Cap2.HAND, []], [0, [{ mode: 1 }]]]) {
    const w = page(caps2, 0);
    w.ui.mode.value = String(row); w.ui.mode.onchange(); await w.settle();
    assert.deepEqual([w.rows, w.sent], [[row], want]);
  }
});

test('the page\'s band lists and dial are a person\'s; the rigctld server\'s sets are a program\'s', () => {
  for (const f of ['ft8-ui.js', 'js8-ui.js', 'wspr-ui.js']) assert.match(src(f), /setState\(Object\.assign\(\{ rx_hz: hz, tx_hz: hz, by: O\.By\.KEY \}/, f);
  assert.match(src('wefax-ui.js'), /setState\(\{ rx_hz: e\.hz, by: O\.By\.KEY \}\)/);
  assert.ok(src('screen.js').includes('pmrTune.set({ rx_hz: to, by: ' + O.By.DIAL + ' })'));
  assert.ok(!/\bby\b\s*:/.test(src('rigctl.js')), 'rigctl.js names no by');
});

// The app's dial (drag, wheel, digit, waterfall): a move into another ham band is a typed frequency, any other is the knob's.
const dial = (w, hz) => w.win.pmrTune.set({ rx_hz: hz, by: O.By.DIAL });
const by = w => w.sent.map(f => [f.rx_hz, f.by]);

test('a dial move into another band goes out as typed, one inside a band as the dial', async () => {
  const w = page(O.Cap2.HAND, 0, 7100000);
  for (const hz of [7200000, 14200000, 14250000, 7150000, 7000000, 7300000]) { dial(w, hz); await w.settle(); }
  assert.deepEqual(by(w), [[7200000, 2], [14200000, 1], [14250000, 2], [7150000, 1], [7000000, 2], [7300000, 2]]);
});

test('the page loads the band table the dial is judged by', () => assert.ok(src('index.html').includes('<script src="spots.js">')));

test('out of every ham band the dial is the knob; the way back in is typed, into the band it left too', async () => {
  const w = page(O.Cap2.HAND, 1, 14349000);
  for (const hz of [14351000, 15000000, 14350000, 14351000, 18100000]) { dial(w, hz); await w.settle(); }
  assert.deepEqual(by(w), [[14351000, 2], [15000000, 2], [14350000, 1], [14351000, 2], [18100000, 1]]);
});

test('the step keys cross a band edge by the same rule', async () => {
  const w = page(O.Cap2.HAND, 1, 14349000);
  w.ui.step.value = '5000000';
  w.p.tune(1); await w.settle(); w.p.tune(1); await w.settle();   // 20 MHz, then 25: neither is a ham band
  w.ui.step.value = '100000';
  w.p.tune(-1); await w.settle();
  assert.deepEqual(by(w), [[20000000, 2], [25000000, 2], [24900000, 1]]);
});

test('a quick drag is judged by the band the radio is in when it goes out, not by those passed while it waited', async () => {
  const w = page(O.Cap2.HAND, 1, 14200000);
  dial(w, 14300000);                                       // on its way: the rest wait, and only the last one goes
  for (const hz of [18100000, 21200000, 14250000]) dial(w, hz);
  await w.settle();
  dial(w, 14260000); for (const hz of [10120000, 7100000]) dial(w, hz);
  await w.settle();
  assert.deepEqual(by(w), [[14300000, 2], [14250000, 2], [14260000, 2], [7100000, 1]]);
});

test('a radio without the capability gets the dial as it always did', async () => {
  const w = page(0, 1, 14200000);
  dial(w, 7100000); await w.settle();
  const f = {}; L.Session.prototype.setState.call({ has2: () => false, request: (t, x) => { Object.assign(f, x); } }, w.sent[0]);
  assert.deepEqual(f, { rx_hz: 7100000 });
});

test('any drag that ends in a ham band ends on that band\'s side', async () => {
  // The radio's rule (pmr171_uikeys_glue.c band_go, TuneDial): typed, the band's own side when the band changes; the dial, as it is.
  const side = b => (['160 m', '80 m', '40 m'].includes(b) ? 0 : 1);
  let seed = 7;
  const rnd = n => { seed = (seed * 1103515245 + 12345) % 2147483648; return Math.floor(seed / 65536) % n; };
  let ends = 0;
  for (let run = 0; run < 300; run++) {
    const radio = { band: '20 m', mode: 1 };
    const w = page(O.Cap2.HAND, 1, 14200000, f => {
      const b = P.band(f.rx_hz);
      if (f.by === O.By.KEY && b !== 'other' && b !== radio.band) { radio.band = b; radio.mode = side(b); }
      return { mode: radio.mode };
    });
    let hz = 14200000;
    for (let i = 0; i < 12; i++) {
      hz = Math.min(30000000, Math.max(1800000, hz + (rnd(2) ? 1 : -1) * [100000, 1000000, 10000000][rnd(3)]));
      dial(w, hz);
      if (rnd(3) === 0) await w.settle();
    }
    const b = [[7150000, '40 m'], [3700000, '80 m'], [18100000, '17 m'], [14100000, '20 m']][rnd(4)];
    dial(w, b[0]); await w.settle(); ends++;
    assert.deepEqual([radio.band, radio.mode], [b[1], side(b[1])], 'run ' + run + ': ' + JSON.stringify(by(w)));
  }
  assert.equal(ends, 300);
});
