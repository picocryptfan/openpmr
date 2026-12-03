'use strict';
// The settings page's radio pages (settings.js PAGES): the SET page and each mode's settings, found in the
// radio's menu by label, read with SET_GET and written with SET_VALUE or SET_STEP. A stub link with the fork's
// menu labels, and the demo radio; no radio.
const test = require('node:test');
const assert = require('node:assert/strict');
const O = require('../oproto.js');
const T = O.T;
const S = require('../settings.js');
const { Session } = require('../link.js');
const { DemoRadio, DemoTransport } = require('../demo.js');

// The fork's labels (ui_menu_structure.c), made-up ids and values. [id, parent, kind, flags, label, value, min, max]
const MENU = [
  [0xC000, 0, 0, 1, 'PMR-171 Lights and Fan'], [497, 0xC000, 2, 1, 'BACKLIGHT', 5, 0, 5],
  [0xC001, 0, 0, 1, 'Configuration'], [177, 0xC001, 2, 1, 'LCD Auto Blank', 8, 0, 15],
  [40, 0xC001, 3, 3, 'TX Lock', 0, 0, 1], [41, 0xC001, 1, 3, 'TX Range', 0, 0, 2], [42, 0xC001, 1, 3, 'Region', 0, 0, 5],
  [43, 0xC001, 2, 1, 'Scan Range', 0, 0, 2], [44, 0xC001, 2, 1, 'Scan From Channel', 1, 1, 1000],
  [45, 0xC001, 1, 1, 'Screen Layout', 0, 0, 4], [47, 0xC001, 1, 1, 'Key Labels', 0, 0, 1],
  [48, 0xC001, 1, 1, 'Linked View', 0, 0, 1], [49, 0xC001, 1, 1, 'Apps Shown', 0, 0, 1], [50, 0xC001, 1, 1, 'Clock Source', 0, 0, 2],
  [51, 0xC001, 1, 1, 'Tuning Step', 2, 0, 6], [52, 0xC001, 2, 1, 'FM Squelch', 12, 0, 20], [53, 0xC001, 1, 1, 'FreeDV Squelch', 0, 0, 1], [46, 0xC001, 2, 1, 'MODE Key List', 0x1FF, 1, 0x1FF],
  [0xC002, 0, 0, 1, 'CW Mode Settings'], [60, 0xC002, 2, 1, 'CW Keyer Speed', 22, 5, 48], [61, 0xC002, 1, 1, 'CW Keyer Mode', 0, 0, 2],
  [0xC003, 0, 0, 1, 'Standard Menus'], [70, 0xC003, 2, 3, 'Mic Input Gain', 15, 2, 99], [71, 0xC003, 2, 3, 'TX Audio Compress', 2, -1, 13],
  [72, 0xC003, 1, 3, 'FM Deviation', 1, 0, 1], [73, 0xC003, 2, 1, 'FreeDV Mode', 0, 0, 1],
  [0xC004, 0, 0, 1, 'Audio'], [80, 0xC004, 2, 1, 'RX EQ Bass', 2, -20, 20], [81, 0xC004, 2, 1, 'RX EQ Treble', 0, -20, 20],
  [82, 0xC004, 2, 1, 'RX EQ 500Hz', 0, -20, 20], [83, 0xC004, 2, 1, 'RX EQ 1kHz', 0, -20, 20], [84, 0xC004, 2, 1, 'RX EQ 2kHz', 0, -20, 20],
  [85, 0xC004, 2, 3, 'TX EQ Bass', 4, -20, 5], [86, 0xC004, 2, 3, 'TX EQ Treble', 4, -20, 5], [87, 0xC004, 2, 3, 'TX EQ 500Hz', 0, -20, 20],
  [88, 0xC004, 2, 3, 'TX EQ 1kHz', 0, -20, 20], [89, 0xC004, 2, 3, 'TX EQ 2kHz', 0, -20, 20], [90, 0xC004, 2, 3, 'TX Compressor', 0, 0, 10],
  [91, 0xC004, 2, 1, 'RX Edge Low', 300, 0, 1000], [92, 0xC004, 2, 1, 'RX Edge High', 2700, 1000, 5000],
  [93, 0xC004, 2, 1, 'CW Edge Low', 500, 0, 1500], [94, 0xC004, 2, 1, 'CW Edge High', 1000, 200, 2000],
].map(([item, parent, kind, flags, label, value, min, max]) => ({ item, parent, kind, flags, label, value, min, max }));

function stub() {
  const menu = MENU.map(m => Object.assign({}, m)), sent = [];
  const err = code => Object.assign(new Error('refused'), { code });
  const setting = m => ({ item: m.item, flags: O.SF.NUMBER, value: m.value, min: m.min, max: m.max, text: m.label + ' ' + m.value });
  return { menu, sent, async request(type, f) {
    sent.push([type, f]);
    if (type === T.MENU_READ) return { items: menu.map(({ item, parent, kind, flags, label }) => ({ item, parent, kind, flags, label })) };
    const m = menu.find(x => x.item === f.item);
    if (!m || m.kind === 0) throw err(3);
    if (type === T.SET_VALUE) { if (f.value < m.min || f.value > m.max) throw err(3); m.value = f.value; }
    if (type === T.SET_STEP) m.value = Math.max(m.min, Math.min(m.max, m.value + f.steps));   // stops at the end, as the encoder
    return setting(m);
  } };
}
const row = (st, page, label) => st.pages().find(p => p.title === page).rows.find(r => r.label === label);

test('the pages come in the radio\'s order and find their items by label', async () => {
  const s = stub(), st = new S.Settings();
  await st.read(s);
  const pages = st.pages();
  assert.deepEqual(pages.map(p => p.title), ['SET', 'SET: scan', 'CW keyer', 'LSB and USB', 'AM', 'FM', 'RTTY', 'PSK31', 'FT8', 'JS8', 'FreeDV', 'EQ and compressor']);
  assert.equal(row(st, 'SET', 'Brightness').item.item, 497);
  assert.equal(row(st, 'SET', 'Screen sleep').item.item, 177);
  assert.equal(row(st, 'SET', 'TX lock').item.item, 40);
  assert.equal(row(st, 'SET', 'TX lock').item.tx, true);
  assert.equal(row(st, 'SET', 'TX range').item.tx, true);
  assert.equal(row(st, 'LSB and USB', 'Mic gain').item.item, 70);
  assert.equal(row(st, 'AM', 'Mic gain').item, row(st, 'FM', 'Mic gain').item);   // one setting, on each mode's page
  assert.equal(row(st, 'FreeDV', 'Submode').item.item, 73);
  // SET's rows with the fork's new items (settings-ids), FM's and FreeDV's squelch: each on its own id
  for (const [page, label, id] of [['SET', 'Key labels', 47], ['SET', 'Linked view', 48], ['SET', 'Apps shown', 49],
    ['SET', 'Clock', 50], ['SET', 'Tuning step', 51], ['FM', 'Squelch', 52], ['FreeDV', 'Squelch', 53]]) {
    const r = row(st, page, label);
    assert.equal(r.item && r.item.item, id, label);
    assert.equal(r.item.tx, false, label);
  }
  assert.equal(row(st, 'CW keyer', 'Break-in').item, null);   // still nothing behind it
  assert.equal(row(st, 'SET: scan', 'Scan to channel').item, null);   // not in this stub's menu
  assert.match(row(st, 'SET: scan', 'Scan to channel').note, /not in this radio's menu/);
  assert.deepEqual(pages.filter(p => !p.rows.length).map(p => p.title), ['RTTY', 'PSK31', 'JS8']);
  for (const p of pages) for (const r of p.rows) if (r.item) assert.notEqual(r.item.kind, 0, r.label);
});

test('a page row reads with SET_GET and writes with SET_VALUE and SET_STEP to its own item', async () => {
  const s = stub(), st = new S.Settings();
  await st.read(s);
  assert.ok(s.sent.some(([t, f]) => t === T.SET_GET && f.item === 60));
  const speed = row(st, 'CW keyer', 'Speed').item;
  assert.equal(speed.value.value, 22);
  await st.set(s, speed.item, 30);
  assert.deepEqual(s.sent.at(-1), [T.SET_VALUE, { item: 60, value: 30 }]);
  assert.equal(speed.value.value, 30);
  await st.step(s, speed.item, 100);   // past the end: stops at 48, shown as stored
  assert.deepEqual(s.sent.at(-1), [T.SET_STEP, { item: 60, steps: 100 }]);
  assert.equal(speed.value.value, 48);
  assert.equal(speed.value.text, 'CW Keyer Speed 48');
});

test('a value the radio refuses shows as the radio holds it', async () => {
  const s = stub(), st = new S.Settings();
  await st.read(s);
  const layout = row(st, 'SET', 'Screen layout').item;
  await assert.rejects(st.set(s, layout.item, 9), e => e.code === 3);
  s.menu.find(m => m.item === layout.item).value = 2;   // changed on the radio meanwhile
  await st.refresh(s, layout.item);
  assert.deepEqual(s.sent.at(-1), [T.SET_GET, { item: layout.item }]);
  assert.equal(layout.value.value, 2);
  assert.equal(S.errorText({ code: 3 }), O.ERRORS[3]);
});

test('the TX lock and TX range rows keep the radio\'s defaults: reading changes nothing', async () => {
  const s = stub(), st = new S.Settings();
  await st.read(s);
  assert.equal(s.sent.filter(([t]) => t === T.SET_VALUE || t === T.SET_STEP).length, 0);
  assert.equal(row(st, 'SET', 'TX lock').item.value.value, 0);
  assert.equal(row(st, 'SET', 'TX range').item.value.value, 0);
});

test('the pages on the demo radio', async () => {
  const radio = new DemoRadio();
  const s = new Session(new DemoTransport({ radio, now: () => 1000, auto: false }), { name: 'node test', now: () => 1000 });
  await s.open();
  const st = new S.Settings();
  await st.read(s);
  const b = row(st, 'SET', 'Brightness').item;   // the demo's Backlight
  assert.ok(b && b.value, 'Brightness found on the demo');
  for (const p of st.pages()) for (const r of p.rows) if (r.item) assert.equal(st.byId.get(r.item.item), r.item);
});

test('the EQ and compressor page: each band and the compressor by label, sent as SET_VALUE and SET_STEP', async () => {
  const s = stub(), st = new S.Settings();
  await st.read(s);
  const want = [['RX bass', 80], ['RX treble', 81], ['RX 500 Hz', 82], ['RX 1 kHz', 83], ['RX 2 kHz', 84], ['TX bass', 85],
    ['TX treble', 86], ['TX 500 Hz', 87], ['TX 1 kHz', 88], ['TX 2 kHz', 89], ['TX compressor', 90]];
  const edges = [['RX low edge', 91], ['RX high edge', 92], ['CW low edge', 93], ['CW high edge', 94]];
  assert.deepEqual(st.pages().find(p => p.title === 'EQ and compressor').rows.map(r => [r.label, r.item && r.item.item]), want.concat(edges));
  // the mode page's Compressor is ours (row 655), not UHSDR's TX Audio Compress, held at its gentlest while ours is on
  assert.equal(row(st, 'LSB and USB', 'Compressor').item.item, 90);
  for (const [label, id] of want) {
    s.sent.length = 0;
    assert.equal((await st.set(s, row(st, 'EQ and compressor', label).item.item, 3)).value.value, 3, label);
    assert.deepEqual(s.sent, [[T.SET_VALUE, { item: id, value: 3 }]], label);
  }
  s.sent.length = 0;
  assert.equal((await st.step(s, 89, 30)).value.value, 20, 'TX 2 kHz stops at +20 dB');
  assert.deepEqual(s.sent, [[T.SET_STEP, { item: 89, steps: 30 }]]);
  await assert.rejects(st.set(s, 90, 11), e => e.code === 3, 'the compressor stops at 10');
  assert.equal(s.menu.find(m => m.item === 71).value, 2, 'UHSDR\'s TX Audio Compress is not sent');
});

test('the passband edges (rows 656-659): each by label, sent as SET_VALUE in Hz, the radio\'s bounds kept', async () => {
  const s = stub(), st = new S.Settings();
  await st.read(s);
  for (const [label, id, hz] of [['RX low edge', 91, 250], ['RX high edge', 92, 3000], ['CW low edge', 93, 600], ['CW high edge', 94, 800]]) {
    const r = row(st, 'EQ and compressor', label);
    assert.equal(r.item && r.item.item, id, label);
    s.sent.length = 0;
    assert.equal((await st.set(s, id, hz)).value.value, hz, label);
    assert.deepEqual(s.sent, [[T.SET_VALUE, { item: id, value: hz }]], label);
  }
  await assert.rejects(st.set(s, 92, 5050), e => e.code === 3, 'the SSB high edge stops at 5000 Hz');
  await assert.rejects(st.set(s, 94, 150), e => e.code === 3, 'the CW high edge starts at 200 Hz');
});
