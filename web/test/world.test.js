'use strict';
// The world's channel lists on the Channels page: world.js (areas, first ticks, search, what adding would write) and
// world-ui.js in a stand-in page against the demo radio. No radio.
const test = require('node:test');
const assert = require('node:assert/strict');
const fs = require('node:fs');
const path = require('node:path');
const vm = require('node:vm');
const O = require('../oproto.js');
const C = require('../channels.js');
const W = require('../world.js');
const { Session } = require('../link.js');
const { DemoRadio, DemoTransport } = require('../demo.js');

const L = id => W.lists.find(l => l.id === id);
const row = (id, name) => L(id).rows.find(r => r.name === name);
const empty = n => Array.from({ length: n }, (_, i) => ({ index: i, rx_hz: 0 }));
const INFO = { count: 1000, name_len: 16, ranges: [[100000, 470000000]] };
// the app's own check, by way of a channel CSV: tones, modes, names and frequencies the radio takes
const refused = list => C.parseCsv(C.exportCsv(list.map((x, i) => Object.assign({}, x.chan, { index: i }))), Object.assign({}, INFO, { count: 5000 }), {}).filter(r => r.error).map(r => r.error);
const names = p => p.add.map(x => x.chan.name);

test('the first guess is the radio\'s Region: Canada and US, 1, 2 and 3; not set is no guess', () => {
  assert.deepEqual([4, 5, 1, 2, 3].map(r => W.areas[W.areaOf(r)]), ['North America', 'North America', 'Europe', 'South and Central America', 'Asia']);
  assert.deepEqual([0, 6, undefined].map(W.areaOf), [-1, -1, -1]);
});

test('an area shows its own lists by type, then Everywhere\'s; by type shows every list once', () => {
  const na = W.groups(0);
  assert.deepEqual(na.map(g => g.name), ['North America', 'Everywhere']);
  assert.deepEqual(na[0].types.map(t => t.name), ['CB radio', 'Walkie-talkies', 'Marine', 'Weather and time', 'Ham radio', 'Aviation']);
  assert.deepEqual(na[0].types[1].lists.map(l => l.id), ['frs', 'murs']);
  assert.ok(na[0].types.flatMap(t => t.lists).every(l => l.areas.includes(0)) && na[1].types.flatMap(t => t.lists).every(l => l.areas.includes(W.everywhere)));
  assert.equal(W.groups(W.everywhere).length, 1, 'Everywhere alone shows its lists once');
  const all = W.groups(-1).flatMap(g => g.types.flatMap(t => t.lists));
  assert.equal(all.length, W.lists.length);
  assert.equal(new Set(all).size, W.lists.length);
});

test('digital-only, ended and unconfirmed lists are not ticked at first', () => {
  const asia = W.first(3), na = W.first(0);
  for (const id of ['kr-old', 'kr-dig', 'pmr-dig', 'vol-as']) assert.ok(L(id).areas.includes(3) && L(id).rows.every(r => !asia.has(r)), id);
  assert.ok(L('pmr').rows.every(r => asia.has(r)) && L('sea-na').rows.every(r => na.has(r)) && L('sat').rows.every(r => na.has(r)));
  assert.ok(L('60-na').rows.some(r => r.unsure) && L('60-na').rows.every(r => !na.has(r)), 'one unconfirmed channel holds its list back');
  assert.equal(W.first(-1).size, 0);
});

test('a search finds by MHz, by a channel\'s name and by a list\'s own words', () => {
  assert.deepEqual(W.found(L('sea-na'), '156.8').map(r => r.name), ['MARINE 16', 'MARINE 17', 'MARINE 76', 'MARINE 77'].filter(n => row('sea-na', n)));
  assert.deepEqual(W.found(L('frs'), '467.55').map(r => r.name), ['GMRS 15R'], 'the second frequency too');
  assert.deepEqual(W.found(L('sea-na'), 'marine 16').map(r => r.name), ['MARINE 16']);
  assert.equal(W.found(L('sea-na'), 'north america').length, L('sea-na').rows.length);
  assert.equal(W.found(L('sea-na'), 'us only').length, 3);
  assert.equal(W.found(L('cb-40'), 'zzz').length, 0);
});

test('one channel, a list, a type and an area go into the empty places from the lowest', () => {
  const work = empty(400);
  work[0] = { index: 0, rx_hz: 7100000, tx_hz: 7100000, mode: 0, name: 'MINE' }; work[2] = { index: 2, rx_hz: 146520000, tx_hz: 146520000, mode: 5, name: 'MINE TOO' };
  const one = W.plan(new Set([row('frs', 'GMRS 15R')]), work, INFO);
  assert.deepEqual(one.add.map(x => x.chan), [{ index: 1, rx_hz: 462550000, tx_hz: 467550000, mode: 8, rx_tone: 0, tx_tone: 0, rx_dcs: 0, tx_dcs: 0, name: 'GMRS 15R', flags: 0 }]);
  const list = W.plan(new Set(L('murs').rows), work, INFO);
  assert.deepEqual(list.add.map(x => x.chan.index), [1, 3, 4, 5, 6]);
  const type = W.plan(new Set(W.groups(0)[0].types[1].lists.flatMap(l => l.rows)), work, INFO);
  assert.equal(type.add.length, L('frs').rows.length + L('murs').rows.length);
  const area = W.plan(W.first(0), work, INFO), used = new Set([0, 2]);
  assert.ok(area.add.length > 250 && area.add.every(x => !used.has(x.chan.index)) && new Set(area.add.map(x => x.chan.index)).size === area.add.length);
  assert.deepEqual(refused(area.add), []);
  assert.equal(work[0].name + work[2].name, 'MINEMINE TOO', 'planning changes nothing');
});

test('every channel of every list passes the app\'s own check, and the ones out of the radio\'s range are left out', () => {
  const p = W.plan(new Set(W.lists.flatMap(l => l.rows)), empty(2000), INFO);
  assert.deepEqual(refused(p.add), []);
  assert.deepEqual(refused([{ chan: Object.assign({}, p.add[0].chan, { tx_tone: 1001 }) }]).length, 1, 'the check does refuse');
  assert.ok(p.off.length > 0 && p.off.every(r => r.rx_hz > 470000000 || r.tx_hz > 470000000));
  const off = (r, top) => W.plan(new Set([r]), empty(5), Object.assign({}, INFO, { ranges: [[100000, top]] })).off.length;
  assert.deepEqual([off(row('frs', 'GMRS 15R'), 465000000), off(row('sat', 'SO-50'), 200000000), off(row('sat', 'SO-50'), 470000000)], [1, 1, 0], 'either frequency alone');
});

test('a channel on the radio, or ticked in two lists, is not added again; another tone is another channel', () => {
  const work = empty(50), r16 = row('sea-na', 'MARINE 16');
  assert.equal(W.plan(new Set([r16, row('sea-int', 'MARINE 16') || L('sea-int').rows.find(r => r.rx_hz === r16.rx_hz)]), work, INFO).add.length, 1);
  work[7] = { index: 7, rx_hz: r16.rx_hz, tx_hz: r16.rx_hz, mode: r16.mode, name: 'CALLING' };
  const p = W.plan(new Set([r16]), work, INFO);
  assert.deepEqual([p.add.length, p.have, p.need], [0, 1, 0]);
  const so50 = L('sat').rows.filter(r => r.name.startsWith('SO-50'));
  assert.deepEqual(W.plan(new Set(so50), work, INFO).add.map(x => x.chan.tx_tone), [670, 744]);
});

test('a full radio: what fits goes in, the rest is counted and left out', () => {
  const work = empty(3).concat({ index: 3, rx_hz: 7e6, tx_hz: 7e6, mode: 0 });
  const p = W.plan(new Set(L('murs').rows), work, INFO);
  assert.deepEqual([p.add.length, p.full.length, p.free, p.need], [3, 2, 3, 5]);
  assert.deepEqual(names(W.plan(new Set(L('murs').rows), [work[3]], INFO)), []);
});

test('data channels are skipped in a scan, long names cut to the radio\'s length', () => {
  const p = W.plan(new Set([row('sea-na', 'MARINE 70DSC'), row('sea-na', 'MARINE 16')]), empty(5), Object.assign({}, INFO, { name_len: 8 }));
  assert.deepEqual(p.add.map(x => [x.chan.name, x.chan.flags]), [['MARINE 1', 0], ['MARINE 7', O.CF_SKIP]]);
  assert.match(W.details(row('sea-na', 'MARINE 70DSC')), /data, skipped in a scan/);
});

// ---- the page ----
const flush = async () => { for (let i = 0; i < 20; i++) await new Promise(r => setImmediate(r)); };
async function page(opts = {}) {
  const el = tag => ({ tagName: tag, children: [], on: {}, attrs: {}, value: '', checked: false, disabled: false, hidden: false, indeterminate: false, _t: '',
    set textContent(t) { this._t = String(t); this.children = []; }, get textContent() { return this._t + this.children.map(c => c.textContent).join(''); },
    addEventListener(k, f) { this.on[k] = f; }, append(...c) { this.children.push(...c); }, setAttribute(k, v) { this.attrs[k] = v; } });
  const byId = { 'ch-world': Object.assign(el('div'), { hidden: true }) };
  const $ = id => byId[id] || (byId[id] = el('x'));
  const radio = new DemoRadio(), clock = { t: 1000 }, s = new Session(new DemoTransport({ radio, now: () => clock.t, auto: false }), { name: 'node test', now: () => clock.t });
  await s.open(); s.askControl(); await flush(); radio.operatorAccept(); await flush();
  if (opts.region !== undefined) await s.request(O.T.SET_VALUE, { item: W.REGION, value: opts.region }, [O.T.SETTING]);
  const read = await C.readAll(s), p = { $, radio, s, said: [], shown: null, writes: 0, stored: read.chans, work: read.chans.map(c => Object.assign({}, c)), info: read.info, edits: 0 };
  if (opts.unread) p.work = [];
  const window = { Oproto: O, OprotoWorld: W, OprotoChan: C, pmrViews: {}, pmrChannels: { work: () => p.work, info: () => p.info, pending: () => p.edits, say: t => p.said.push(t),
    showPlan: (text, lines, go) => { p.shown = { text, lines, go }; }, write: async () => { p.writes++; p.out = await C.writeChanged(s, p.stored, p.work, '1.1'); } } };
  vm.runInContext(fs.readFileSync(path.join(__dirname, '..', 'world-ui.js'), 'utf8'), vm.createContext({ window, document: { getElementById: $, createElement: el }, Promise, Set, JSON, Math, Object, String }));
  if (!opts.offline) window.pmrViews.connected(s);
  p.window = window;
  p.click = async id => { $(id).on.click(); await flush(); };
  p.all = (n, f, out = []) => { if (f(n)) out.push(n); for (const c of n.children) p.all(c, f, out); return out; };
  p.area = async name => { p.all($('ch-world-areas'), n => n.tagName === 'button' && n.textContent === name)[0].on.click(); await flush(); };
  p.on = () => p.all($('ch-world-areas'), n => n.attrs['aria-pressed'] === 'true').map(n => n.textContent);
  p.box = name => p.all($('ch-world-lists'), n => n.tagName === 'label' && n.textContent === name)[0].children[0];
  p.tick = (name, on) => { const b = p.box(name); b.checked = on; b.on.change(); };
  p.count = () => $('ch-world-count').textContent;
  return p;
}

test('opening it asks where, with the radio\'s Region as the first guess, and the user\'s own pick stays', async () => {
  const none = await page({ region: 0 });
  await none.click('ch-world-open');
  assert.deepEqual(none.on(), []);
  assert.match(none.$('ch-world-lists').textContent, /Pick a place above/);
  const p = await page({ region: 1 });
  await p.click('ch-world-open');
  assert.deepEqual(p.on(), ['Europe']);
  await p.area('Asia'); await p.click('ch-world-open'); await p.click('ch-world-open');
  assert.deepEqual(p.on(), ['Asia']);
});

test('ticks for an area, a type, a list and a channel, half when only some are on', async () => {
  const p = await page({ region: 4 });
  await p.click('ch-world-open');
  assert.deepEqual(p.on(), ['North America']);
  await p.click('ch-world-none');
  assert.match(p.count(), /^0 channels ticked/);
  assert.ok(p.$('ch-world-add').disabled);
  p.tick('MURS', true);
  assert.deepEqual([p.box('MURS').checked, p.box('Walkie-talkies').checked, p.box('Walkie-talkies').indeterminate, p.box('North America').indeterminate, p.box('Everywhere').indeterminate], [true, false, true, true, false]);
  assert.match(p.count(), /^5 channels ticked\. 5 empty places needed, 95 free\.$/);
  p.tick('Walkie-talkies', true);
  assert.match(p.count(), /^35 channels ticked/);
  p.tick('Walkie-talkies', false);
  assert.match(p.count(), /^0 channels ticked/);
  p.tick('North America', true);
  assert.ok(p.box('Marine').checked && p.box('Ham 60 m').checked && !p.box('Everywhere').checked);
  await p.click('ch-world-none');
  p.all(p.$('ch-world-lists'), n => n.tagName === 'button' && n.attrs['aria-label'] === 'Show MURS, 5 channels')[0].on.click();
  p.tick(L('murs').rows[0].number + '  ' + L('murs').rows[0].name, true);
  assert.match(p.count(), /^1 channel ticked\. 1 empty place needed/);
  assert.ok(p.box('MURS').indeterminate);
});

test('by type shows every list with its areas, and the ticks stay; a search narrows what a tick covers', async () => {
  const p = await page({ region: 0 });
  await p.click('ch-world-open'); await p.click('ch-world-type');
  assert.ok(p.$('ch-world-where').hidden);
  assert.equal(p.all(p.$('ch-world-lists'), n => n.className === 'w-list').length, W.lists.length);
  assert.match(p.$('ch-world-lists').textContent, /Europe, Asia, Africa/);
  p.$('ch-world-find').value = '156.8'; p.$('ch-world-find').on.input();
  p.tick('Marine, Canada and US', true);
  const k = W.found(L('sea-na'), '156.8').length;
  assert.match(p.count(), new RegExp('^' + k + ' channels ticked'));
  p.$('ch-world-find').value = 'murs'; p.$('ch-world-find').on.input();
  assert.match(p.count(), new RegExp('^' + k + ' channels ticked, ' + k + ' of them in lists not shown now'));
  p.$('ch-world-find').value = 'zzz'; p.$('ch-world-find').on.input();
  assert.match(p.$('ch-world-lists').textContent, /No channel here matches/);
});

test('adding asks first, then fills empty places only: the user\'s own channels are as they were', async () => {
  const p = await page({ region: 4 }), mine = p.work.filter(C.inUse).map(c => JSON.stringify(c));
  assert.equal(mine.length, 5);
  await p.click('ch-world-open'); await p.click('ch-world-none'); p.tick('MURS', true);
  p.edits = 1;
  await p.click('ch-world-add');
  assert.equal(p.writes, 0, 'nothing is written before the confirm');
  assert.match(p.shown.text, /^5 channels to add\. Your own channels stay as they are\. Your edit in the table not yet written will be written too\./);
  assert.equal(p.shown.lines.length, 5);
  assert.match(p.shown.lines[0], /^Channel 5: MURS 1, 151\.820 MHz/);
  await p.shown.go(); await flush();
  assert.equal(p.writes, 1);
  assert.deepEqual([p.out.errors.length, p.out.stored.map(c => c.index)], [0, [5, 6, 7, 8, 9]]);
  const after = (await C.readAll(p.s)).chans;
  assert.deepEqual(after.filter(C.inUse).slice(0, 5).map(c => JSON.stringify(c)), mine);
  p.window.pmrWorld.count();
  assert.match(p.count(), /5 already on the radio\. 0 empty places needed, 90 free/);
});

test('the places run out: it says so before writing, and lists what is left out', async () => {
  const p = await page({ region: 4 });
  await p.click('ch-world-open');
  assert.match(p.count(), /95 free: \d+ too many/);
  await p.click('ch-world-add');
  assert.match(p.shown.text, /^95 channels to add; .*the empty places run out, so \d+ are left out/);
  assert.match(p.shown.lines.at(-1), /^Left out: /);
});

test('a place filled since the table was read is never written over', async () => {
  const p = await page({ region: 4 });
  await p.click('ch-world-open'); await p.click('ch-world-none'); p.tick('MURS', true);
  await p.click('ch-world-add');
  await p.s.request(O.T.CHAN_SET, { index: 6, rx_hz: 145500000, tx_hz: 145500000, mode: 5, name: 'NEW' }, [O.T.CHAN]);   // saved on the radio meanwhile
  await p.shown.go(); await flush();
  assert.equal(p.writes, 0);
  assert.match(p.said.at(-1), /^Channel 6 was filled on the radio/);
  p.work[5] = { index: 5, rx_hz: 145000000, tx_hz: 145000000, mode: 5, name: 'TYPED' };   // or typed into the table
  const old = p.shown;
  await old.go(); await flush();
  assert.equal(p.writes, 0);
  assert.notEqual(p.shown, old, 'the list is made again');
  assert.match(p.shown.lines[0], /^Channel 6: /);
  assert.equal(p.work[5].name, 'TYPED');
});

test('before the channels are read, or with no radio, it says what to do', async () => {
  const p = await page({ region: 4, unread: true });
  await p.click('ch-world-open');
  assert.match(p.count(), /Read the channels first to see how many places are free/);
  await p.click('ch-world-add');
  assert.match(p.said.at(-1), /^Read the channels first/);
  const q = await page({ offline: true });
  await q.click('ch-world-open'); await q.area('Africa'); await q.click('ch-world-add');
  assert.match(q.said.at(-1), /^Connect to the radio/);
  assert.equal(p.shown || q.shown, null);
});

test('the page loads the lists before the picker, and app.js says when the table changed', () => {
  const html = fs.readFileSync(path.join(__dirname, '..', 'index.html'), 'utf8'), at = f => html.indexOf('<script src="' + f + '">');
  assert.ok(at('channels.js') > 0 && at('channels.js') < at('world-channels.js') && at('world-channels.js') < at('world.js') && at('world.js') < at('world-ui.js') && at('app.js') < at('world-ui.js'));
  for (const id of fs.readFileSync(path.join(__dirname, '..', 'world-ui.js'), 'utf8').match(/\$\('ch-world[\w-]*'\)/g)) assert.ok(html.includes('id="' + id.slice(3, -2) + '"'), id);
  assert.match(fs.readFileSync(path.join(__dirname, '..', 'app.js'), 'utf8'), /window\.pmrWorld\.count\(\)/);
});
