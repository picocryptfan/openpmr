'use strict';
// watts-fix: Power in watts from a settings file of a build that still had the Low power row (test.13, test.14, batch 11).
// On a band not measured that build keyed the power step, which the file has not; here the figure is keyed as watts, so a
// restore takes it only where it is less than the watts in use.
const test = require('node:test');
const assert = require('node:assert/strict');
const S = require('../settings.js');

const WATTS = 0x4000 + 989, LOW = 0x4000 + 996;
const words = v => v ? (v / 10).toFixed(1) + ' W' : 'steps';
function radio(now) {
  const st = new S.Settings();
  st.items = [{ kind: 0, item: 53251, parent: 0, label: 'TX' },
    { item: WATTS, parent: 53251, kind: 2, label: 'Power in watts', tx: true, desc: { unit: '', step: 5, help: '' }, value: { item: WATTS, min: 0, max: 500, value: now, text: words(now) } }];
  st.byId = new Map(st.items.map(i => [i.item, i]));
  return st;
}
function plan(now, saved, old) {
  const list = [{ item: WATTS, label: 'TX / Power in watts', value: saved, text: words(saved) }];
  if (old) list.unshift({ item: LOW, label: 'TX / Low power', value: 0, text: 'off' });
  const p = radio(now).plan(list);
  assert.equal(p.moved.length, 0, 'the row has not moved');
  assert.equal(S.leftOut(p), p.older.length ? ' Left out: Power in watts. The file was saved by an older version; set it by hand.' : '');
  return [p.changes.map(c => c.value), p.older.length];
}

test('an older build\'s watts are restored only where they are less than the watts in use', () => {
  assert.deepEqual(plan(0, 100, true), [[], 1], 'steps in use: left out, and said');
  assert.deepEqual(plan(50, 100, true), [[], 1], '5 W in use, 10 W saved: left out');
  assert.deepEqual(plan(200, 100, true), [[100], 0], '20 W in use, 10 W saved: restored');
  assert.deepEqual(plan(100, 100, true), [[], 0], 'the same: nothing to do, nothing to say');
  assert.deepEqual(plan(100, 0, true), [[0], 0], 'steps saved: restored, the step under the watts');
  assert.deepEqual(plan(0, 100, false), [[100], 0], 'this version\'s own file: restored');
});
