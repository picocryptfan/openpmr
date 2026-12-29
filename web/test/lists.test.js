'use strict';
// lists.js: the way to a grid, a list whose new lines come on top, Compact and the strip that grows; and on the FT8 page,
// that a tap on the strip's key never sets a tone and a tap on its picture never changes its height. No radio, no browser.
const test = require('node:test');
const assert = require('node:assert/strict');
const fs = require('node:fs');
const path = require('node:path');
const vm = require('node:vm');
const L = require('../lists.js');
const html = fs.readFileSync(path.join(__dirname, '..', 'index.html'), 'utf8');

test('how far away a grid is, and which way to turn', () => {
  const say = (a, b) => { const w = L.way(a, b); return w && [L.kmText(w), L.degText(w)]; };
  // by hand: one degree of latitude is 6371 x pi / 180 = 111.2 km; JJ00 and JJ01 are one apart, due north
  assert.deepEqual(say('JJ00', 'JJ01'), ['111 km', '000°']);
  assert.deepEqual(say('JJ01', 'JJ00'), ['111 km', '180°']);
  assert.equal(say('JJ00', 'JJ10')[0], '222 km'); assert.equal(say('JJ00', 'JJ10')[1], '090°');
  assert.equal(say('JJ10', 'JJ00')[1], '270°');
  assert.equal(say('JJ00', 'AJ00')[0], '19,904 km', 'over the pole: both half a degree north, 179 degrees apart');
  assert.deepEqual(say('FN00', 'fn00'), ['0 km', ''], 'the same grid: no direction');
  assert.ok(Math.abs(L.way('CN78', 'CN78io').km) < 30, 'six characters are inside their four');
  for (const bad of ['', null, 'RR73X', 'SA00', '73', 'AB1C']) assert.equal(L.way('FN00', bad), null, String(bad));
  assert.equal(L.kmText(null) + L.degText(null), '');
});

function listOf(h) {   // a list of lines h px high, laid out as a browser would
  const list = { scrollTop: 0, children: [], set textContent(t) { this.children = []; }, add(k) { this.children.push({ dataset: { k }, get offsetTop() { return list.children.indexOf(this) * h; }, offsetHeight: h }); } };
  return list;
}
test('new lines on top: at the top you see them, scrolled down your line stays under your eye', () => {
  const list = listOf(27), put = keys => L.fill(list, l => keys.forEach(k => l.add(k)));
  put(['c', 'b', 'a']); assert.equal(list.scrollTop, 0);
  put(['d', 'c', 'b', 'a']); assert.equal(list.scrollTop, 0, 'at the top it stays there');
  list.scrollTop = 27 * 2 + 5;   // 5 px into b
  put(['g', 'f', 'e', 'd', 'c', 'b', 'a']);
  assert.equal(list.scrollTop, 27 * 5 + 5, 'still 5 px into b');
  put(['z']); assert.equal(list.scrollTop, 0, 'its line gone: back to the top');
});
test('a finger on the list: the line it went down on is still there when it lifts', async () => {
  const list = listOf(27), put = keys => L.fill(list, l => keys.forEach(k => l.add(k))), keys = () => list.children.map(c => c.dataset.k).join('');
  L.hold(list); put(['b', 'a']);
  list.onpointerdown(); put(['c', 'b', 'a']); put(['d', 'c', 'b', 'a']);
  assert.equal(keys(), 'ba', 'nothing moves under the finger');
  list.onpointerup(); assert.equal(keys(), 'ba', 'nor before the click is done');
  await new Promise(r => setTimeout(r, 5));
  assert.equal(keys(), 'dcba', 'then the newest');
});

function page() {
  const make = (id, data) => { const e = { id, dataset: data || {}, attrs: {}, style: {}, children: [], span: { textContent: '' }, setAttribute(k, v) { this.attrs[k] = v; }, querySelector() { return this.span; } }; return e; };
  const els = { 'ft8-wf': make('ft8-wf'), 'js8-wf': make('js8-wf') }; for (const e of Object.values(els)) e.fall = { o: { speed: 5 } };
  const keys = ['ft8-wf', 'js8-wf'].map(f => make('', { for: f })), compact = [make('ft8-compact'), make('js8-compact')], kept = {};
  const doc = { documentElement: { dataset: {} }, getElementById: id => els[id], querySelectorAll: q => (q === '.wf-key' ? keys : q === '.compact-key' ? compact : []) };
  const win = { localStorage: { getItem: k => (k in kept ? kept[k] : null), setItem(k, v) { kept[k] = v; } } };
  return { doc, win, els, keys, compact, kept, root: doc.documentElement.dataset };
}
test('the strip grows with its key on every page, twice as fast; another tap puts it back; both choices are kept', () => {
  const p = page(); L.wire(p.doc, p.win);
  assert.deepEqual([p.root.strip, p.root.compact, p.keys[0].span.textContent], ['short', 'off', 'Taller']);
  p.keys[0].onclick();
  assert.deepEqual([p.root.strip, p.els['ft8-wf'].fall.o.speed, p.els['js8-wf'].fall.o.speed, p.keys[1].span.textContent], ['tall', 10, 10, 'Shorter']);
  p.compact[1].onclick();
  assert.deepEqual([p.root.compact, p.compact[0].attrs['aria-pressed']], ['on', 'true'], 'one Compact for both pages');
  const again = page(); again.win.localStorage = p.win.localStorage; L.wire(again.doc, again.win);
  assert.deepEqual([again.root.strip, again.root.compact], ['tall', 'on'], 'remembered');
  again.keys[1].onclick();
  assert.deepEqual([again.root.strip, again.els['js8-wf'].fall.o.speed], ['short', 5]);
});
test('three times as tall: the picture, by the style sheet', () => {
  const px = m => +m * 16, short = px(/--strip: ([\d.]+)rem;/.exec(html)[1]), tall = px(/\[data-strip=tall\] \{ --strip: min\(([\d.]+)rem/.exec(html)[1]), scale = px(/"scale key" ([\d.]+)rem/.exec(html)[1]);
  assert.equal((tall - scale) / (short - scale), 3);
});

test('the key and the picture are apart: neither lies in or over the other, and each does only its own', () => {
  const strips = [...html.matchAll(/<section class="[^"]*\bwfs\b[^]*?<\/section>/g)].map(m => m[0]);
  assert.deepEqual(strips.map(s => /<canvas id="([^"]+)"/.exec(s)[1]).sort(), ['cwd-wf', 'ft8-wf', 'js8-wf', 'pic-wf', 'txt-wf']);
  for (const s of strips) {
    const id = /<canvas id="([^"]+)"/.exec(s)[1];
    const box = /<div class="wf-in">([^]*?)<\/div>\s*<button type="button" class="wf-key" data-for="([^"]+)"/.exec(s);
    assert.ok(box, id + ': the picture\'s box ends before the key'); assert.equal(box[2], id, 'the key is that picture\'s'); assert.ok(!/<button/.test(box[1]), id);
  }
  assert.match(html, /\.wfs \{[^}]*grid-template: "scale key" [^}]*"fall key"/, 'a place each in the grid');
  assert.match(html, /\.wfs \.wf-key \{ grid-area: key;/); assert.match(html, /\.wf-in \{ grid-area: fall;[^}]*overflow: hidden/);
  const key = html.match(/^\.wfs \.wf-key \{[^}]*\}/m)[0]; assert.ok(!/position|margin: -|z-index/.test(key), 'the key is not laid over anything');
  // lists.js knows no tone, and the pages' tap handlers know no height
  const src = f => fs.readFileSync(path.join(__dirname, '..', f), 'utf8');
  assert.ok(!/-hz'|rxHz|hzAt|-mk/.test(src('lists.js')));
  for (const f of ['ft8-ui.js', 'js8-ui.js']) assert.ok(!/wf-key|data-?[sS]trip|flip\('tall'\)|pmr\.strip/.test(src(f)), f);
});

test('FT8: Taller leaves both tones; a tap on the picture sets RX and leaves the height', async () => {
  const p = page(), byId = {};
  const el = id => { const e = { id, dataset: {}, style: {}, attrs: {}, children: [], value: '', className: '', append(...c) { this.children.push(...c); }, setAttribute(k, v) { this.attrs[k] = v; }, getAttribute(k) { return this.attrs[k]; }, getBoundingClientRect: () => ({ left: 0, width: 300 }) }; e.classList = { toggle() {}, contains: () => false }; return e; };
  const doc = { getElementById: id => byId[id] || (byId[id] = el(id)), createElement: el, documentElement: p.doc.documentElement, querySelectorAll: p.doc.querySelectorAll };
  doc.getElementById('ft8-hz').value = '1500';
  const window = { Oproto: require('../oproto.js'), OprotoFt8: require('../ft8.js'), localStorage: p.win.localStorage, location: { hash: '' }, pmrTxStop: { source() {}, report() {}, also() {} } };
  window.document = doc;
  const ctx = vm.createContext({ window, document: doc, setTimeout, clearTimeout });
  for (const f of ['lists.js', 'ft8-ui.js']) vm.runInContext(fs.readFileSync(path.join(__dirname, '..', f), 'utf8'), ctx);
  const $ = doc.getElementById, tones = () => [$('ft8-offsets').textContent, $('ft8-hz').value], before = tones();
  p.keys[0].onclick();
  assert.equal(p.root.strip, 'tall'); assert.deepEqual(tones(), before, 'the key moved no tone');
  $('ft8-wf').onclick({ clientX: 60 });
  assert.equal($('ft8-offsets').textContent, 'RX 600 Hz, TX 1500 Hz'); assert.equal(p.root.strip, 'tall', 'the picture moved no height');
  p.keys[0].onclick();
  assert.equal(p.root.strip, 'short'); assert.equal($('ft8-offsets').textContent, 'RX 600 Hz, TX 1500 Hz');
});

test('a phone keeps the strip on top: its own rule shows the strip the older rule hides', () => {
  const phone = html.slice(html.lastIndexOf('grid-template: "dash" 3rem "side" auto'));
  assert.match(phone.slice(0, 900), /#app \.dash-top, #app \.dash-top > :is\(\.dash-name, \.dash-state\) \{ display: flex; \}/);
});

test('every key of the bars has its picture, and the rules beside the pages\' old grids are still there', () => {
  const N = require('../nav.js');
  for (const t of N.BAR) assert.ok(N.PICS[t.name], t.name);
  for (const t of N.PHONE_TABS) assert.ok(N.PICS[N.PHONE_PICS[t.name]], t.name);
  assert.match(html, /^#rxctl \.lab, #rxa \.lab \{ display: grid;/m); assert.match(html, /^\.wspr-now \{/m);
});
