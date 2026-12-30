'use strict';
// nav-shell (docs/app-nav-design.md §6 job 1): an address names its view, capability hiding stays the *-ui.js files',
// and every section of the page sits in exactly one view, its id unchanged. No radio, no browser.
const test = require('node:test');
const assert = require('node:assert/strict');
const fs = require('node:fs'), path = require('node:path');
const N = require('../nav.js');
const html = fs.readFileSync(path.join(__dirname, '..', 'index.html'), 'utf8');
const CAP = ['ft8', 'js8', 'sstv', 'wefax', 'gps', 'keys', 'dec', 'sats', 'olivia', 'dsp', 'scan'];   // design §1: shown by capability

test('an address names its view; anything else opens Connection, or Receive once a radio is connected', () => {
  assert.equal(N.parse('#digital/ft8'), 'digital/ft8');
  assert.equal(N.parse('digital/ft8'), 'digital/ft8');
  assert.equal(N.parse('#Radio/Update'), 'radio/update');
  for (const bad of ['', '#', '#digital', '#digital/nope', '#nope/ft8', '#digital/ft8/x', null, undefined]) assert.equal(N.parse(bad), null, String(bad));
  assert.equal(N.start('', false), 'radio/connection');
  assert.equal(N.start('', true), 'operate/receive');
  assert.equal(N.start('#log/contest', false), 'log/contest');
  assert.equal(N.start('#junk', true), 'operate/receive');
  assert.deepEqual(N.GROUPS.map(g => g.name), ['Operate', 'Digital', 'Channels and memories', 'Log', 'Settings', 'Radio']);
  assert.equal(new Set(N.VIEWS.map(v => v.addr)).size, N.VIEWS.length);
  for (const v of N.VIEWS) assert.equal(N.parse('#' + v.addr), v.addr);
});

test('the phone bar: five tabs holding every group once, Settings under Radio; the scope over Operate and Digital only', () => {
  assert.deepEqual(N.PHONE_TABS.map(t => t.name), ['Operate', 'Digital', 'Channels', 'Log', 'Settings']);
  assert.deepEqual(N.PHONE_TABS.flatMap(t => t.groups).sort(), N.GROUPS.map(g => g.id).sort());
  assert.equal(N.tabOf('settings').id, 'radio');
  assert.deepEqual(N.viewsOfTab(N.tabOf('settings')).map(v => v.addr).slice(0, 4), ['settings/list', 'settings/radio', 'settings/app', 'radio/connection']);
  assert.deepEqual(N.SCOPE_ON_PHONE, ['operate', 'digital']);
});

test('every section of the page is in exactly one view, inside that view\'s wrapper, and each id once', () => {
  const at = [...html.matchAll(/<div class="view" data-view="([^"]+)" hidden>/g)];
  assert.deepEqual(at.map(m => m[1]), N.VIEWS.map(v => v.addr), 'one wrapper per view, in the table\'s order');
  const ends = at.map(m => m.index).concat([html.indexOf('<nav id="nav-bar"')]);
  const pane = i => html.slice(ends[i], ends[i + 1]);
  for (const [i, v] of N.VIEWS.entries()) for (const s of v.sections) {
    assert.equal(html.split('id="' + s + '"').length - 1, 1, s + ' once in the page');
    assert.ok(pane(i).includes('id="' + s + '"'), s + ' inside ' + v.addr);
  }
  const SHELL = ['tune-link', 'access', 'operator', 'strip', 'fw-notice', 'remote-bar'];   // atop every view: the link, control, the strip, the new-firmware notice and who else is on the radio
  const ids = [...html.matchAll(/<(?:section|details) id="([^"]+)"/g)].map(m => m[1]).filter(id => !SHELL.includes(id));
  assert.ok(ids.length >= 30, 'sections found: ' + ids.length);
  for (const id of ids) assert.equal(N.VIEWS.filter((v, i) => pane(i).includes('id="' + id + '"')).length, 1, id + ' in exactly one view');
  for (const id of SHELL) assert.ok(html.indexOf('id="' + id + '"') < ends[0], id + ' before the views');
});

test('capability hiding kept: those sections start hidden, and showing views never touches a section\'s own flag', () => {
  for (const id of CAP) assert.match(html, new RegExp('<section id="' + id + '"[^>]*\\shidden[\\s>]'), id);
  assert.ok(!/\.hidden\s*=/.test(fs.readFileSync(path.join(__dirname, '..', 'nav.js'), 'utf8').replace(/if \((e|p)\.hidden !== [^)]*\) \1\.hidden = [^;]*;/g, '')
    .replace(/(tabs|e)\.hidden = [^;]*;/g, '')), 'nav.js sets hidden only on its wrappers, its empty lines and its tabs');
  const el = tag => ({ tagName: tag, children: [], attrs: {}, hidden: false, dataset: {}, className: '',
    appendChild(c) { this.children.push(c); return c; }, setAttribute(k, v) { this.attrs[k] = v; },
    set textContent(t) { this.children = []; this._t = t; }, get textContent() { return this._t || ''; } });
  const byId = {};
  for (const id of ['nav-list', 'nav-tabs', 'nav-bar', 'disconnect']) byId[id] = el(id === 'disconnect' ? 'button' : 'nav');
  byId.disconnect.hidden = true;   // not connected
  for (const v of N.VIEWS) for (const s of v.sections) { byId[s] = el('section'); byId[s].hidden = CAP.includes(s); }
  const panes = N.VIEWS.map(v => Object.assign(el('div'), { dataset: { view: v.addr }, hidden: true }));
  const flags = () => Object.fromEntries(Object.entries(byId).filter(([, e]) => e.tagName === 'section').map(([k, e]) => [k, e.hidden]));
  const before = flags(), on = {};
  const doc = { getElementById: id => byId[id] || null, querySelectorAll: () => panes, createElement: el, body: { dataset: {}, style: {} } };
  const win = { location: { hash: '#digital/ft8', replace(h) { this.hash = h; } }, addEventListener: (n, f) => { on[n] = f; }, scrollTo() {} };
  N.init(doc, win);
  const shown = () => panes.filter(p => !p.hidden).map(p => p.dataset.view);
  assert.deepEqual(shown(), ['digital/ft8']);
  assert.equal(doc.body.dataset.scope, 'on');
  const ft8 = panes.find(p => p.dataset.view === 'digital/ft8'), empty = ft8.children.find(c => c.className === 'view-empty');
  assert.equal(empty.hidden, false, 'FT8 hidden by its capability: the view says so');
  assert.match(empty.textContent, /until a radio is connected/);
  assert.equal(byId['nav-bar'].children.length, 5);
  assert.equal(byId['nav-bar'].children[1].attrs['aria-current'], 'page');
  win.location.hash = '#settings/radio'; on.hashchange();
  assert.deepEqual(shown(), ['settings/radio']);
  assert.equal(doc.body.dataset.scope, 'off');
  assert.equal(byId['nav-bar'].children[4].attrs['aria-current'], 'page', 'Settings under the phone\'s Radio tab');
  win.location.hash = '#nope'; on.hashchange();
  assert.equal(win.location.hash, '#radio/connection');
  assert.deepEqual(shown(), ['radio/connection']);
  assert.deepEqual(flags(), before, 'no section\'s own hidden flag changed');
});

test('dash-frame: the bar\'s dashboards, Radio first as the way back, each an existing view', () => {
  assert.deepEqual(N.DASH_TABS.map(t => t.name), ['Radio', 'FT8', 'JS8', 'Text', 'CW', 'Pictures']);
  assert.equal(N.DASH_TABS[0].addr, N.HOME);
  for (const t of N.DASH_TABS) assert.equal(N.parse(t.addr), t.addr, t.name);
  assert.match(html, /<nav id="dash-tabs" class="dash-tabs" aria-label="Dashboards"><\/nav>/);
});
