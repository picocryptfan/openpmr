'use strict';
// power-steps: the PMR-171's power as a step 1-20 on the link (1.6): STATE's last byte, STATE_SET bit 5
const test = require('node:test');
const assert = require('node:assert/strict');
const O = require('../oproto.js');

test('STATE carries the step at its end, and an old STATE has none', () => {
  const p = O.encodePayload(O.T.STATE, { rx_hz: 14074000, tx_hz: 14074000, mode: 7, flags: 0, filter_hz: 3000, power_dw: 0, power_step: 7 });
  assert.equal(p.length, 15);
  const m = O.decodePayload(O.T.STATE, p);
  assert.equal(m.power_step, 7);
  assert.equal(m.power_dw, 0);
  const old = O.encodePayload(O.T.STATE, { rx_hz: 14074000, tx_hz: 14074000, mode: 7, flags: 0, filter_hz: 3000, power_dw: 50 });
  assert.equal(old.length, 14);
  assert.equal(O.decodePayload(O.T.STATE, old).power_step, undefined);
  assert.equal(O.decodePayload(O.T.STATE, old).power_dw, 50);
});

test('steps-30: the step goes to 30 over the link, red above 25 (steps-usb)', () => {
  assert.equal(O.POWER_STEP_MAX, 30);
  assert.equal(O.powerStepRed(25), false);
  assert.equal(O.powerStepRed(26), true);
  assert.equal(O.powerStepRed(30), true);
  // steps-30-fix-4: the radio's own stock top (FM's top), 25 when an older radio sends none
  assert.equal(O.stepStock({ step_top: 30, step_fm_top: 20 }), 20);
  assert.equal(O.stepStock({}), 25);
  assert.equal(O.powerStepRed(21, O.stepStock({ step_top: 30, step_fm_top: 20 })), true);
  assert.equal(O.powerStepRed(25, O.stepStock({ step_top: 30, step_fm_top: 25 })), false);
  const p = O.encodePayload(O.T.STATE_SET, { mask: 0x20, power_step: 28 });
  assert.deepEqual(Array.from(p), [0x20, 28]);
  assert.equal(O.decodePayload(O.T.STATE_SET, p).power_step, 28);
});

test('powerWhy says why the step in use is over the one asked, and only then (review-364, medium 7)', () => {
  const why = O.powerWhy({ power_step: 1 }, { power_step: 14 });
  assert.match(why, /^Power step 14, not 1: .*tuner.*Low power/);
  assert.equal(O.powerWhy({ power_step: 14 }, { power_step: 14 }), null);
  assert.equal(O.powerWhy({ power_step: 30 }, { power_step: 25 }), null, 'held to the top, not raised');
  assert.equal(O.powerWhy({ rx_hz: 7074000 }, { power_step: 14 }), null, 'no step asked');
  assert.equal(O.powerWhy({ power_step: 1 }, { power_dw: 50 }), null, 'a radio not in steps');
  assert.equal(O.powerWhy(null, null), null);
});

test('the page says it on its status line, and drops the line once a step is taken as asked', () => {
  const app = require('node:fs').readFileSync(require('node:path').join(__dirname, '..', 'app.js'), 'utf8');
  const src = app.match(/ {2}let powerSaid = '';\n {2}function sayPower[^]*?\n {2}}\n/)[0];
  const status = { textContent: 'Connected.' };
  const sayPower = new Function('O', 'ui', 'say', src + 'return sayPower;')(O, { status }, t => { status.textContent = t; });
  sayPower({ rx_hz: 7074000 }, { power_step: 14 });
  sayPower({ power_step: 14 }, { power_step: 14 });
  assert.equal(status.textContent, 'Connected.');
  sayPower({ power_step: 1 }, { power_step: 14 });
  assert.match(status.textContent, /^Power step 14, not 1: /);
  sayPower({ power_step: 1 }, { power_step: 1 });
  assert.equal(status.textContent, 'Power step 1.');
  status.textContent = 'Not connected.';
  sayPower({ power_step: 2 }, { power_step: 2 });
  assert.equal(status.textContent, 'Not connected.');
  assert.match(app, /state = await session\.setState\(f\); showState\(\); sayPower\(f, state\);/);
  assert.match(app, /window\.pmrRig = \{[^}]*sayPower,/);
});

test('a step down the radio raises back sends "the lowest"; a typed step is kept as sent (review-364-2, low 3)', async () => {
  const app = require('node:fs').readFileSync(require('node:path').join(__dirname, '..', 'app.js'), 'utf8');
  const set = app.match(/ {2}let stepDown = 0;[^]*?\n {2}}\n/)[0];
  const box = app.match(/ {2}let arrows = false;[^]*?\n {2}};\n/)[0];
  const run = async (from, floor, to, inputType) => {
    const sent = [], ui = { power: { value: '', addEventListener(t, f) { this[t] = f; } } };
    const session = { setState: async f => { sent.push(f.power_step); return { mode: 1, power_step: Math.max(f.power_step, floor) }; } };
    new Function('O', 'ui', 'session', 'state', 'control', 'showState', 'sayPower', 'say',
      'let wanted = null, busy = false, powerSteps = true;' + set + box)(O, ui, session, { mode: 1, power_step: from }, () => true, () => {}, () => {}, assert.fail);
    ui.power.value = String(to);
    ui.power.input({ inputType });
    ui.power.onchange();
    await new Promise(r => setTimeout(r, 5));
    return sent;
  };
  assert.deepEqual(await run(14, 14, 13, undefined), [13, 1], 'the arrows, at the lowest');
  assert.deepEqual(await run(14, 14, 13, 'insertReplacementText'), [13, 1]);
  assert.deepEqual(await run(14, 14, 13, 'insertText'), [13], 'typed: kept as sent');
  assert.deepEqual(await run(14, 14, 13, 'deleteContentBackward'), [13]);
  assert.deepEqual(await run(16, 14, 15, undefined), [15], 'above the lowest: one step');
  assert.deepEqual(await run(5, 0, 4, undefined), [4], 'no lowest on this band');
  assert.deepEqual(await run(14, 14, 15, undefined), [15], 'up');
  // fix-364d (review-364-3, low 4): presses quicker than the radio answers, each [step, inputType, or null for a program's], 5 ms apart
  const quick = async (from, floor, presses) => {
    const sent = [], ui = { power: { value: '', addEventListener(t, f) { this[t] = f; } } };
    const session = { setState: async f => { sent.push(f.power_step); await new Promise(r => setTimeout(r, 60)); return { mode: 1, power_step: Math.max(f.power_step, floor) }; } };
    const set2 = new Function('O', 'ui', 'session', 'state', 'control', 'showState', 'sayPower', 'say',
      'let wanted = null, busy = false, powerSteps = true;' + set + box + 'return setState;')(O, ui, session, { mode: 1, power_step: from }, () => true, () => {}, () => {}, assert.fail);
    for (const [step, inputType] of presses) {
      if (inputType === null) set2({ power_step: step });
      else { ui.power.value = String(step); ui.power.input({ inputType }); ui.power.onchange(); }
      await new Promise(r => setTimeout(r, 5));
    }
    await new Promise(r => setTimeout(r, 400));
    return sent;
  };
  assert.deepEqual(await quick(14, 14, [[13], [12], [11]]), [13, 11, 1], 'three quick presses: the lowest');
  assert.deepEqual(await quick(16, 14, [[15], [14], [13]]), [15, 13, 1], 'down to the lowest and past it');
  assert.deepEqual(await quick(20, 14, [[19], [18], [17]]), [19, 17], 'above the lowest: the last step');
  assert.deepEqual(await quick(14, 14, [[13], [12], [11, 'insertText']]), [13, 11], 'then typed: kept as sent');
  assert.deepEqual(await quick(14, 14, [[13], [12], [11, null]]), [13, 11], 'then a program: kept as sent');
  assert.deepEqual(await run(8, 14, 9, undefined), [9], 'up, from a step shown before the band moved: not a step down');
});

test('STATE_SET bit 5 sends the step as one byte', () => {
  const p = O.encodePayload(O.T.STATE_SET, { mask: 0x20, power_step: 12 });
  assert.deepEqual(Array.from(p), [0x20, 12]);
  assert.equal(O.decodePayload(O.T.STATE_SET, p).power_step, 12);
  assert.equal(O.VERSION.minor, 6);
});
