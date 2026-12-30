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
  el('strip'); el('dial');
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
  // a typed digit opens the number pad with it
  let typed = null; p.win.pmrKeys = { type: ch => { typed = ch; } };
  p.fire('dial', 'keydown', { key: '7' }); assert.equal(typed, '7');
  // the step's change picks its digit
  p.els.step.value = '10'; p.fire('step', 'change'); assert.equal(w.sel(), 1);
});

test('without control the dial tunes nothing and says so to a screen reader', () => {
  const p = fakePage(false), w = C.wire(p.doc, p.win, p.strip);
  w.state({ rx_hz: 7074000, flags: 0 });
  p.fire('dial', 'wheel', { target: p.digit(3), deltaY: -1 });
  p.fire('dial', 'keydown', { key: 'ArrowUp' }); p.fire('dial', 'keydown', { key: '7' });
  assert.deepEqual(p.sent, []);
  assert.equal(p.els.dial.attrs['aria-disabled'], 'true');
});

test('the page: one frequency and one S-meter in the head, at every width, and no older copy of either', () => {
  const html = require('node:fs').readFileSync(require('node:path').join(__dirname, '..', 'index.html'), 'utf8');
  const strip = html.slice(html.indexOf('<section id="strip"'), html.indexOf('</section>', html.indexOf('<section id="strip"')));
  for (const id of ['dial', 'smeter', 's-units', 's-dbm', 's-fwd', 's-swr', 'fk-bat', 'fk-pa']) assert.ok(strip.includes('id="' + id + '"'), id);
  assert.doesNotMatch(html, /id="(m-(sig|fwd|swr|bat|pa|bar)|freq|st-bat|menu|face|nav-list)"|strip-meters|scr-status/);
});
