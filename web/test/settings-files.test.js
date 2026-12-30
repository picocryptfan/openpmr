'use strict';
// An honest settings backup opens whole (review of sec-fixes-3): full saved files worded by each version's own
// settings.c (tools/settings-words.js), read on this version's radio. None of their rows is refused as untrue.
const test = require('node:test');
const assert = require('node:assert/strict');
const S = require('../settings.js');
const Table = require('../settings-table.js');
const Words = require('../../tools/settings-words.js');
const Old = require('./fixtures/settings-words.json');

const NOCC = 'no C compiler here: this version\'s own words were not checked';
const memo = new Map();
const here = top => { if (!memo.has(top)) memo.set(top, Words.here(top)); return memo.get(top); };
const last = label => String(label).split(' / ').pop();
// Full files: the first holds each row's first value, the next each row's second one, and so on round
function files(rows) {
  const n = Math.max(...rows.map(r => r[2].length));
  return Array.from({ length: n }, (_, k) => rows.map(([item, label, vals]) => { const [value, text] = vals[k % vals.length]; return { item, label, value, text }; }));
}
// A radio as it answers: every row of the table at its lowest or its highest value (at), its words from settings.c (or,
// with no compiler, the row's own table); on25: a board whose top step is 25, so Tune power is 5 to 30 and Point step to 25
function radio(at, on25) {
  const st = new S.Settings(), w = new Map((here(on25 ? 25 : 0) || []).map(r => [r[0], new Map(r[2])]));
  const items = Table.rows.filter(r => r[2] >= 1 && r[2] <= 3).map(r => {
    const [item, parent, kind, flags, label, lo0, hi, step, , unit, , ch] = r, min = on25 && label === 'Tune power' ? 5 : lo0, max = on25 && label === 'Point step' ? 25 : hi, value = at === 'lo' ? min : max;
    return { item, parent, kind, label, tx: !!(flags & 2), desc: { choices: (ch || []).slice(min - lo0), unit, step, help: '' },
      value: { item, min, max, value, text: w.has(item) ? w.get(item).get(value) : ch ? ch[value - lo0] : String(value) } };
  });
  st.items = Table.groups.map(([item, label]) => ({ kind: 0, item, parent: 0, label })).concat(items);
  st.byId = new Map(st.items.map(i => [i.item, i]));
  return st;
}
// The same meaning in other words since: a tone row's 0 Hz is "no tone" now, and the hop rows say "stored channels"
// and "in order" since test.17
const SINCE = { 'no tone': '0.0 Hz', 'stored channels': 'memories', 'in order': 'stock order' };
const same = (a, b) => a === b || SINCE[a] === b;
function check(list, st, name, moved) {
  const p = st.plan(list), row = c => list.find(x => x.item === c.item) || list.find(x => last(x.label) === last(c.label));
  assert.deepEqual(p.refused.map(r => r.label), [], name + ': refused as untrue');
  for (const m of p.moved) assert.ok(moved.includes(last(m.label)), name + ': ' + m.label + ' left out');
  for (const c of p.changes) if (c.clamped === null) {
    assert.equal(c.value, row(c).value, name + ': ' + c.label);
    // Tune power's 0 to 4 and Point step's 26 to 30 read "25" on a top-25 board: the list has the value's own words here
    const end = row(c).text === '25' && (last(c.label) === 'Tune power' ? c.value < 5 : last(c.label) === 'Point step' && c.value > 25);
    // the CW tail is 40 ms a step since test.17: it was shown as 10
    const tail = last(c.label) === 'TX to RX delay' && c.after === c.value * 40 + ' ms' && row(c).text === c.value * 10 + ' ms';
    assert.ok(last(c.label) === 'Satellite' || end || tail || same(c.after, row(c).text), name + ': ' + c.label + ' will be ' + c.after + ', the file says ' + row(c).text);
  }
  return p;
}

Old.versions.forEach((version, n) => test('a full file saved by ' + version + ': no row is refused as untrue, a renumbered one is left out and said so', t => {
  const rows = Old.rows.filter(r => r[0].includes(n)).map(r => r.slice(1));
  assert.ok(rows.length >= 80);
  if (!here(0)) t.diagnostic(NOCC);
  const moved = { 'Tune power': 1 };
  if (n < 3) Object.assign(moved, { 'Linked view': 1, 'Tuning step': 1 });
  const seen = new Set();
  let set = 0;
  for (const st of [radio('lo'), radio('hi'), radio('lo', true)]) for (const [k, list] of files(rows).entries()) {
    const p = check(list, st, version + ', file ' + k, Object.keys(moved));
    p.moved.forEach(m => seen.add(last(m.label)));
    set += p.changes.length;
    // the first two tuning steps kept their numbers
    if (k < 2) assert.ok(!p.moved.some(m => last(m.label) === 'Tuning step'), 'Tuning step ' + k);
    assert.ok(p.moved.some(m => last(m.label) === 'Tune power'), 'Tune power is never set from this file');
  }
  assert.deepEqual([...seen].sort(), Object.keys(moved).sort());
  assert.ok(set > 1000, 'most rows still come in: ' + set);
}));

test('the CW tail from an older version\'s file: its 10 ms a step is no disagreement, another number is', () => {
  const st = radio('lo'), item = 0x4000 + 89, row = (value, text) => st.plan([{ item, label: st.path(st.byId.get(item)), value, text }]);
  for (const text of ['80 ms', '320 ms']) assert.deepEqual([row(8, text).refused.length, row(8, text).changes.map(c => [c.value, c.after])], [0, [[8, '320 ms']]], text);
  assert.deepEqual([row(8, '90 ms').refused.length, row(8, '90 ms').changes.length], [1, 0]);
});

test('a full file saved by this version, on a board whose top step is 25, 30 or not known: every row comes back in', t => {
  if (!here(0)) return t.skip(NOCC);
  for (const top of [0, 25, 30]) for (const [name, st] of [['lowest', radio('lo')], ['highest', radio('hi')], ['a top-25 board', radio('hi', true)]])
    for (const [k, list] of files(here(top)).entries()) {
      const p = check(list, st, 'top ' + top + ' on ' + name + ', file ' + k, []);
      assert.deepEqual([p.missing.length, p.moved.length], [0, 0]);
    }
});

test('Power in watts, RX codec gain and the Satellite and Line in gain rows, worded as the radio words them', () => {
  const st = radio('lo'), at = label => st.items.find(i => i.label === label);
  Object.assign(at('Power in watts').value, { value: 0, text: 'steps' });
  Object.assign(at('RX codec gain').value, { value: 5, text: '5' });
  Object.assign(at('Point watts').value, { value: 0, text: '0.0 W' });
  const said = (label, value, text) => { const p = st.plan([{ item: at(label).item, label, value, text }]); return p.refused.length ? 'refused' : p.changes[0].after; };
  assert.equal(said('Power in watts', 100, '10.0 W'), '10.0 W');
  assert.equal(said('Power in watts', 5, '0.5 W'), '0.5 W');
  assert.equal(said('Point watts', 125, '12.5 W'), '12.5 W');
  assert.equal(said('RX codec gain', 9, 'auto'), 'auto');
  // a satellite's name and its next pass, whatever they start with; the gain while the computer sets it
  assert.equal(said('Satellite', 3, '2M-SAT 14:20'), 'stored value 3');
  assert.equal(said('Line in gain', 12, 'set by computer'), '12');
  assert.equal(said('Power in watts', 100, '100 W'), 'refused');
  assert.equal(said('Power in watts', 100, 'steps'), 'refused');
  assert.equal(said('RX codec gain', 9, '3'), 'refused');
  assert.equal(said('RX codec gain', 3, 'auto'), 'refused');
  assert.equal(said('Line in gain', 31, '4'), 'refused');
  // back to steps from a setting in watts
  Object.assign(at('Power in watts').value, { value: 500, text: '50.0 W' });
  assert.equal(said('Power in watts', 0, 'steps'), 'steps');
  // over this radio's top: the clamp is told in watts too
  at('Power in watts').value.value = 100;
  assert.deepEqual(st.plan([{ item: at('Power in watts').item, label: 'x', value: 600, text: '60.0 W' }]).clamped.map(c => [c.saved, c.to]), [['60', '50']]);
});

test('Tune power saved as 25 for a stored 0: this version\'s file in FM, or an older one that counted from 25', () => {
  const st = radio('hi'), item = st.items.find(i => i.label === 'Tune power').item, watts = st.items.find(i => i.label === 'Power in watts').item;
  const row = { item, label: 'Transmit / Tune power', value: 0, text: '25' };
  const now = st.plan([row, { item: watts, label: 'Transmit / Power in watts', value: 0, text: 'steps' }]);   // a row those older files lack
  assert.deepEqual([now.changes.find(c => c.item === item).after, now.moved.length, now.refused.length], ['30', 0, 0]);
  const old = st.plan([row]);
  assert.deepEqual([old.changes.length, old.moved.map(m => m.item), old.refused.length], [0, [item], 0]);
  assert.deepEqual(st.plan([{ ...row, value: 0, text: '3' }]).refused.map(r => r.item), [item], 'neither version words 0 as 3');
});

test('test.5\'s old menu: its words are in other units, and no row is refused for them', () => {
  // read from that menu's own source (ui_menu.c, 6 Dec 2026): label, value, words
  const st = radio('lo'), old = [['TUNER AUTO', 14, 'OFF'], ['TUNER AUTO', 30, '3.0'], ['VSWR-TUNER', 25, '2.5'], ['TUNER TIME', 20, '20 s'], ['TUNER STEPS', 16, ' 160'],
    ['HOP START', 145000000, '145.000 MHz'], ['HOP END', 0, '+19 STEPS'], ['HOP RATE', 5, ' 5/s'], ['HOP PATTERN', 1, 'STOCK ORDER'], ['HOP TIME', 1, 'GPS ONLY'], ['TARGET ID', 0, 'ALL'],
    ['CRYPT RECEIVE', 1, 'SEALED ONLY'], ['APRS BEACON', 5, ' 5 MIN'], ['APRS SSID', 7, ' 7'], ['RS-232 CAT', 1, 'STOCK'], ['FAN-EN-TEMP', 45, '45 C'], ['Low Voltage Threshold', 75, '10.5V'],
    ['USB/SDR', 1, 'SDR (I/Q)'], ['GPS', 1, ' ON'], ['KISS TNC', 0, 'OFF']];
  for (const [label, value, text] of old) {
    const p = st.plan([{ item: 0x123, label: 'PMR-171 / ' + label, value, text }]);
    assert.deepEqual([p.refused.length, p.missing.length, p.moved.length], [0, 0, 0], label);
    if (label === 'HOP START') assert.equal(p.changes[0].after, '145000 kHz', 'Hz there, kHz here');
  }
  // on and off are the same words in both
  for (const [label, value, text] of [['KISS TNC', 1, 'OFF'], ['VOX_EN', 1, 'OFF'], ['GPS', 0, ' ON'], ['APRS BEACON', 1, 'OFF']])
    assert.equal(st.plan([{ item: 0x123, label: 'PMR-171 / ' + label, value, text }]).refused.length, 1, label);
});

test('the words for what a restore leaves out: a moved row is never blamed on the file', () => {
  const st = radio('lo'), at = label => st.items.find(i => i.label === label).item;
  const moved = st.plan([{ item: at('Linked view'), label: 'Display / Linked view', value: 0, text: 'when linked' }]);
  assert.equal(S.leftOut(moved), ' Left out: Linked view. This setting has moved since this file was saved; set it by hand.');
  const two = st.plan([{ item: at('Tuning step'), label: 'x', value: 2, text: '100 Hz' }, { item: at('Tune power'), label: 'x', value: 5, text: 'as TX power' }]);
  assert.equal(S.leftOut(two), ' Left out: Tuning step, Tune power. These settings have moved since this file was saved; set them by hand.');
  const bad = st.plan([{ item: at('KISS TNC'), label: 'x', value: 1, text: 'off' }]);
  assert.equal(S.leftOut(bad), ' Refused, as the file says one thing and holds another: KISS TNC. Don\'t trust a file that does this.');
  assert.equal(S.leftOut(st.plan([])), '');
  assert.match(require('node:fs').readFileSync(require.resolve('../settings-ui.js'), 'utf8'), /\+= S\.leftOut\(plan\)/);
});

// Tune power on a radio as this version words it, n its range's end; desc held back until the test lets it go
function tunePower(max) {
  const r = Table.rows.find(x => x[4] === 'Tune power'), words = r[11], st = new S.Settings(), min = max === 25 ? 5 : 0;
  const i = { item: r[0], parent: r[1], kind: 1, label: 'Tune power', tx: true, bound: min + '/30', desc: { choices: words.slice(min), unit: '', step: 1, help: '' }, value: { item: r[0], min, max: 30, value: 29, text: words[29] } };
  st.items = [{ kind: 0, item: r[1], parent: 0, label: 'Transmit' }, i];
  st.byId = new Map(st.items.map(x => [x.item, x]));
  return { st, i, words, item: r[0] };
}

test('the old menu\'s TUNE POWER LEVEL is left out as moved: its steps would set more power than the file says', () => {
  const { st } = tunePower(30);
  for (const [value, text] of [[0, 'FULL'], [1, '5W'], [2, '2W'], [3, '1W'], [4, '0.5W'], [5, ' as TX PWR']]) {
    const p = st.plan([{ item: 0x123, label: 'PMR-171 / TUNE POWER LEVEL', value, text }]);
    assert.deepEqual([p.changes.length, p.moved.length, p.refused.length], [0, 1, 0], text);
  }
});

test('Tune power never shows a lower power than it sends while its choices are on their way after FM to SSB', async () => {
  const { st, i, words, item } = tunePower(25);
  let go;
  const gate = new Promise(done => { go = done; });
  st.boundAt = 'fm';
  st.desc = async (_, x) => { await gate; x.desc = { ...x.desc, choices: words.slice() }; };
  const pass = st.rebound({ request: async (t, m) => ({ item: m.item, min: 0, max: 30, value: 29, text: words[29] }) }, { mode: 1, step_top: 30, step_fm_top: 25 });
  await new Promise(done => setImmediate(done));
  const seen = v => { const p = st.plan([{ item, label: 'x', value: v, text: words[v] }]); return p.changes.map(c => [c.after, words[c.value]]); };
  for (let v = 5; v < 29; v++) for (const [shown, sent] of seen(v)) assert.equal(shown, sent, 'on the way, ' + v);
  go();
  await pass;
  assert.deepEqual([i.value.min, i.desc.choices.length], [0, words.length]);
  for (let v = 0; v < 29; v++) assert.deepEqual(seen(v), [[words[v], words[v]]], 'after it, ' + v);
});

test('a backup planned before any row was worded works too', () => {
  const file = require.resolve('../settings.js'), had = require.cache[file];
  delete require.cache[file];
  try {
    const Fresh = require('../settings.js'), { item, st } = tunePower(30), one = new Fresh.Settings();
    one.items = st.items; one.byId = st.byId;
    assert.equal(one.plan([{ item, label: 'x', value: 6, text: '24' }]).refused.length, 0);
  } finally { require.cache[file] = had; }
});

test('freedv-out: "Mode" never offers FreeDV\'s kept number, and a file saved in FreeDV leaves the mode as it is', () => {
  const st = radio('lo'), mode = st.byId.get(0x1031);
  assert.equal(mode.desc.choices[9], '-');
  const c = st.controlOf(mode);
  assert.equal(c.options.length, mode.desc.choices.length - 1);
  assert.ok(c.options.every(o => o.text !== '-' && o.value !== 9));
  assert.deepEqual(c.options.find(o => o.text === 'WSPR'), { value: 10, text: 'WSPR' });   // the others keep their numbers
  const p = st.plan([{ item: 0x1031, label: 'Modes / Mode', value: 9, text: 'FreeDV' }]);
  assert.deepEqual([p.changes.length, p.refused.length, p.missing.map(m => m.item)], [0, 0, [0x1031]]);
  const q = st.plan([{ item: 0x1031, label: 'Modes / Mode', value: 10, text: 'WSPR' }]);
  assert.deepEqual(q.changes.map(x => x.value), [10]);
});
