// look-build-4: the page inside another program (Dashboard, tools/radio-connector/design.md "Pages of your own") and FT8
// and JS8 on a phone. What is drawn is measured by tools/layout-check.js (HELD, PHONE); here: the units, the waterfall's
// colours there, and the rules a change could drop without a word.
'use strict';
const test = require('node:test'), assert = require('node:assert'), fs = require('node:fs'), path = require('node:path');
const web = path.join(__dirname, '..'), html = fs.readFileSync(path.join(web, 'index.html'), 'utf8'), app = fs.readFileSync(path.join(web, 'app.js'), 'utf8');
const L = require('../lists.js'), Look = require('../look.js');

test('distances and heights are in the units of the program that holds the page, km and m without one', () => {
  const say = units => { global.document = { documentElement: { dataset: units === null ? {} : { units } } }; try { return [L.kmText({ km: 1174.2 }), L.far(3.2), L.high(250)]; } finally { delete global.document; } };
  assert.deepEqual(say(null), ['1,174 km', '3.2 km', '250 m']);
  assert.deepEqual(say('km ft nm'), ['1,174 km', '3.2 km', '820 ft']);
  assert.deepEqual(say('mi m nm'), ['729 mi', '2.0 mi', '250 m']);
  assert.deepEqual(say('nm'), ['634 nm', '1.7 nm', '250 m']);
  assert.equal(L.kmText(null), '');
});

function worn(look, colour) {
  const el = { dataset: look ? { look } : {} }, w = { localStorage: { getItem: k => (k === 'colour' ? colour : null), setItem() {} } };
  return Look.wear({ documentElement: el }, w);
}
test('inside another program Orange has the grey waterfall, as filled orange means caution there; its lines stay orange', () => {
  for (const [look, own, grey] of [['night', 'trim', 'night-grey'], ['day', 'day-orange', 'day-grey']]) {
    const fall = worn(look, 'orange').now().fall;
    assert.deepEqual(fall.ramp, Look.LOOKS[grey].fall.ramp);
    assert.equal(fall.tune, Look.LOOKS[own].fall.tune);
  }
  assert.deepEqual(worn(null, 'orange').now().fall, Look.LOOKS.trim.fall, 'by itself it is the orange one');
});

test('the holder\'s colours reach the frame too: Blue\'s own frame colours are only for the page by itself', () => {
  assert.match(Look.css(), /^:root\[data-look=night\]:not\(\[data-held\]\) \.frame \{/m);
  assert.match(html, /^:root\[data-held\]:not\(\[data-colour=orange\], \[data-colour=grey\], \[data-colour=grey-orange\]\) \{ --frame: var\(--sheet\); --key: var\(--fill\)/m);
});

test('inside another program: the key for the note on control is in the bar below, and the transmit key isn\'t red', () => {
  assert.match(html, /^:root\[data-held\] #app \.dash-top \{ display: none; \}/m);
  assert.doesNotMatch(html, /:root\[data-held\][^{]*#ctl \{/, 'no rule keeps the note on the page');
  assert.match(app, /page\.told\(\(\) => \{ const foot = document\.querySelector\('\.dash-foot'\), k = \$\('dash-ctl'\); if \(window\.PmrLook\.page\.held\(\) && foot/);
  assert.match(html, /:root\[data-held\] #app \.ptt-row #ptt\.on \{ background: var\(--ink\);/);
});

test('on a phone FT8 and JS8 have their own waterfall on top, not the wide one, and the distance takes only its width', () => {
  assert.match(html, /body:is\(\[data-view="digital\/ft8"\], \[data-view="digital\/js8"\]\) #app \.scope-col \{ display: none; \}/);
  assert.match(html, /#app :is\(#ft8, #js8\) > \.wfs \{ order: -1;/);
  assert.match(html, /\.ft8-act :is\(\.m-cols, \.dec\) \{ grid-template-columns: 3\.9em 2em minmax\(0, 1fr\) auto;/);
});
