'use strict';
// The tuning tape (web/tape.js): its marks, its flag in and out of view, and that every hand on it goes through the app's own calls.
const test = require('node:test'), assert = require('node:assert/strict');
const T = require('../tape.js');

test('the marks: 1, 2 or 5 steps, never closer than asked, five short to a long', () => {
  for (const [wide, w] of [[48000, 850], [24000, 600], [3000, 390], [192000, 1600]]) {
    const big = T.stepFor(wide, w, 110); assert.match(String(big), /^[125]0+$/); assert.ok(big / wide * w >= 110, big + ' over ' + wide);
    const m = T.marks(14090000, 14090000 + wide, big); assert.ok(m.every(([hz, long]) => (Math.round(hz) % big === 0) === long)); assert.ok(m.length <= 5 * (w / 110) + 6);
  }
  assert.equal(T.label(14095000, 5000), '14.095'); assert.equal(T.label(14095200, 200), '14.0952'); assert.equal(T.kilo(14103000), '103.00'); assert.equal(T.kilo(7074250), '74.25');
});

test('in view the pointer stands on the dial\'s line, right to the edges, and only the body is kept inside', () => {
  for (const x of [0, 3, 90, 400, 795, 800]) {
    const f = T.flag(x, 800, 80, 60); assert.equal(f.side, 0); assert.equal(f.at, x, 'the pointer is the line');
    assert.ok(f.left >= 60 && f.left + 80 <= 740, 'the body between the keys at ' + x);
  }
  assert.equal(T.flag(400, 800, 80, 60).left, 360, 'over its line where there is room');
});

// a tape of made-up parts: what was drawn and what was asked of the app
function tape(view, may = true) {
  const asked = [], said = [], part = () => ({ hidden: true, disabled: true, dataset: {}, offsetWidth: 60, set textContent(t) { this.t = t; }, get textContent() { return this.t; } });
  const on = {}, g = new Proxy({}, { get: (o, k) => (k === 'measureText' ? () => ({ width: 50 }) : k === 'fillText' ? t => said.push(t) : () => {}), set: () => true });
  const cv = { clientWidth: 800, clientHeight: 48, getContext: () => g, setAttribute() {}, setPointerCapture() {}, getBoundingClientRect: () => ({ left: 0 }), addEventListener: (n, f) => { on[n] = f; } };
  const parts = { canvas: cv, '.t-down': part(), '.t-up': part(), '.t-back': part() }, was = globalThis.getComputedStyle;
  globalThis.getComputedStyle = () => ({ getPropertyValue: () => '#000000', fontFamily: 'x' });
  const call = n => (...a) => asked.push([n, ...a]);
  const t = new T.Tape({ querySelector: s => parts[s], ownerDocument: { hidden: false } }, { view: () => view, may: () => may, step: () => '1 kHz', drag: call('drag'), tap: call('tap'), tune: call('tune'), home: call('home') });
  t.draw(); if (was) globalThis.getComputedStyle = was;
  const ev = (n, o) => on[n](Object.assign({ button: 0, pointerId: 1, preventDefault() {}, stopPropagation() {} }, o));
  return { t, parts, asked, said, ev };
}
const viewAt = (centre, dial) => ({ dial, wide: 20000, x: hz => 400 + (hz - centre) / 25, hz: x => centre + (x - 400) * 25 });

test('off the view the flag goes and a key at that end shows the way back', () => {
  let p = tape(viewAt(14120000, 14103000)); assert.equal(p.parts['.t-back'].hidden, false); assert.equal(p.parts['.t-back'].t, '‹ 103.00'); assert.equal(p.parts['.t-back'].dataset.side, 'left');
  assert.ok(!p.said.includes('103.00'), 'never drawn beside other frequencies');
  p = tape(viewAt(14080000, 14103000)); assert.equal(p.parts['.t-back'].t, '103.00 ›'); assert.equal(p.parts['.t-back'].dataset.side, 'right');
  p = tape(viewAt(14100000, 14103000)); assert.equal(p.parts['.t-back'].hidden, true); assert.ok(p.said.includes('103.00'));
});

test('a view that comes late is drawn by the tick, and one that stays is not drawn again', () => {
  const v = viewAt(14100000, NaN), p = tape(v); assert.deepEqual(p.said, [], 'nothing to show yet');
  globalThis.getComputedStyle = () => ({ getPropertyValue: () => '#000000', fontFamily: 'x' });
  p.t.tick(); assert.deepEqual(p.said, []); v.dial = 14103000; p.t.tick(); assert.ok(p.said.includes('103.00')); const n = p.said.length;
  p.t.tick(); assert.equal(p.said.length, n, 'nothing changed, nothing drawn'); v.dial = 14104000; p.t.tick(); assert.ok(p.said.includes('104.00'));
  delete globalThis.getComputedStyle;
});

test('drag, tap, wheel and keys ask the app and nothing else; without control the step keys are off', () => {
  const p = tape(viewAt(14100000, 14103000));
  p.ev('pointerdown', { clientX: 100 }); p.ev('pointermove', { clientX: 103 }); assert.deepEqual(p.asked, [], 'a shaky finger is no drag');
  p.ev('pointermove', { clientX: 140 }); p.ev('pointerup', { clientX: 140 }); assert.deepEqual(p.asked.splice(0), [['drag', -1000, false], ['drag', -1000, true]], 'the frequency goes along with the finger');
  p.ev('pointerdown', { clientX: 500 }); p.ev('pointerup', { clientX: 501 }); assert.deepEqual(p.asked.splice(0), [['tap', 501]]);
  p.ev('pointerdown', { clientX: 500 }); p.ev('pointercancel', { clientX: 500 }); assert.deepEqual(p.asked.splice(0), [], 'a press the system took away tunes nothing');
  p.ev('wheel', { deltaY: -3 }); p.ev('keydown', { key: 'ArrowLeft' }); p.ev('keydown', { key: 'PageUp' }); p.ev('keydown', { key: ' ' }); p.parts['.t-up'].onclick();
  assert.deepEqual(p.asked.splice(0), [['tune', 1], ['tune', -1], ['tune', 10], ['tune', 1]]);
  p.parts['.t-back'].onclick(); assert.deepEqual(p.asked, [['home']]);
  const q = tape(viewAt(14100000, 14103000), false); assert.ok(q.parts['.t-up'].disabled && q.parts['.t-down'].disabled); assert.ok(!p.parts['.t-up'].disabled);
});
