'use strict';
// The note on control (app.js openNote, strip.js dock): with control and nothing wrong it takes no room, and "You have control" in the
// strip on top opens it with its keys; without control it shows by itself. No radio, no browser.
const test = require('node:test');
const assert = require('node:assert/strict');
const fs = require('node:fs');
const path = require('node:path');
const S = require('../strip.js');
const read = f => fs.readFileSync(path.join(__dirname, '..', f), 'utf8');
const app = read('app.js'), html = read('index.html');
const cut = (from, to) => { const a = app.indexOf(from), b = app.indexOf(to, a); assert.ok(a >= 0 && b > a, from); return app.slice(a, b + to.length); };

function page() {
  const on = new Set(), key = { attrs: {}, setAttribute(k, v) { this.attrs[k] = v; } };
  const document = { body: { classList: { toggle(c, v) { if (v) on.add(c); else on.delete(c); }, contains: c => on.has(c) } } };
  const run = new Function('S', 'document', '$', 'on', cut('  function openNote(on) {', '}\n') + cut("  $('dash-ctl').onclick = ", ';\n') + cut('    S.dock(document.body, on);', '\n'));
  return { on, key, show: control => run(S, document, () => key, control) };   // what enableControls does as control comes and goes
}
// what the style sheet does with it: hidden only while held and not opened
const hidden = p => p.on.has('held') && !p.on.has('ctl-open');

test('with control the note makes room; a tap on the strip opens it and puts it away', () => {
  const p = page();
  p.show(true); assert.ok(hidden(p));
  p.key.onclick(); assert.ok(!hidden(p)); assert.equal(p.key.attrs['aria-expanded'], 'true');
  p.show(true); assert.ok(!hidden(p), 'a change of the controls does not close it');
  p.key.onclick(); assert.ok(hidden(p)); assert.equal(p.key.attrs['aria-expanded'], 'false');
});
test('without control the note is there by itself, and comes back shut', () => {
  const p = page();
  p.show(false); assert.ok(!hidden(p) && !p.on.has('held'), 'before control');
  p.show(true); p.key.onclick(); p.show(false);
  assert.ok(!hidden(p) && !p.on.has('held') && !p.on.has('ctl-open'), 'control lost'); assert.equal(p.key.attrs['aria-expanded'], 'false');
  p.show(true); assert.ok(hidden(p), 'control again: no room taken');
});
test('the style sheet hides the note on that rule alone, on a phone too, and the key with it', () => {
  const rule = 'body.held:not(.ctl-open) #app #ctl { display: none; }';
  assert.equal(html.split(rule).length - 1, 2, 'one for a phone, one for wider');
  assert.match(html, /body:not\(\.held\) #dash-ctl \{ display: none; \}/);
  // inside another program the strip on top isn't shown: there the key is in the bar below (held-page.test.js)
  const ctl = html.slice(html.indexOf('<div id="ctl">'), html.indexOf('<p id="status"'));
  for (const id of ['ask', 'giveback', 'op-accept', 'op-refuse', 'op-takeback']) assert.ok(ctl.includes('id="' + id + '"'), id + ' is in the note');
});
