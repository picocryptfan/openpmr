// FT8's lists by keyboard (lists.js, ft8-ui.js): a list drawn again keeps the focus, as Space on the page itself keys PTT;
// the list is one stop of Tab, its lines are reached by the arrows, and the dial stays; a held Enter sends once.
// The page in a real browser: tools/layout-check.js, LISTKEYS. Run: node --test web/test/list-keys.test.js
'use strict';
const test = require('node:test');
const assert = require('node:assert/strict');
const fs = require('node:fs'), path = require('node:path');
const L = require('../lists.js');
const T = require('../txstop.js');

const doc = { activeElement: null };
const BODY = { tagName: 'BODY' };
function list() {
  const l = { tagName: 'OL', children: [], scrollTop: 0, tabIndex: undefined, hasAttribute: a => a === 'tabindex' && l.tabIndex !== undefined,
    contains: x => x === l || l.children.some(c => c.contains(x)), focus() { doc.activeElement = l; }, querySelectorAll: () => l.children.map(c => c.b) };
  // as a browser does it: what had the focus and is taken off the page leaves the focus to the page
  Object.defineProperty(l, 'textContent', { set() { if (l.children.some(c => c.contains(doc.activeElement))) doc.activeElement = BODY; l.children = []; } });
  return l;
}
const line = (l, k, on) => { const b = { tagName: 'BUTTON', k, classList: { contains: c => c === 'on' && !!on }, matches: () => true, focus() { doc.activeElement = b; } };
  l.children.push({ b, dataset: { k }, offsetTop: 0, offsetHeight: 10, contains: x => x === b, querySelector: () => b, scrollIntoView() { l.seen = k; } }); };
const draw = (...ks) => l => ks.forEach(k => line(l, k));
const key = (k, more) => Object.assign({ key: k, used: 0, stopped: 0, preventDefault() { this.used++; }, stopPropagation() { this.stopped++; } }, more);
const withDoc = f => { globalThis.document = doc; doc.activeElement = BODY; try { f(); } finally { delete globalThis.document; } };

test('new lines and a pick draw the list again: the focus stays on its line, and Space there never keys PTT', () => withDoc(() => {
  const l = list(); L.rove(l); L.fill(l, draw('a', 'b', 'c'));
  l.children[1].b.focus();
  L.fill(l, draw('new', 'a', 'b', 'c'));
  assert.equal(doc.activeElement, l.children[2].b, 'the same line, in its new place'); assert.equal(l.seen, 'b', 'and in view');
  assert.equal(T.spaceKeys(doc.activeElement), false);
  L.fill(l, draw('new', 'a'));
  assert.equal(doc.activeElement, l, 'the line is gone: the list has the focus, not the page');
  assert.equal(T.spaceKeys(doc.activeElement), false);
  doc.activeElement = BODY; L.fill(l, draw('a', 'b'));
  assert.equal(doc.activeElement, BODY, 'a list nobody is on takes no focus');
}));

test('one stop of Tab: the picked line, or the line you are on; the arrows go through the lines and never tune', () => withDoc(() => {
  const l = list(), stops = () => l.children.filter(c => c.b.tabIndex === 0).map(c => c.b.k); L.rove(l);
  L.fill(l, x => { line(x, 'a'); line(x, 'b', true); line(x, 'c'); });
  assert.deepEqual(stops(), ['b']);
  l.children[1].b.focus();
  const press = (k, m) => { const e = key(k, m); l.onkeydown(e); return e; };
  let e = press('ArrowDown'); assert.equal(doc.activeElement.k, 'c'); assert.deepEqual([e.used, e.stopped], [1, 1], 'app.js would tune the dial with it'); assert.deepEqual(stops(), ['c']);
  e = press('ArrowDown'); assert.equal(doc.activeElement.k, 'c'); assert.equal(e.stopped, 1, 'at the foot too');
  press('Home'); assert.equal(doc.activeElement.k, 'a'); press('End'); assert.equal(doc.activeElement.k, 'c');
  for (const k of ['Enter', ' ', 'Escape', 'Tab', 'm']) assert.equal(press(k).stopped, 0, k + ' is not the list\'s');
  assert.equal(press('ArrowUp', { ctrlKey: true }).used, 0);
}));

test('a held Enter presses a key that sends once', () => {
  const b = {}; L.once(b);
  const first = key('Enter'), held = key('Enter', { repeat: true });
  b.onkeydown(first); b.onkeydown(held);
  assert.deepEqual([first.used, held.used], [0, 1]);
  const ui = fs.readFileSync(path.join(__dirname, '../ft8-ui.js'), 'utf8');
  assert.match(ui, /for \(const id of \['ft8-enable', 'ft8-now-1', 'ft8-now-2', 'ft8-now-3', 'ft8-now-4', 'ft8-now-5', 'ft8-now-6'\]\) L\(\)\.once/);
});
