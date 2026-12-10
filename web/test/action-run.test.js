'use strict';
// link-fix: an action row the radio asks about first (Import channels) runs only on a confirmed second step.
const test = require('node:test');
const assert = require('node:assert/strict');
const O = require('../oproto.js');
const S = require('../settings.js');
function fake(replies) {
  const sent = [];
  return { sent, request: async (type, body) => { sent.push([type, body]); return replies.shift(); } };
}
function settingsWith(item) { const s = Object.create(S.Settings.prototype); s.byId = new Map([[item.item, item]]); return s; }
test('asked: confirmed runs on a second step, the question shown', async () => {
  const st = settingsWith({ item: 4105, kind: 5, label: 'Import channels' });
  const sess = fake([{ item: 4105, flags: O.SF.ASK, text: 'Replaces every channel stored' }, { item: 4105, flags: 0, text: 'Done' }]);
  const asked = [];
  const i = await st.run(sess, 4105, async t => { asked.push(t); return true; });
  assert.deepEqual(asked, ['Replaces every channel stored']);
  assert.equal(sess.sent.length, 2);
  for (const [type, body] of sess.sent) { assert.equal(type, O.T.SET_STEP); assert.deepEqual(body, { item: 4105, steps: 1 }); }
  assert.equal(i.value.text, 'Done');
});
test('asked: not confirmed sends nothing more', async () => {
  const st = settingsWith({ item: 4105, kind: 5, label: 'Import channels' });
  const sess = fake([{ item: 4105, flags: O.SF.ASK, text: 'Replaces every channel stored' }]);
  assert.equal(await st.run(sess, 4105, async () => false), null);
  assert.equal(sess.sent.length, 1);
});
test('not asked: one step, no question', async () => {
  const st = settingsWith({ item: 7, kind: 5, label: 'Other' });
  const sess = fake([{ item: 7, flags: 0, text: '' }]);
  let asked = 0;
  await st.run(sess, 7, async () => { asked++; return true; });
  assert.equal(asked, 0);
  assert.equal(sess.sent.length, 1);
});
