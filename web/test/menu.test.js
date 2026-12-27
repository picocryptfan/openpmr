'use strict';
// dash-menu (docs/app-dashboard.md § 3, § 5, § 8 job 4): the menu's tiles, its keys, the popups' keys, Radio as the way
// back, pages under the bar, and the menu opened and closed on a stand-in page. No radio, no browser.
const test = require('node:test');
const assert = require('node:assert/strict');
const fs = require('node:fs'), path = require('node:path');
const N = require('../nav.js');
const M = require('../menu.js');
const html = fs.readFileSync(path.join(__dirname, '..', 'index.html'), 'utf8');
const ctx = o => Object.assign({ menu: false, popup: false, keyed: false, field: false, control: false, current: N.HOME }, o);

test('the tiles: the launcher\'s 12 and WSPR, four across, each an existing view, every group of the side list reached', () => {
  assert.deepEqual(M.TILES.map(t => t.name), ['FT8 and FT4', 'JS8', 'Text modes', 'CW', 'Pictures', 'Spots', 'Satellites', 'Channels', 'Log', 'WSPR',
    'Settings', 'Radio', 'SWR sweep']);
  assert.equal(M.COLS, 4);
  assert.equal(M.TILES.length, 13);
  for (const t of M.TILES) assert.equal(N.parse(t.addr), t.addr, t.name);
  assert.deepEqual([...new Set(M.TILES.map(t => N.view(t.addr).group))].sort(), N.GROUPS.map(g => g.id).sort());
  // each digital page has its own tile, not only a tab on another page
  for (const v of N.VIEWS.filter(x => x.group === 'digital')) assert.ok(M.TILES.some(x => x.addr === v.addr), 'no tile: ' + v.addr);
  // every view is a dashboard in the bar, a tile, or in the tabs of a group a tile or a dashboard opens
  const reach = new Set(M.TILES.map(t => t.addr).concat(N.DASH_TABS.map(t => t.addr)));
  for (const a of [...reach]) for (const v of N.viewsOfTab(N.tabOf(N.view(a).group))) reach.add(v.addr);
  for (const v of N.VIEWS) assert.ok(reach.has(v.addr), v.addr);
});

test('closed: F9 or Enter opens the menu, Enter on a button or link stays the button\'s, keys in a field stay the field\'s', () => {
  assert.deepEqual(M.keyAction('F9', ctx()), { act: 'open' });
  assert.deepEqual(M.keyAction('Enter', ctx()), { act: 'open' });
  assert.equal(M.keyAction('Enter', ctx({ control: true })), null);
  for (const k of ['F9', 'Enter', '1', 'F1', 'Escape', '[']) assert.equal(M.keyAction(k, ctx({ field: true })), null, k);
  for (const k of ['ArrowUp', 'ArrowLeft', ' ', 'm', 'f', 'F2', 'F8']) assert.equal(M.keyAction(k, ctx()), null, k);   // app.js's, or not built
});

test('open: 1-9 open a tile, the arrows move, Enter or F9 opens the selected tile, Esc or F10 closes, but Esc while keyed unkeys', () => {
  const o = ctx({ menu: true });
  for (let i = 1; i <= 9; i++) assert.deepEqual(M.keyAction(String(i), o), { act: 'tile', arg: i - 1 });
  assert.equal(M.keyAction('0', o), null);
  assert.deepEqual(M.keyAction('ArrowDown', o), { act: 'move', arg: 'ArrowDown' });
  assert.deepEqual(M.keyAction('Enter', o), { act: 'pick' });
  assert.deepEqual(M.keyAction('F9', o), { act: 'pick' });
  assert.equal(M.keyAction('Enter', ctx({ menu: true, control: true })), null, 'Enter on a tile is the tile\'s own click');
  assert.deepEqual(M.keyAction('Escape', o), { act: 'close' });
  assert.deepEqual(M.keyAction('F10', o), { act: 'close' });
  assert.equal(M.keyAction('Escape', ctx({ menu: true, keyed: true })), null);
  assert.equal(M.keyAction(' ', o), null, 'Space stays Hold to transmit');
  // 4 by 3: across, down, and never past an edge
  assert.equal(M.move(0, 'ArrowRight'), 1); assert.equal(M.move(1, 'ArrowLeft'), 0); assert.equal(M.move(0, 'ArrowLeft'), 0);
  assert.equal(M.move(1, 'ArrowDown'), 5); assert.equal(M.move(9, 'ArrowDown'), 9); assert.equal(M.move(5, 'ArrowUp'), 1);
  assert.equal(M.move(2, 'ArrowUp'), 2); assert.equal(M.move(12, 'ArrowRight'), 12);
});

test('the popups: F1 Power, F3 Filter, F6 Mode, each one of strip.js\'s sheets; digits type into the dial', () => {
  const S = require('../strip.js');
  assert.deepEqual(M.keyAction('F1', ctx()), { act: 'popup', arg: 'power' });
  assert.deepEqual(M.keyAction('F3', ctx()), { act: 'popup', arg: 'filter' });
  assert.deepEqual(M.keyAction('F6', ctx()), { act: 'popup', arg: 'mode' });
  for (const n of Object.values(M.POPUP_KEYS)) assert.ok(S.SHEETS.includes(n), n);
  for (const k of ['0', '7', '.']) assert.deepEqual(M.keyAction(k, ctx()), { act: 'digit', arg: k });
});

test('Radio is the way back: Esc goes to Radio after transmit and popups, and [ ] step through the dashboards', () => {
  assert.deepEqual(M.keyAction('Escape', ctx({ current: 'settings/radio' })), { act: 'go', arg: N.HOME });
  assert.equal(M.keyAction('Escape', ctx({ current: 'settings/radio', keyed: true })), null, 'stops transmitting first (app.js)');
  assert.equal(M.keyAction('Escape', ctx({ current: 'digital/ft8', popup: true })), null, 'closes the popup first (strip.js)');
  assert.equal(M.keyAction('Escape', ctx()), null, 'on Radio already');
  assert.deepEqual(M.keyAction(']', ctx()), { act: 'go', arg: 'digital/ft8' });
  assert.deepEqual(M.keyAction('[', ctx()), { act: 'go', arg: 'digital/pictures' });
  assert.equal(M.dashStep('digital/pictures', 1), N.HOME);
  assert.equal(M.dashStep('log/log', 1), N.HOME);
  assert.equal(M.dashStep('log/log', -1), 'digital/pictures');
});

test('pages take the area under the bar; the dashboards, the front panel and the decoders keep the screen', () => {
  for (const t of N.DASH_TABS) assert.equal(N.isPage(t.addr), false, t.name);
  for (const a of ['operate/panel', 'digital/decoders']) assert.equal(N.isPage(a), false, a);
  for (const a of ['settings/radio', 'channels/channels', 'log/log', 'radio/connection', 'operate/spots', 'operate/satellites', 'radio/sweep']) assert.equal(N.isPage(a), true, a);
  assert.equal(N.isPage('nope/x'), false);
  assert.match(html, /@media \(min-width: 40\.0625rem\) \{\n  #dash \{ position: relative; z-index: 7; \}[^]*?body\[data-page="on"\] #strip, body\[data-page="on"\] \.scope-col \{ display: none; \}/);
  assert.match(html, /<button type="button" id="dash-menu" aria-controls="menu" aria-expanded="false" aria-haspopup="dialog"/);
  assert.match(html, /<div id="menu" class="menu-pop" role="dialog" aria-label="Menu" hidden>[^]*?<\/div>\n<\/header>/);
  assert.ok(html.indexOf('<script src="menu.js">') > html.indexOf('<script src="nav.js">'), 'menu.js after nav.js');
});

// A stand-in page: elements with listeners, hidden, attributes, focus.
function page() {
  const all = {};
  const el = (tag, id) => {
    const e = { tagName: tag.toUpperCase(), id, children: [], attrs: {}, hidden: false, disabled: false, dataset: {}, on: {}, parent: null, _t: '',
      appendChild(c) { c.parent = this; this.children.push(c); return c; }, setAttribute(k, v) { this.attrs[k] = String(v); },
      removeAttribute(k) { delete this.attrs[k]; }, getAttribute(k) { return k in this.attrs ? this.attrs[k] : null; },
      addEventListener(n, f) { (this.on[n] = this.on[n] || []).push(f); }, click() { for (const f of this.on.click || []) f({ target: this }); },
      focus() { doc.activeElement = this; }, getClientRects() { return [1]; }, setSelectionRange() {},
      contains(x) { for (; x; x = x.parent) if (x === this) return true; return false; },
      set textContent(t) { this._t = t; }, get textContent() { return this._t; } };
    if (id) all[id] = e;
    return e;
  };
  const docOn = {}, winOn = {};
  const doc = { activeElement: null, getElementById: id => all[id] || null, createElement: t => el(t), createTextNode: t => ({ text: t }),
    addEventListener: (n, f) => { docOn[n] = f; } };
  const bar = el('header', 'dash');
  for (const id of ['dash-menu', 'ptt']) bar.appendChild(el('button', id));
  const pop = bar.appendChild(el('div', 'menu')); pop.hidden = true;
  pop.appendChild(el('div', 'menu-tiles')); pop.appendChild(el('div', 'menu-foot'));
  for (const id of ['connect', 'demo', 'disconnect', 'theme']) { el('button', id).textContent = id; }
  all.disconnect.hidden = true;
  el('section', 'strip'); el('input', 'freq'); el('button', 'sb-mode');
  const win = { location: { hash: '#operate/receive' }, addEventListener: (n, f) => { winOn[n] = f; }, matchMedia: () => ({ matches: true }) };
  const key = (k, target) => { let stopped = false; winOn.keydown({ key: k, target: target || { tagName: 'BODY' }, preventDefault() {}, stopPropagation() { stopped = true; } }); return stopped; };
  return { all, doc, win, docOn, winOn, key };
}

test('a stand-in page: Menu, F9, a tile, Esc, a tap outside, the foot\'s buttons, and F6\'s popup', () => {
  const p = page(), shown = [];
  globalThis.PmrStrip = { wired: { open: () => shown[shown.length - 1] || null, show: n => { shown.push(n); return n; } } };
  N.page = { current: () => p.win.location.hash.slice(1) };
  try {
    const w = M.wire(p.doc, p.win), menu = p.all.menu, btn = p.all['dash-menu'];
    assert.equal(w.tiles.length, 13);
    assert.equal(w.tiles[0].children[0].textContent, '1'); assert.equal(w.tiles[12].children.length, 1, 'tile 13 has no number');
    btn.click();
    assert.equal(menu.hidden, false); assert.equal(btn.attrs['aria-expanded'], 'true');
    assert.equal(p.doc.activeElement, w.tiles[0]);
    const foot = p.all['menu-foot'].children;
    assert.deepEqual(foot.map(b => [b.textContent, b.hidden]), [['connect', false], ['demo', false], ['disconnect', true], ['theme', false]]);
    assert.ok(p.key('ArrowRight')); assert.equal(p.doc.activeElement, w.tiles[1]);
    assert.ok(p.key('Escape')); assert.equal(menu.hidden, true); assert.equal(p.doc.activeElement, btn);
    assert.ok(p.key('F9')); assert.equal(menu.hidden, false);
    assert.ok(p.key('2')); assert.equal(menu.hidden, true); assert.equal(p.win.location.hash, '#digital/js8');
    assert.ok(p.key('Escape')); assert.equal(p.win.location.hash, '#' + N.HOME, 'Esc goes back to Radio');
    btn.click(); p.docOn.pointerdown({ target: p.all.ptt }); assert.equal(menu.hidden, false, 'Hold to transmit leaves it open');
    p.docOn.pointerdown({ target: p.all.strip }); assert.equal(menu.hidden, true, 'a tap outside closes it');
    btn.click(); p.winOn.hashchange(); assert.equal(menu.hidden, true, 'a new view closes it');
    btn.click(); assert.ok(p.key('F6')); assert.equal(menu.hidden, true); assert.deepEqual(shown, ['mode']);
    assert.equal(p.key('Escape'), false, 'Esc with a popup open is strip.js\'s');
    assert.equal(p.key('5', { tagName: 'INPUT' }), false, 'a digit in a field is the field\'s');
  } finally { delete globalThis.PmrStrip; delete N.page; }
});
