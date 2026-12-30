'use strict';
// app-strip: the one mode list (the radio's Mode row, the sideband from STATE); nav-strip: the strip's place, sheets and keyed state
const test = require('node:test');
const assert = require('node:assert/strict');
const fs = require('node:fs');
const path = require('node:path');
const O = require('../oproto.js');
const S = require('../strip.js');

test('the list is the radio\'s Mode row, then "other"', () => {
  assert.deepEqual(S.choices().map(c => c.name), O.RADIO_MODES.concat(['other']));
  assert.deepEqual(S.choices().map(c => c.value), O.RADIO_MODES.map((m, i) => i).concat([S.OTHER]));
});

test('picking a mode sends SET_VALUE on the Mode row, as Decoder mode did', () => {
  for (let row = 0; row < O.RADIO_MODES.length; row++)
    assert.deepEqual(S.pick(row), { type: O.T.SET_VALUE, fields: { item: O.MODE_ROW, value: row } });
  assert.equal(O.MODE_ROW, 0x1031);
});

test('the shown mode is the row the radio reports, and the sideband comes from STATE', () => {
  assert.deepEqual(S.shown(7, 7), { row: 7, fromRow: true, sideband: 'USB' });     // FT8 on DIG-U
  assert.deepEqual(S.shown(12, 6), { row: 12, fromRow: true, sideband: 'LSB' });   // FT4 on DIG-L
  assert.deepEqual(S.shown(20, 4), { row: 20, fromRow: true, sideband: '' });      // "other" on AM
  assert.deepEqual(S.shown(0, 0), { row: 0, fromRow: true, sideband: 'LSB' });
});

test('with no row from the radio, STATE\'s mode picks the row', () => {
  const want = { 0: [0, 'LSB'], 1: [1, 'USB'], 2: [2, ''], 3: [2, ''], 4: [3, ''], 5: [4, ''], 6: [11, 'LSB'], 7: [11, 'USB'] };
  for (const [mode, [row, sb]] of Object.entries(want)) {
    for (const reported of [null, undefined, -1, 21, 2.5]) assert.deepEqual(S.shown(reported, +mode), { row, fromRow: false, sideband: sb }, 'mode ' + mode);
    assert.equal(O.RADIO_MODES[row], ['LSB', 'USB', 'CW', 'CW', 'AM', 'FM', 'DIGI', 'DIGI'][mode]);
  }
});

test('the sideband choices send STATE modes that show that sideband; none for CW, AM and FM', () => {
  assert.deepEqual(S.sidebands(2), []);   // round 5: CW has no sideband
  assert.deepEqual(S.sidebands(3), []);
  assert.deepEqual(S.sidebands(4), []);
  assert.deepEqual(S.sidebands(5), []);
  for (const mode of [0, 1, 6, 7]) {
    const c = S.sidebands(mode);
    assert.deepEqual(c.map(x => x.name), ['LSB', 'USB']);
    assert.ok(c.some(x => x.mode === mode), 'mode ' + mode + ' is one of its own choices');
    for (const x of c) assert.equal(S.shown(null, x.mode).sideband, x.name);
    if (mode > 1) for (const x of c) assert.equal(S.shown(null, x.mode).row, S.shown(null, mode).row);   // DIG: the other side stays on its row
  }
  assert.deepEqual(S.sidebands(7).map(x => O.MODES[x.mode]), ['DIG-L', 'DIG-U']);
});

test('nav-merge: the sideband is never locked; every row with a sideband flips it and keeps the row', () => {
  assert.deepEqual(S.USB_FIRST.map(r => O.RADIO_MODES[r]), ['FT8', 'JS8', 'WSPR', 'FT4', 'Olivia']);
  for (const row of S.USB_FIRST) for (const mode of [0, 1]) {
    assert.deepEqual(S.sidebands(mode, row).map(x => x.name), ['LSB', 'USB'], O.RADIO_MODES[row]);
    // the Mode row stays on the mode when the sideband changes: the list shows the row, STATE gives the side
    assert.deepEqual(S.shown(row, mode), { row, fromRow: true, sideband: ['LSB', 'USB'][mode] }, O.RADIO_MODES[row]);
  }
  for (const name of ['DIGI', 'RTTY', 'PSK31', 'FreeDV'])
    for (const mode of [6, 7]) assert.deepEqual(S.sidebands(mode, O.RADIO_MODES.indexOf(name)).map(x => O.MODES[x.mode]), ['DIG-L', 'DIG-U'], name);
  for (const name of ['NavTex', 'DSC', 'Feld Hell', 'SSTV', 'WeFax', 'USB', 'LSB'])
    for (const mode of [0, 1]) assert.deepEqual(S.sidebands(mode, O.RADIO_MODES.indexOf(name)).map(x => x.name), ['LSB', 'USB'], name);
  assert.deepEqual(S.sidebands(4, O.RADIO_MODES.indexOf('APRS')), []);
  assert.deepEqual(S.sidebands(1, S.OTHER).map(x => x.name), ['LSB', 'USB']);
  assert.deepEqual(S.sidebands(1, null).map(x => x.name), ['LSB', 'USB']);   // no row from the radio: as before
  // A pushed row, as the radio sends it when the mode changes on the radio: the list shows it, STATE gives the side
  assert.deepEqual(S.shown(O.RADIO_MODES.indexOf('FT4'), 1), { row: O.RADIO_MODES.indexOf('FT4'), fromRow: true, sideband: 'USB' });
  assert.deepEqual(S.shown(0, 0), { row: 0, fromRow: true, sideband: 'LSB' });   // FT8 then LSB at the radio: the row is LSB
});

test('nav-merge: picking a USB-first row sets USB once; the user\'s pick after that holds, per row', () => {
  const ft8 = O.RADIO_MODES.indexOf('FT8'), js8 = O.RADIO_MODES.indexOf('JS8');
  for (const row of S.USB_FIRST) assert.equal(S.sideFor(row, {}), 'USB', O.RADIO_MODES[row]);
  for (const name of ['LSB', 'USB', 'CW', 'AM', 'FM', 'DIGI', 'RTTY', 'PSK31', 'FreeDV'])
    assert.equal(S.sideFor(O.RADIO_MODES.indexOf(name), {}), null, name);   // only the USB-first rows set a side
  assert.equal(S.sideFor(S.OTHER, {}), null);
  let kept = S.keep({}, ft8, 'LSB');
  assert.equal(S.sideFor(ft8, kept), 'LSB');   // FT8 picked again: the user's LSB holds
  assert.equal(S.sideFor(js8, kept), 'USB');   // per row: JS8 still starts on USB
  kept = S.keep(kept, ft8, 'USB');
  assert.equal(S.sideFor(ft8, kept), 'USB');
  assert.deepEqual(S.keep(kept, O.RADIO_MODES.indexOf('USB'), 'LSB'), kept);   // other rows: nothing kept
  assert.deepEqual(S.keep(kept, ft8, ''), kept);
  const before = {}; S.keep(before, ft8, 'LSB'); assert.deepEqual(before, {});   // a new map, the old one untouched
  // the STATE mode for the side, from the pair STATE is on
  assert.equal(S.sideMode(1, 'LSB'), 0); assert.equal(S.sideMode(0, 'USB'), 1);
  assert.equal(O.MODES[S.sideMode(7, 'LSB')], 'DIG-L'); assert.equal(O.MODES[S.sideMode(6, 'USB')], 'DIG-U');
  assert.equal(S.sideMode(4, 'USB'), 1);   // from AM: plain USB
});

test('the strip docks while control is held and undocks when it is not', () => {
  const cls = new Set(), el = { classList: { toggle: (c, on) => { if (on) cls.add(c); else cls.delete(c); } } };
  for (const [access, held] of [[O.Access.LISTEN, false], [O.Access.WAITING, false], [O.Access.CONTROL, true], [O.Access.LISTEN, false]]) {
    assert.equal(S.dock(el, access === O.Access.CONTROL), held);
    assert.equal(cls.has('held'), held);
  }
});

// nav-strip replaced app-strip's docking test: the strip no longer docks with control (sticky on a laptop, fixed above
// the bar on a phone, only under body.held). The design puts it in the shell's own strip area at every size, held or
// not, so changing views or control never moves it (docs/app-nav-design.md § 3). Only the notices still fold under body.held.
test('the page: the strip holds the dial, step, mode, filter, power and meters, in the shell\'s strip area; PTT is the bar\'s', () => {
  const html = fs.readFileSync(path.join(__dirname, '..', 'index.html'), 'utf8');
  const app = fs.readFileSync(path.join(__dirname, '..', 'app.js'), 'utf8');
  const strip = html.slice(html.indexOf('<section id="strip"'), html.indexOf('</section>', html.indexOf('<section id="strip"')));
  for (const id of ['freq', 'step', 'mode', 'sideband', 'filter', 'power', 'm-sig', 'm-swr', 'm-fwd', 'm-bat', 'm-pa', 'm-bar'])
    assert.ok(strip.includes('id="' + id + '"'), id);
  // dash-frame (docs/app-dashboard.md § 1, § 8): Hold to transmit and its reason moved to the bar, at its right end.
  const dash = html.slice(html.indexOf('<header id="dash"'), html.indexOf('</header>', html.indexOf('<header id="dash"')));
  for (const id of ['ptt', 'ptt-why']) assert.ok(dash.includes('id="' + id + '"') && !strip.includes('id="' + id + '"'), id + ' in the bar');
  assert.ok(dash.indexOf('class="ptt-row"') > dash.indexOf('id="dash-utc"'), 'transmit at the bar\'s right end');
  assert.ok(!html.includes('radio-mode') && !html.includes('Decoder mode'));
  const shell = html.indexOf('<main class="shell">');
  assert.ok(shell < html.indexOf('<header id="dash"') && html.indexOf('<header id="dash"') < html.indexOf('<section id="strip"'), 'the bar first');
  assert.ok(shell < html.indexOf('<section id="strip"') && html.indexOf('<section id="strip"') < html.indexOf('<div class="side">'), 'the strip is the shell\'s, not the view column\'s');
  assert.ok(!html.includes('step-row'));
  const ctl = html.slice(html.indexOf('<div id="ctl">'), html.indexOf('<p id="status"'));
  assert.ok(ctl.includes('id="access"') && ctl.includes('id="operator"'));
  assert.match(html, /#strip \{ grid-area: strip;/);
  assert.match(html, /grid-template-areas: "strip strip strip" "side col scope";/);   // each size's places are measured by tools/layout-check.js
  assert.ok(!/body\.held #strip/.test(html), 'the strip does not move with control');
  assert.match(html, /body\.held #ctl \{ display: flex; flex-wrap: wrap;/);   // the notices wrap (nav-polish: never cut off)
  assert.doesNotMatch(html, /body\.held #ctl \.notice p \{[^}]*(white-space: nowrap|text-overflow: ellipsis)/);
  assert.match(app, /function enableControls\(\) \{\n    const on = control\(\);[^]*?S\.dock\(document\.body, on\);[^]*?S\.refresh\(document\);[^]*?\n  \}/);
  assert.ok(html.indexOf('src="strip.js"') < html.indexOf('src="demo.js"') && html.indexOf('src="strip.js"') < html.indexOf('src="app.js"'));
});

test('the page: each sheet holds its controls, has its button, and opens above the strip on a phone', () => {
  const html = fs.readFileSync(path.join(__dirname, '..', 'index.html'), 'utf8');
  const part = (id, end) => html.slice(html.indexOf('id="' + id + '"'), html.indexOf(end, html.indexOf('id="' + id + '"')));
  const holds = { freq: ['step'], mode: ['mode', 'sideband'], filter: ['filter'], power: ['power', 'power-label'] };
  assert.deepEqual(S.SHEETS, Object.keys(holds));
  for (const [n, ids] of Object.entries(holds)) {
    const sh = part('sheet-' + n, '\n  </div>');
    for (const id of ids) assert.ok(sh.includes('id="' + id + '"'), n + ' holds ' + id);
    if (n !== 'freq') assert.match(html, new RegExp('<button type="button" class="sheet-btn" id="sb-' + n + '" aria-controls="sheet-' + n + '" aria-expanded="false">'));
  }
  assert.match(html, /@media \(max-width: 40rem\) \{[^]*?#strip \.sheet \{ display: none; position: absolute; left: 0; right: 0; bottom: 100%;/);
  assert.match(html, /#strip \.sheet\.open \{ display: flex; \}/);
});

test('the page: while keyed the strip shows Forward and SWR in place of Signal, with a red edge', () => {
  const html = fs.readFileSync(path.join(__dirname, '..', 'index.html'), 'utf8');
  for (const [cls, id] of [['sig', 'm-sig'], ['fwd', 'm-fwd'], ['swr', 'm-swr']]) assert.match(html, new RegExp('<div class="m ' + cls + '"><span>[^<]+</span><b id="' + id + '">'));
  assert.match(html, /\n#strip\.tx \{ box-shadow: inset 0 -6px 0 var\(--alarm\) !important; \}/);
  assert.match(html, /#strip\.tx \.m\.sig \{ display: none; \}/);
  assert.match(html, /@media \(max-width: 40rem\) \{[^]*?\.strip-meters \.m\.more, \.strip-meters \.m\.fwd, \.strip-meters meter \{ display: none; \}\n  #strip\.tx \.m\.fwd \{ display: flex; \}/);
});

test('a sheet\'s button opens it and closes it; another button switches', () => {
  assert.equal(S.toggled(null, 'mode'), 'mode');
  assert.equal(S.toggled('mode', 'mode'), null);
  assert.equal(S.toggled('mode', 'power'), 'power');
  assert.equal(S.toggled('mode', 'nothing'), 'mode');
});

test('Esc closes the sheet, but not while keyed: Esc stops transmitting first', () => {
  assert.equal(S.onEsc('filter', false), null);
  assert.equal(S.onEsc('power', true), 'power');
  assert.equal(S.onEsc(null, false), null);
});

test('a tap outside closes the sheet; taps in it, on a sheet button or on Hold to transmit do not', () => {
  assert.equal(S.tapCloses('mode', false, false, false), true);
  assert.equal(S.tapCloses('mode', true, false, false), false);
  assert.equal(S.tapCloses('mode', false, true, false), false);
  assert.equal(S.tapCloses('power', false, false, true), false);
  assert.equal(S.tapCloses(null, false, false, false), false);
});

test('the phone\'s buttons show what each sheet holds', () => {
  assert.deepEqual(S.labels({ mode: 'FT8', sideband: 'USB', filter: '3 kHz', power: '5.0', watts: true }), { mode: 'FT8 USB', filter: '3 kHz', power: '5.0 W' });
  assert.deepEqual(S.labels({ mode: 'AM', sideband: '', filter: '6 kHz', power: '12', watts: false }), { mode: 'AM', filter: '6 kHz', power: 'Step 12' });
  assert.deepEqual(S.labels({}), { mode: 'Mode', filter: 'Filter', power: 'Power' });
});

// A small stand-in for the page: elements with classes, attributes, parents and listeners; events bubble to the document.
function fakePage() {
  const els = {}, docLs = {};
  const el = (id, parent, extra = {}) => {
    const e = Object.assign({ id, parent, attrs: {}, cls: new Set(), ls: {}, disabled: false, textContent: '', value: '' }, extra);
    e.classList = { toggle: (c, on) => (on ? e.cls.add(c) : e.cls.delete(c)), contains: c => e.cls.has(c) };
    e.setAttribute = (k, v) => { e.attrs[k] = String(v); if (k === 'aria-pressed' && page.mo) page.mo(); };
    e.getAttribute = k => (k in e.attrs ? e.attrs[k] : null);
    e.addEventListener = (t, f) => (e.ls[t] = e.ls[t] || []).push(f);
    e.contains = o => { for (let x = o; x; x = x.parent) if (x === e) return true; return false; };
    e.closest = sel => { for (let x = e; x; x = x.parent) if (sel === '.sheet-btn' && x.sheetBtn) return x; return null; };
    return (els[id] = e);
  };
  const sel = (id, parent, texts, i) => el(id, parent, { options: texts.map(text => ({ text })), selectedIndex: i, value: texts.length ? String(i) : '' });
  const doc = { getElementById: id => els[id] || null, addEventListener: (t, f) => (docLs[t] = docLs[t] || []).push(f) };
  const fire = (e, type, extra = {}) => {
    const ev = Object.assign({ type, target: e }, extra);
    for (let x = e; x; x = x.parent) for (const f of (x.ls[type] || [])) f(ev);
    for (const f of (docLs[type] || [])) f(ev);
  };
  const strip = el('strip', null), view = el('view', null);
  el('ptt', strip, { attrs: { 'aria-pressed': 'false' } });
  el('freq', strip);
  for (const n of S.SHEETS) el('sheet-' + n, strip);
  for (const n of ['mode', 'filter', 'power']) el('sb-' + n, strip, { sheetBtn: true });
  sel('mode', els['sheet-mode'], ['USB', 'FT8'], 1); sel('sideband', els['sheet-mode'], ['LSB', 'USB'], 1);
  sel('filter', els['sheet-filter'], ['2.4 kHz', '3 kHz'], 1);
  el('power', els['sheet-power'], { value: '5.0' }); el('power-label', els['sheet-power'], { textContent: 'Power, W' });
  const page = { els, doc, fire, view, mo: null };
  return page;
}

test('the sheets on a stand-in page: open, Esc, outside taps, Hold to transmit, and the keyed strip', () => {
  const page = fakePage(), { els, doc, fire } = page;
  const was = globalThis.MutationObserver;
  globalThis.MutationObserver = class { constructor(f) { page.mo = f; } observe() {} };
  try {
    const w = S.wire(doc);
    const open = () => S.SHEETS.filter(n => els['sheet-' + n].cls.has('open'));
    assert.deepEqual([els['sb-mode'].textContent, els['sb-filter'].textContent, els['sb-power'].textContent], ['FT8 USB', '3 kHz', '5.0 W']);
    assert.equal(els['sb-mode'].getAttribute('aria-label'), 'Mode: FT8 USB');
    fire(els['sb-mode'], 'click');
    assert.deepEqual(open(), ['mode']); assert.equal(els['sb-mode'].getAttribute('aria-expanded'), 'true');
    fire(els['sb-filter'], 'click');
    assert.deepEqual(open(), ['filter']); assert.equal(els['sb-mode'].getAttribute('aria-expanded'), 'false');
    fire(els['filter'], 'pointerdown');                       // inside the sheet: stays
    assert.deepEqual(open(), ['filter']);
    fire(page.view, 'pointerdown');                            // outside: closes
    assert.deepEqual(open(), []);
    fire(els['freq'], 'focus');                                // the dial opens the frequency's sheet, on focus or a tap
    assert.deepEqual(open(), ['freq']);
    fire(page.view, 'pointerdown'); fire(els['freq'], 'click');
    assert.deepEqual(open(), ['freq']);
    fire(els['freq'], 'pointerdown');
    assert.deepEqual(open(), ['freq']);
    fire(page.view, 'keydown', { key: 'Escape' });
    assert.deepEqual(open(), []);
    fire(els['sb-power'], 'click');
    els['ptt'].setAttribute('aria-pressed', 'true');           // keyed: the strip shows it
    assert.equal(els['strip'].cls.has('tx'), true);
    fire(els['ptt'], 'pointerdown');                           // Hold to transmit: the Power sheet stays
    fire(page.view, 'keydown', { key: 'Escape' });             // Esc while keyed: the sheet stays (the page's Esc stops TX)
    assert.deepEqual(open(), ['power']);
    els['ptt'].setAttribute('aria-pressed', 'false');
    assert.equal(els['strip'].cls.has('tx'), false);
    fire(page.view, 'keydown', { key: 'Escape' });
    assert.deepEqual(open(), []);
    els['power'].value = '2.5'; els['power'].disabled = true;
    fire(els['power'], 'change');                              // a change in the strip: the buttons follow
    assert.equal(els['sb-power'].textContent, '2.5 W'); assert.equal(els['sb-power'].disabled, true);
    assert.equal(w.open(), null);
  } finally { globalThis.MutationObserver = was; }
});

// ctl-rx: Volume, RF gain and Squelch, the settings rows tied to the radio's panels
test('ctl-rx: the three rows are the table\'s, with its ranges', () => {
  const S = require('../strip.js');
  const tab = fs.readFileSync(path.join(__dirname, '../../firmware/settings/settings.c'), 'utf8');
  const row = re => { const m = tab.match(re); assert.ok(m, String(re)); return m; };
  const v = row(/ST_KEY_NONE \+ (\d+), 1, ST_NUM, 0, A, 1, (\d+), (\d+), (\d+), "Volume"/);
  const r = row(/ST_KEY_NONE \+ (\d+), 3, ST_NUM, 0, A, 1, (\d+), (\d+), (\d+), "RF gain"/);
  const q = row(/\{ (304), 4, ST_NUM, 0, A, 1, (\d+), (\d+), (\d+), "FM squelch"/);
  for (const [c, m, base] of [[S.rxCtl('vol'), v, 0x1000], [S.rxCtl('rfg'), r, 0x1000], [S.rxCtl('sql'), q, 0x4000]])
    assert.deepEqual([c.item, c.min, c.max, c.step], [base + +m[1], +m[2], +m[3], +m[4]]);
});
test('ctl-rx: a change sends SET_VALUE on its row; answers and pushes show', () => {
  const S = require('../strip.js');
  assert.deepEqual(S.rxSet('rfg', 41.6), { type: O.T.SET_VALUE, fields: { item: 0x1000 + 59, value: 42 } });
  assert.equal(S.rxSet('nope', 1), null);
  assert.deepEqual(S.rxShown({ item: 0x1000 + 58, flags: 3, value: 0, min: 0, max: 30, text: 'muted' }),
    { key: 'vol', value: 0, min: 0, max: 30, text: 'muted' });
  assert.deepEqual(S.rxShown({ item: 0x1000 + 59, flags: 0, value: 20, min: 0, max: 0, text: '' }),
    { key: 'rfg', value: 20, min: 0, max: 100, text: '20' });
  assert.equal(S.rxShown({ item: O.MODE_ROW, flags: 1, value: 1 }), null);
  assert.equal(S.rxShown(null), null);
});
test('ctl-rx: the Receive view has a labelled control for each', () => {
  const S = require('../strip.js');
  const html = fs.readFileSync(path.join(__dirname, '../index.html'), 'utf8');
  for (const c of S.RX_CTL) {
    const m = html.match(new RegExp('<label class="lab">' + c.name + ' <input type="range" id="rx-' + c.key + '" min="(\\d+)" max="(\\d+)" step="(\\d+)"'));
    assert.ok(m, c.name);
    assert.deepEqual([+m[1], +m[2], +m[3]], [c.min, c.max, c.step]);
    assert.ok(html.includes('<output id="rx-' + c.key + '-v" for="rx-' + c.key + '">'));
  }
});

// one squelch control: the row of the mode the radio is in, FM's or the other
test('ctl-rx: Squelch is the mode\'s own row', () => {
  const S = require('../strip.js');
  const tab = fs.readFileSync(path.join(__dirname, '../../firmware/settings/settings.c'), 'utf8');
  const m = tab.match(/\{ (534), 4, ST_NUM, 0, A, 1, (\d+), (\d+), (\d+), "Squelch, not FM"/);
  const FM = O.MODES.indexOf('FM'), fm = 0x4000 + 304, other = 0x4000 + +m[1];
  const c = S.rxCtl('sql', 1);
  assert.deepEqual([c.min, c.max, c.step], [+m[2], +m[3], +m[4]]);
  O.MODES.forEach((name, mode) => {
    const mine = mode === FM ? fm : other, not = mode === FM ? other : fm;
    assert.equal(S.rxCtl('sql', mode).item, mine, name);
    assert.deepEqual(S.rxSet('sql', 7, mode), { type: O.T.SET_VALUE, fields: { item: mine, value: 7 } });
    assert.equal(S.rxShown({ item: mine, flags: 3, value: 7, min: 0, max: 20, text: '7' }, mode).value, 7);
    assert.equal(S.rxShown({ item: not, flags: 3, value: 7, min: 0, max: 20, text: '7' }, mode), null, name + ' shows the other one');
    assert.equal(S.rxCtl('vol', mode).item, 0x1000 + 58);
  });
  assert.deepEqual([[1, 0], [1, FM], [FM, 2], [FM, FM]].map(([a, b]) => S.sqlMoved(a, b)), [false, true, true, false]);
  const app = fs.readFileSync(path.join(__dirname, '../app.js'), 'utf8');
  assert.ok(/S\.sqlMoved\(rowAt, state\.mode\)\) rxRead\('sql'\);\s*rowAt = state\.mode;/.test(app), 'the page reads it again');
});

// preamp-row: A and B beside RF gain
test('preamp-row: the row is the table\'s, a change sends SET_VALUE, an answer shows', () => {
  const S = require('../strip.js');
  const tab = fs.readFileSync(path.join(__dirname, '../../firmware/settings/settings.c'), 'utf8');
  const m = tab.match(/ST_KEY_NONE \+ (\d+), 3, ST_LIST, 0, A, 1, 0, 1, 1, "Preamp", "", "", o_preamp/);
  assert.ok(m);
  const c = S.rxCtl('pre');
  assert.deepEqual([c.item, c.min, c.max], [0x1000 + +m[1], 0, 1]);
  assert.deepEqual(S.rxSet('pre', 1), { type: O.T.SET_VALUE, fields: { item: 0x1000 + 62, value: 1 } });
  assert.deepEqual(S.rxShown({ item: 0x1000 + 62, flags: 3, value: 1, min: 0, max: 1, text: 'B' }),
    { key: 'pre', value: 1, min: 0, max: 1, text: 'B' });
});
test('preamp-row: RF gain is read again when the preamp changes, by the app or the radio, and not on the first read', () => {
  const S = require('../strip.js');
  const pre = value => S.rxShown({ item: 0x1000 + 62, flags: 3, value, min: 0, max: 1, text: 'AB'[value] });
  const rfg = S.rxShown({ item: 0x1000 + 59, flags: 3, value: 48, min: 0, max: 100, text: '48' });
  assert.equal(S.rxAgain(null, pre(1)), null);
  assert.equal(S.rxAgain(0, pre(1)), 'rfg');
  assert.equal(S.rxAgain(1, pre(0)), 'rfg');
  assert.equal(S.rxAgain(1, pre(1)), null);
  assert.equal(S.rxAgain(0, rfg), null);
  assert.equal(S.rxAgain(0, null), null);
});
test('preamp-row: the Receive view has Preamp beside RF gain, not shown until the radio answers for it', () => {
  const html = fs.readFileSync(path.join(__dirname, '../index.html'), 'utf8');
  assert.match(html, /id="rx-rfg-v"[^\n]*\n  <label class="lab" id="rx-pre-lab" hidden>Preamp <select id="rx-pre" disabled><option value="0">A<\/option><option value="1">B<\/option><\/select><\/label>\n/);
});

// fix-78: a push while the user drags a control doesn't move it
test('fix-78: a held control ignores pushes; others show', () => {
  const S = require('../strip.js');
  const s = S.rxShown({ item: 0x1000 + 58, flags: 0, value: 9, min: 0, max: 0, text: '' });
  assert.equal(S.rxHeld({ vol: true }, s), null);
  assert.equal(S.rxHeld({ vol: false, rfg: true }, s), s);
  assert.equal(S.rxHeld({}, null), null);
});

test('app-mode-demo: the line beside the Mode list says why it is shut, and nothing once control is held', () => {
  assert.match(S.modeWhy({ connected: false }), /Try the demo/);
  assert.match(S.modeWhy(null), /Connect the radio/);
  assert.match(S.modeWhy({ connected: true, access: O.Access.LISTEN }), /Ask for control/);
  assert.match(S.modeWhy({ connected: true, access: O.Access.WAITING }), /Waiting for the radio/);
  assert.equal(S.modeWhy({ connected: true, access: O.Access.CONTROL }), '');
  const html = fs.readFileSync(path.join(__dirname, '..', 'index.html'), 'utf8');   // the page's first look says it too
  assert.match(html, /<p id="mode-why"[^>]*>Connect the radio, or Try the demo, to pick a mode\.<\/p>/);
});

// freedv-out: a SET_DESC_R as the radio packs it: from choice 0 the unit and the help first, then names, each a length and its text
const descR = (item, from, names) => ({ item, from, count: 21, step: 1,
  raw: Uint8Array.from([].concat(...(from === 0 ? ['', 'help'] : []).concat(names).map(n => [n.length, ...Buffer.from(n)]))) });

test('freedv-out: FreeDV is hidden only when the radio names its number something else', async () => {
  assert.equal(S.GONE_ROW, 9);
  assert.equal(S.choices()[9].name, 'FreeDV');   // every number keeps its place: an older radio still has it
  assert.equal(S.choices()[10].name, 'WSPR');
  const ask = async (answer, has = true) => {
    const said = [], sent = [];
    await S.goneRead({ has: c => has && c === O.Cap.SETTINGS, request: (type, fields, want) => { sent.push([type, fields, want]); return answer(fields); } }, g => said.push(g));
    return { said, sent };
  };
  const now = await ask(async f => descR(f.item, f.from, ['-', 'WSPR', 'DIGI']));
  assert.deepEqual(now.sent, [[O.T.SET_DESC, { item: O.MODE_ROW, from: 9 }, [O.T.SET_DESC_R]]]);
  assert.deepEqual(now.said, [false, true]);
  assert.deepEqual((await ask(async f => descR(f.item, f.from, ['FreeDV', 'WSPR']))).said, [false, false]);
  assert.deepEqual((await ask(async () => { throw new Error('no answer'); })).said, [false]);
  assert.deepEqual((await ask(async f => descR(f.item, f.from, []))).said, [false, false]);   // an answer with no name
  assert.deepEqual((await ask(async f => descR(f.item, 0, ['LSB']))).said, [false]);          // another place in the row
  const none = await ask(async () => assert.fail('asked a radio with no settings'), false);
  assert.deepEqual([none.said, none.sent], [[false], []]);
});
