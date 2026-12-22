'use strict';
// dash-screen: the virtual screen (docs/app-dashboard.md § 2, § 8 job 2): the dial by digit, the S-meter and the
// status line's buttons, on a stand-in page; and the page's markup and frames.
const test = require('node:test');
const assert = require('node:assert/strict');
const fs = require('node:fs'), path = require('node:path');
globalThis.PmrStrip = require('../strip.js');
const C = require('../screen.js');
const html = fs.readFileSync(path.join(__dirname, '..', 'index.html'), 'utf8');

test('the dial splits into digits with their places; the Hz are smaller', () => {
  const d = C.split(14074000);
  assert.equal(d.map(c => c.ch).join(''), '14.074.000');
  assert.deepEqual(d.filter(c => c.place !== null).map(c => c.place), [7, 6, 5, 4, 3, 2, 1, 0]);
  assert.deepEqual(d.filter(c => c.small).map(c => c.ch).join(''), '.000');
  assert.equal(C.split(475000).map(c => c.ch).join(''), '0.475.000');   // under 1 MHz: one MHz digit, as the strip shows it
  assert.equal(C.split(145500000).map(c => c.ch).join(''), '145.500.000');
});

test('a digit tunes by its place, never under 0 Hz or past nine digits; a step picks its digit', () => {
  assert.equal(C.bump(14074000, 3, 1), 14075000);
  assert.equal(C.bump(14074000, 6, -2), 12074000);
  assert.equal(C.bump(14074000, 0, 7), 14074007);
  assert.equal(C.bump(500, 3, -1), 0);
  assert.equal(C.bump(999999000, 6, 1), C.MAX_HZ);
  assert.deepEqual([10, 100, 1000, 5000, 12500, 25000].map(C.placeOf), [1, 2, 3, 3, 4, 4]);
});

test('the wheel, a drag and the keys', () => {
  assert.equal(C.wheelSteps(-100), 1); assert.equal(C.wheelSteps(53), -1); assert.equal(C.wheelSteps(0), 0);
  assert.equal(C.dragSteps(-C.DRAG_PX * 3), 3); assert.equal(C.dragSteps(C.DRAG_PX * 2 + 5), -2); assert.equal(C.dragSteps(-5), 0);
  assert.deepEqual(C.keyAction('ArrowUp', 3, 7), { tune: 1 });
  assert.deepEqual(C.keyAction('ArrowDown', 3, 7), { tune: -1 });
  assert.deepEqual(C.keyAction('ArrowLeft', 3, 7), { sel: 4 });
  assert.deepEqual(C.keyAction('ArrowLeft', 7, 7), { sel: 7 });
  assert.deepEqual(C.keyAction('ArrowRight', 0, 7), { sel: 0 });
  assert.deepEqual(C.keyAction('7', 3, 7), { type: '7' });
  assert.deepEqual(C.keyAction('.', 3, 7), { type: '.' });
  assert.equal(C.keyAction(' ', 3, 7), null);   // Space stays Hold to transmit's
  assert.equal(C.keyAction('Escape', 3, 7), null);
});

test('the S-meter: S units of 6 dB, S9 at -73 dBm on HF and -93 dBm above 30 MHz, S9 at 60 % of the bar', () => {
  assert.deepEqual(C.sUnits(-73, 14e6), { text: 'S9', frac: 0.6 });
  assert.equal(C.sUnits(-85, 14e6).text, 'S7');
  assert.equal(C.sUnits(-53, 14e6).text, 'S9+20');
  assert.equal(C.sUnits(-93, 145e6).text, 'S9');
  assert.equal(C.sUnits(-140, 14e6).text, 'S0'); assert.equal(C.sUnits(-140, 14e6).frac, 0);
  assert.equal(C.sUnits(0, 14e6).frac, 1);
  assert.equal(C.SCALE.find(s => s[0] === '9')[1], 0.6);
});

test('the status line\'s texts', () => {
  const v = C.status({ mode: 'FT8', sideband: 'USB', filter: '3 kHz', power: '5.0', watts: true, flags: 0x20, noise: null });
  assert.deepEqual([v.mode, v.vfo, v.filter, v.nr, v.nb, v.pa, v.split], ['FT8 USB', 'VFO A', '3 kHz', 'NR', 'NB', 'PA 5.0 W', 'off']);
  const w = C.status({ mode: 'USB', power: '12', watts: false, flags: 4 | 2, noise: { nr: true, nb: false } });
  assert.deepEqual([w.vfo, w.nr, w.nb, w.pa, w.split, w.vfoLetter], ['VFO B', 'NR on', 'NB off', 'PA 12', 'on', 'B']);
});

// A stand-in page: elements with attributes, classes and listeners; the strip's show and open; pmrTune and a clock.
function fakePage(control = true) {
  const els = {}, docLs = {};
  const el = (id, extra = {}) => {
    const e = Object.assign({ id, attrs: {}, cls: new Set(), ls: {}, textContent: '', value: '', innerHTML: '', style: {} }, extra);
    e.classList = { toggle: (c, on) => (on ? e.cls.add(c) : e.cls.delete(c)), contains: c => e.cls.has(c) };
    e.setAttribute = (k, v) => { e.attrs[k] = String(v); };
    e.getAttribute = k => (k in e.attrs ? e.attrs[k] : null);
    e.addEventListener = (t, f) => (e.ls[t] = e.ls[t] || []).push(f);
    e.focus = () => { page.focused = e; };
    return (els[id] = e);
  };
  const sel = (id, texts, i) => el(id, { options: texts.map(text => ({ text })), selectedIndex: i, value: String(i) });
  el('strip'); const wrap = el('dial-wrap'); el('dial', { parentElement: wrap }); el('freq');
  for (const id of Object.keys(C.STATUS)) el(id);
  for (const id of ['st-bat', 'sub-vfo', 'sub-split', 's-units', 's-dbm', 's-fill', 'smeter', 's-fwd', 's-swr']) el(id);
  sel('mode', ['USB', 'FT8'], 1); sel('sideband', ['LSB', 'USB'], 1); sel('filter', ['2.4 kHz', '3 kHz'], 1);
  sel('step', ['10 Hz', '100 Hz', '1 kHz'], 2); els.step.value = '1000';
  el('power', { value: '5.0' }); el('power-label', { textContent: 'Power, W' });
  const doc = { getElementById: id => els[id] || null, addEventListener: (t, f) => (docLs[t] = docLs[t] || []).push(f) };
  let open = null, now = 1000;
  const page = { els, doc, sent: [], focused: null, shown: [], tick: ms => { now += ms; } };
  page.strip = { show: n => { open = n; page.shown.push(n); return n; }, open: () => open };
  page.win = { pmrTune: { may: () => control, set: f => page.sent.push(f.rx_hz) }, location: { hash: '' }, Date: { now: () => now } };
  page.fire = (id, type, extra = {}) => { const ev = Object.assign({ type, target: els[id], preventDefault() { ev.prevented = true; }, stopPropagation() { ev.stopped = true; } }, extra); for (const f of (els[id].ls[type] || [])) f(ev); return ev; };
  page.digit = place => ({ getAttribute: k => (k === 'data-place' ? String(place) : null) });
  return page;
}

test('the dial by digit on a stand-in page: a tap picks, the wheel and a drag tune that digit, the keys tune and pick, digits type', () => {
  const p = fakePage(), w = C.wire(p.doc, p.win, p.strip);
  w.state({ rx_hz: 14074000, tx_hz: 14074000, mode: 7, flags: 0x20 });
  assert.match(p.els.dial.innerHTML, /<span class="d sel" data-place="3">4<\/span>/);   // 1 kHz, the step's digit, picked at the start
  assert.match(p.els.dial.attrs['aria-valuetext'], /^14\.074\.000 MHz; the picked digit tunes 1 kHz$/);
  // a tap on the 100 kHz digit picks it, and tunes nothing
  p.fire('dial', 'pointerdown', { target: p.digit(5), clientY: 100, button: 0 }); p.fire('dial', 'pointerup', { clientY: 100 });
  assert.equal(w.sel(), 5); assert.deepEqual(p.sent, []);
  // the wheel over the 1 MHz digit tunes that digit, whichever is picked
  const ev = p.fire('dial', 'wheel', { target: p.digit(6), deltaY: -120 });
  assert.equal(ev.prevented, true); assert.deepEqual(p.sent, [15074000]);
  p.fire('dial', 'wheel', { target: p.digit(6), deltaY: 120 });   // from the last asked for, before the radio answers
  assert.deepEqual(p.sent, [15074000, 14074000]);
  // a drag up over the 10 Hz digit: one step per 12 px
  p.tick(2000); w.state({ rx_hz: 14074000, flags: 0x20 });
  p.fire('dial', 'pointerdown', { target: p.digit(1), clientY: 200, button: 0 });
  p.fire('dial', 'pointermove', { clientY: 200 - 25 });
  p.fire('dial', 'pointermove', { clientY: 200 - 37 });
  p.fire('dial', 'pointerup', { clientY: 163 });
  assert.deepEqual(p.sent.slice(2), [14074020, 14074030]);
  assert.equal(w.sel(), 5);   // a drag picks nothing
  // keys: up tunes the picked digit (100 kHz), left picks the next higher; they stop there, so the page's arrows don't also act
  p.tick(2000); w.state({ rx_hz: 14074030, flags: 0x20 });
  const up = p.fire('dial', 'keydown', { key: 'ArrowUp' });
  assert.equal(up.stopped, true); assert.equal(p.sent.at(-1), 14174030);
  p.fire('dial', 'keydown', { key: 'ArrowLeft' }); assert.equal(w.sel(), 6);
  p.fire('dial', 'keydown', { key: 'ArrowDown' }); assert.equal(p.sent.at(-1), 13174030);
  assert.equal(p.fire('dial', 'keydown', { key: ' ' }).stopped, undefined);   // Space goes on to Hold to transmit
  // a typed digit opens the frequency field with it; leaving the field closes it
  p.fire('dial', 'keydown', { key: '7' });
  assert.equal(p.focused, p.els.freq); assert.equal(p.els.freq.value, '7'); assert.equal(p.els['dial-wrap'].cls.has('typing'), true);
  p.fire('freq', 'blur'); assert.equal(p.els['dial-wrap'].cls.has('typing'), false);
  // the step's change picks its digit
  p.els.step.value = '10'; p.fire('step', 'change'); assert.equal(w.sel(), 1);
});

test('without control the dial tunes nothing and says so to a screen reader', () => {
  const p = fakePage(false), w = C.wire(p.doc, p.win, p.strip);
  w.state({ rx_hz: 7074000, flags: 0 });
  p.fire('dial', 'wheel', { target: p.digit(3), deltaY: -1 });
  p.fire('dial', 'keydown', { key: 'ArrowUp' }); p.fire('dial', 'keydown', { key: '7' });
  assert.deepEqual(p.sent, []); assert.equal(p.focused, null);
  assert.equal(p.els.dial.attrs['aria-disabled'], 'true');
});

test('each status button opens what the design says: mode, VFO, filter and power their sheets, NR and NB the DSP view', () => {
  const p = fakePage(), w = C.wire(p.doc, p.win, p.strip);
  w.state({ rx_hz: 14074000, flags: 4 | 2 });
  assert.deepEqual(['st-mode', 'st-vfo', 'st-filter', 'st-nr', 'st-nb', 'st-pa'].map(id => p.els[id].textContent), ['FT8 USB', 'VFO B', '3 kHz', 'NR', 'NB', 'PA 5.0 W']);
  assert.equal(p.els['st-mode'].attrs['aria-label'], 'Mode: FT8 USB');
  assert.deepEqual([p.els['sub-vfo'].textContent, p.els['sub-split'].textContent], ['B', 'on']);
  assert.match(p.els['sub-step'].innerHTML, /step <b>1 kHz<\/b>/);
  for (const [id, sheet] of [['st-mode', 'mode'], ['st-vfo', 'freq'], ['st-filter', 'filter'], ['st-pa', 'power'], ['sub-step', 'freq']]) {
    p.fire(id, 'click'); assert.equal(p.strip.open(), sheet, id);
    p.fire(id, 'click'); assert.equal(p.strip.open(), null, id + ' again closes it');
  }
  p.fire('st-nr', 'click'); assert.equal(p.win.location.hash, '#operate/receive');
  p.win.location.hash = ''; p.fire('st-nb', 'click'); assert.equal(p.win.location.hash, '#operate/receive');
  w.noise({ nr: true, nb: true });
  assert.deepEqual([p.els['st-nr'].textContent, p.els['st-nb'].textContent], ['NR on', 'NB on']);
  const s = w.meters({ signal_dbm_x10: -850, fwd_dw: 48, swr_x100: 130, battery_mv: 12400, pa_temp_x10: 350 });
  assert.equal(s.text, 'S7');
  assert.deepEqual(['s-units', 's-dbm', 's-fwd', 's-swr', 'st-bat'].map(id => p.els[id].textContent), ['S7', '-85 dBm', '4.8 W', '1.30', '12.40 V']);
  assert.equal(p.els['s-fill'].style.width, (C.sUnits(-85, 14074000).frac * 100).toFixed(1) + '%');
  assert.equal(p.els.smeter.attrs['aria-valuetext'], 'S7, -85 dBm');
});

test('the page: the screen\'s parts in the strip, each status button for its sheet, the scope in the screen\'s box', () => {
  const strip = html.slice(html.indexOf('<section id="strip"'), html.indexOf('</section>', html.indexOf('<section id="strip"')));
  for (const id of ['st-mode', 'st-vfo', 'st-filter', 'st-nr', 'st-nb', 'st-pa', 'st-bat', 'dial', 'smeter', 's-fwd', 's-swr', 'sub-vfo', 'sub-step', 'sub-split'])
    assert.match(strip, new RegExp('id="' + id + '"'), id);
  for (const [id, sheet] of [['st-mode', 'mode'], ['st-vfo', 'freq'], ['st-filter', 'filter'], ['st-pa', 'power'], ['sub-step', 'freq']])
    assert.match(strip, new RegExp('id="' + id + '" aria-controls="sheet-' + sheet + '"'), id);
  assert.match(strip, /id="dial" class="scr" role="spinbutton" tabindex="0"/);
  assert.ok(html.indexOf('<script src="screen.js">') > html.indexOf('<script src="strip.js">') && html.indexOf('<script src="screen.js">') < html.indexOf('<script src="app.js">'));
  assert.match(html, /\n\.scr \{ display: none; \}/);   // a phone: none of it
  assert.match(html, /grid-template-areas: "dash dash dash" "side strip col" "side scope col";/);   // landscape: the screen in the middle
  assert.match(html, /\.scope-col \.scope \{ flex: 1 1 0; min-height: 0; display: grid; grid-template-rows: minmax\(0, 2fr\) minmax\(0, 3fr\);/);
  assert.match(html, /#strip\.tx \.sm-rx \{ display: none; \}\s+#strip\.tx \.sm-tx \{ display: flex; \}/);   // keyed: Forward and SWR in the S-meter's place
  assert.match(html, /and \(pointer: coarse\) \{\s+\.scr-status button, \.scr-sub button \{ min-height: 44px; \}/);
});
