'use strict';
// The settings page from the radio's own table (docs/settings-app.md §3, settings-link): MENU_READ starts with the
// table's groups and rows, SET_DESC gives each row's choices, unit and help, and UHSDR's tree follows under
// "UHSDR menu". The demo radio; no radio.
const test = require('node:test');
const assert = require('node:assert/strict');
const O = require('../oproto.js');
const T = O.T;
const S = require('../settings.js');
const { Session } = require('../link.js');
const { DemoRadio, DemoTransport } = require('../demo.js');

const flush = () => new Promise(r => setImmediate(r));
async function connected(caps) {
  const clock = { t: 1000 };
  const radio = new DemoRadio({ tree: require('./fixtures/old-tree.js') });   // with UHSDR's old menu under the table
  if (caps !== undefined) radio.caps = caps;
  const s = new Session(new DemoTransport({ radio, now: () => clock.t, auto: false }), { name: 'node test', now: () => clock.t });
  await s.open();
  return { radio, s };
}
async function control(radio, s) { s.askControl(); await flush(); radio.operatorAccept(); await flush(); assert.equal(s.access, O.Access.CONTROL); }
const R = k => 0x4000 + k;
const Table = require('../settings-table.js');

test('the pages are the table\'s groups in the radio\'s order, each row with its choices, unit and help', async () => {
  const { s } = await connected();
  const st = new S.Settings();
  await st.read(s);
  assert.equal(S.PAGES, undefined, 'no list of labels in the app');
  const pages = st.pages();
  assert.deepEqual(pages.map(p => [p.title, p.item.item]), [['Display', 0xD001], ['Sound', 0xD002], ['Transmit', 0xD003], ['Receive', 0xD004], ['Modes', 0xD005],
    ['Scan', 0xD006], ['Position and time', 0xD007], ['Links', 0xD008], ['Radio', 0xD009], ['Crypt and hopping', 0xD00A], ['System', 0xD00B], ['A-CALL', 0xD00C], ['Broadcast FM', 0xD00D]]);   // apps-fix-2: the radio's ids; app-settings-rows: every group of settings.c
  assert.deepEqual(pages[12].rows.map(r => [r.label, r.item.item]), Table.rows.filter(x => x[1] === 0xD00D).map(x => [x[4], x[0]]));
  assert.ok([R(513), R(514)].every(id => pages[12].rows.some(r => r.item.item === id)), 'FM station and FM volume');
  assert.equal(pages[12].rows.find(r => r.item.item === R(513)).item.desc.unit, ' kHz', 'a group past 0xD00C gets its rows\' SET_DESC');
  const tx = pages[2].rows.slice(0, 4);   // the Transmit group starts with these four (settings.h ST_R_TXLOCK to ST_R_SWR)
  assert.deepEqual(tx.map(r => [r.label, r.item.item]), [['TX lock', R(169)], ['TX range', R(490)], ['Region', R(433)], ['SWR trip', R(426)]]);
  assert.ok(tx.every(r => r.item.tx && r.note === ''));
  assert.deepEqual(tx[1].item.desc.choices, ['filters', 'regional', 'wide open']);
  assert.equal(tx[3].item.desc.unit, ':1');
  assert.equal(tx[3].item.desc.count, 0);
  assert.equal(tx[2].help, Table.rows.find(x => x[0] === R(433))[12]);   // the table's own words, whole
  assert.match(tx[2].help, /^1 Europe, .*; 2 Americas, .*; 3 Asia, /);
});

test('SET_DESC pages through the choices for a client whose longest payload is 64', async () => {
  const { radio, s } = await connected();
  radio.descRoom = 64;
  const sizes = [], reply = radio.reply.bind(radio);
  radio.reply = (type, seq, f) => { if (type === T.SET_DESC_R) sizes.push(10 + f.raw.length); return reply(type, seq, f); };
  const st = new S.Settings();
  await st.read(s);
  const region = st.byId.get(R(433)), full = radio.menu.find(m => m.item === R(433)).help;
  assert.deepEqual(region.desc.choices, ['not set', 'IARU region 1', 'IARU region 2', 'IARU region 3', 'Canada', 'United States']);
  assert.ok(region.desc.help.length > 0 && region.desc.help.length < full.length && full.startsWith(region.desc.help), 'the help cut to fit');
  assert.deepEqual(st.byId.get(R(4)).desc.choices, ['1 Hz', '10 Hz', '50 Hz', '100 Hz', '1 kHz', '10 kHz', '100 kHz', '1 MHz']);
  assert.ok(sizes.length > 9 && sizes.every(n => n <= 64), 'every SET_DESC_R inside 64 bytes: ' + Math.max(...sizes));
});

test('a TX row is busy while keyed, a value past the range is clamped, SET_TEXT refused', async () => {
  const { radio, s } = await connected();
  const st = new S.Settings();
  await st.read(s);
  await control(radio, s);
  assert.equal((await st.set(s, R(426), 99)).value.value, 10, 'clamped to the table\'s range, as on the radio');
  radio.keyed = true;
  await assert.rejects(st.set(s, R(490), 2), e => e.code === O.Err.BUSY);
  await assert.rejects(st.step(s, R(169), 1), e => e.code === O.Err.BUSY);
  radio.keyed = false;
  assert.equal(radio.menu.find(m => m.item === R(490)).value, 0, 'the refused set changed nothing');
  await assert.rejects(s.request(T.SET_TEXT, { item: R(497), text: 'x' }, [T.SETTING]), e => e.code === O.Err.BAD_VALUE);
});

test('the TX lock and TX range rows keep the radio\'s defaults: reading changes nothing', async () => {
  const { radio, s } = await connected();
  const before = radio.menu.map(m => m.value);
  const st = new S.Settings();
  await st.read(s);
  assert.deepEqual(radio.menu.map(m => m.value), before);
  assert.equal(st.byId.get(R(169)).value.value, 0);
  assert.equal(st.byId.get(R(490)).value.text, 'filters');
});

test('the backup keys by id; a file from before the table matches by label', async () => {
  const { s } = await connected();
  const st = new S.Settings();
  await st.read(s);
  const row = st.backup().find(x => x.item === R(426));
  assert.deepEqual([row.label, row.value], ['Transmit / SWR trip', 3]);
  assert.deepEqual(st.plan([{ item: R(426), label: 'Transmit / renamed since', value: 5, text: '5:1' }]).changes.map(c => c.item), [R(426)], 'by id');
  const old = st.plan([{ item: 77, label: 'Configuration / TX Range', value: 2, text: 'Wide open' },
    { item: 11, label: 'Receive / RF gain', value: 60, text: '60%' }, { item: 9999, label: 'Nowhere / Gone', value: 1, text: '1' }]);
  assert.deepEqual(old.changes.map(c => c.item), [R(490), 11]);
  assert.equal(old.missing.length, 1);
});

test('a version 1 backup finds the rows whose UHSDR items went with the table (BACKLIGHT turned round)', async () => {
  const { s } = await connected();
  const st = new S.Settings();
  await st.read(s);
  const old = st.plan([{ item: 300, label: 'Configuration / BACKLIGHT', value: 1, text: '1' },
    { item: 301, label: 'Display / Key Beep Volume', value: 7, text: '7' }, { item: 302, label: 'Power / VSWR-THRESHOLD', value: 4, text: '4' },
    { item: 303, label: 'Configuration / Clock Source', value: 1, text: 'GPS' }]);
  assert.deepEqual(old.changes.map(c => [c.item, c.value]), [[R(497), 4], [R(309), 7], [R(426), 4], [R(552), 1]]);
  assert.deepEqual(old.missing, [], 'the demo has the Clock row now, as the radio (app-settings-rows)');
});

test('the whole menu: UHSDR\'s groups under "UHSDR menu", none of the table\'s', async () => {
  const { s } = await connected();
  const st = new S.Settings();
  await st.read(s);
  assert.equal(st.byId.get(0xD00E).label, 'UHSDR menu');
  assert.equal(st.uhsdr(), 0xD00E, 'found by its label');
  assert.deepEqual(st.groups().map(g => g.label), ['Receive', 'Transmit', 'CW', 'Display', 'System', 'Crypt and hop', 'DSP']);
  const swr = st.search('swr');   // the table's rows only: no UHSDR item has SWR in its name
  assert.ok(swr.some(i => i.item === R(426)) && swr.every(i => st.inTable(i) && (st.path(i) + ' ' + i.value.text).toLowerCase().includes('swr')));
});

test('a radio without the table (no bit 29): no pages, its whole menu as before', async () => {
  const { s } = await connected(new DemoRadio().caps & ~O.Cap.SETTAB);
  const st = new S.Settings();
  await st.read(s);
  assert.deepEqual(st.pages(), []);
  assert.equal(st.items.length, 46);
  assert.ok(st.groups().every(g => g.parent === 0) && st.groups().length === 7);
});
