// SPDX-License-Identifier: GPL-3.0-or-later
// app-ask: the page's own question (ask.js), and every place that asks, in a window as the desktop app's dialog plugin
// leaves it: window.confirm gives a promise and is refused. In test.13 to test.15 those places went on with no yes.
'use strict';
const test = require('node:test');
const assert = require('node:assert/strict');
const fs = require('node:fs');
const path = require('node:path');
const O = require('../oproto.js'), L = require('../link.js');
const { askRig, pluginWindow, anyDocument } = require('./fixtures/ask.js');
const web = path.join(__dirname, '..'), read = f => fs.readFileSync(path.join(web, f), 'utf8');
const flush = async () => { for (let i = 0; i < 12; i++) await new Promise(r => setImmediate(r)); };

test('only the named button is a yes; Cancel, Escape and a closed dialog are a no', async () => {
  const a = askRig();
  const run = async act => { const p = a.ask('Erase it all?', 'Erase'); assert.equal(a.words(), 'Erase it all?'); act(); const r = await p; await flush(); assert.equal(a.words(), null); return r; };
  assert.equal(await run(() => a.press('Erase')), true);
  assert.equal(await run(() => a.cancel()), false);
  assert.equal(await run(() => a.box.close()), false);
  let e; assert.equal(await run(() => { e = a.escape(); }), false);
  assert.deepEqual([e.prevented, e.stopped], [true, false], 'the one stop hears Escape too');
  assert.equal(a.title(), 'Erase?');
});

test('Cancel has the focus, a double click is no yes, and one question at a time', async () => {
  const a = askRig(), p = a.ask('First?', 'Go');
  assert.equal(a.doc.active, a.els['ask-no']);
  assert.equal(await a.ask('Second?', 'Go too'), false, 'asked while one is open: a no');
  assert.equal(a.words(), 'First?');
  a.press('Go', true); assert.equal(a.words(), 'First?', 'the second press of a double click');
  a.press('Go'); assert.equal(await p, true);
  // the first dialog's own close is told late: it doesn't answer the question that came next
  const q = a.ask('Third?', 'Go on'); await flush();
  assert.equal(a.words(), 'Third?'); a.press('Go on'); assert.equal(await q, true);
  assert.equal(await askRig({ noDialog: true }).ask('Old browser?', 'Go'), false);
});

test('no key reaches the page behind an open question: Space would key PTT there', async () => {
  const a = askRig();
  assert.equal(a.key(' ').stopped, false, 'none open: the page has its keys');
  const p = a.ask('Go?', 'Go');
  for (const k of [' ', 'ArrowUp', 'c', 'Enter']) { const e = a.key(k); assert.deepEqual([e.stopped, e.prevented], [true, true], k); }
  const own = a.key('Enter', a.els['ask-no']); assert.deepEqual([own.stopped, own.prevented], [true, false], 'the button keeps its own press');
  assert.equal(a.key('Enter', a.els['ask-no'], { repeat: true }).prevented, true, 'a key still held answers nothing');
  a.cancel(); await p;
  const menu = read('menu.js'); assert.match(menu, /if \(e\.defaultPrevented \|\|/, 'and Escape doesn\'t also leave the view');
});

test('the page has the dialog, and ask.js loads before every script that asks', () => {
  const html = read('index.html'), at = f => html.indexOf('<script src="' + f + '"></script>');
  assert.match(html, /<dialog id="question" role="alertdialog" aria-labelledby="ask-title" aria-describedby="ask-words">/);
  for (const id of ['question', 'ask-title', 'ask-words', 'ask-yes', 'ask-no']) assert.equal(html.split('id="' + id + '"').length, 2, id);
  for (const f of ['app.js', 'menu.js', 'settings-ui.js', 'wspr-ui.js', 'dfu-ui.js', 'stick-ui.js']) assert.ok(at('ask.js') > 0 && at('ask.js') < at(f), f);
});

// In the desktop app these three don't wait or don't show: every question goes through pmrAsk
const NATIVE = /(?:\b(?:window|self|root|globalThis|top|win)\s*(?:\?\.|\.)\s*|\[\s*['"`])(?:confirm|alert|prompt)\b/;
const BARE = /(?<![\w$.'"-])(?:confirm|alert|prompt)\s*\(/;
test('nothing in web/ uses the browser\'s confirm, alert or prompt', () => {
  const files = fs.readdirSync(web).filter(f => /\.(js|html)$/.test(f)), found = [];
  for (const f of files) read(f).split('\n').forEach((l, i) => {
    if (NATIVE.test(l) || (f !== 'settings.js' && BARE.test(l))) found.push(f + ':' + (i + 1) + ' ' + l.trim().slice(0, 80));
  });
  assert.ok(files.length > 80, 'the pages were read');
  assert.deepEqual(found, []);
  // settings.js calls the question it is handed, always waited for
  for (const l of read('settings.js').split('\n')) if (BARE.test(l) && !/^\s*\/\//.test(l)) assert.match(l, /await confirm\(/);
  for (const bad of ['if (!window.confirm(t)) return;', 'if (confirm(t))', 'window.alert(1)', 'const n = prompt("x");', "window['confirm'](t)"]) assert.ok(NATIVE.test(bad) || BARE.test(bad), bad);
});

// ---- the update page: dfu-ui.js over stand-ins for the work behind it; done: every write and "it is done" that went out ----
async function updatePage(o) {
  const a = askRig(), doc = anyDocument(), done = [], usb = {};
  const real = { S: require('../serial-update.js'), I: require('../fwimage.js'), F: require('../dfu-flow.js') };
  const rig = { a, $: doc.$, done, usb, upd: null, flow: null };
  class SerialUpdate {
    constructor() { rig.upd = this; this.backupId = 7; this.mark = {}; }
    async load() {} waiting() { return false; } stuck() { return false; } stockWaiting() { return true; } refusedFile() { return false; }
    async write(img, step, w) { done.push(['write', img, w.stock ? w.erase : !!w.older]); return {}; }
    async stockStarted() { done.push(['stock started']); }
  }
  class Flow {
    constructor() { rig.flow = this; this.dfu = { backup: {}, phase: '', dev: {} }; this.mark = null; }
    async refresh() { return null; } markHere() { return null; }
    async write(img) { done.push(['dfu', img]); }
  }
  const store = { persistent: true };
  const w = rig.window = { pmrAsk: a.ask, PmrDfu: { openStore: async () => store }, PmrFlow: Object.assign({}, real.F, { Flow }), Oproto: O,
    PmrSerial: Object.assign({}, real.S, { SerialUpdate, pathFor: () => 'serial', stockAsk: (i, erase) => 'STOCK? erase ' + erase }),
    PmrImage: Object.assign({}, real.I, { modelCheck: () => ({ no: '', ask: o.model || '' }), storeAsk: () => o.older || '', past9: () => false,
      checkFile: b => ({ ok: true, padded: b, info: { size: b.length, lastSector: 1 }, errs: [] }) }),
    PmrStock: { match: async () => null, recognise: async b => ({ ok: true, image: b, name: 'made-up stock', model: 6, variant: 255 }) },
    PmrRelink: { updateSession() {}, updateReconnect() {}, hold() {} } };
  rig.used = pluginWindow(w);
  new Function('window', 'document', 'navigator', 'location', read('dfu-ui.js'))(w, doc, { usb: { addEventListener: (t, f) => { usb[t] = f; } } }, { protocol: 'file:' });
  rig.session = () => ({ connected: true, access: O.Access.CONTROL, radio: { model: 6 }, has: () => true, on() { return this; } });
  rig.pick = (id, n) => doc.$(id).handlers.change({ target: { files: [{ name: n + '.bin', arrayBuffer: async () => new Uint8Array([n]).buffer }], value: '' } });
  await flush(); w.pmrViews.connected(rig.s = rig.session());
  await rig.pick('dfu-file', 1); await rig.pick('upd-stock-file', 9); await flush();
  return rig;
}
const FILE = r => r.pick('dfu-file', 2), LINK = r => { r.window.pmrViews.closed(); r.window.pmrViews.connected(r.session()); }, CONTROL = r => { r.s.access = O.Access.LISTEN; };
const GONE = r => { r.usb.disconnect({ device: r.flow.dfu.dev }); }, NEWDFU = r => { r.flow.dfu = { backup: {}, phase: '', dev: {} }; };
const PLACES = [
  { name: 'an unmarked image over the link', o: { model: 'MODEL?' }, press: 'upd-write', words: 'MODEL?', yes: 'Write this firmware', sends: ['write', new Uint8Array([1]), false], moves: { FILE, LINK, CONTROL } },
  { name: 'an older image over the link', o: { older: 'OLDER?' }, press: 'upd-write', words: 'OLDER?', yes: 'Write the older firmware', sends: ['write', new Uint8Array([1]), true], moves: { FILE, LINK, CONTROL } },
  { name: 'the stock firmware', o: {}, press: 'upd-stock-write', words: 'STOCK? erase false', yes: 'Write the stock firmware', sends: ['write', new Uint8Array([9]), false],
    moves: { STOCK: r => r.pick('upd-stock-file', 8), LINK, CONTROL, TICK: r => { r.$('upd-stock-erase').checked = true; } } },
  { name: 'the stock firmware and the erase', o: {}, first: r => { r.$('upd-stock-erase').checked = true; }, press: 'upd-stock-write', words: 'STOCK? erase true', yes: 'Erase and write the stock firmware',
    sends: ['write', new Uint8Array([9]), true], moves: { LINK, TICK: r => { r.$('upd-stock-erase').checked = false; } } },
  { name: 'the stock firmware has started', o: {}, press: 'upd-stock-seen', words: /^Has the radio started/, yes: 'It started: mark it done', sends: ['stock started'], moves: { LINK, MARK: r => { r.upd.mark = {}; } } },
  { name: 'an unmarked image through the updater', o: { model: 'MODEL?' }, press: 'dfu-write', words: 'MODEL?', yes: 'Write this firmware', sends: ['dfu', new Uint8Array([1])], moves: { FILE, GONE, NEWDFU } },
  { name: 'an older image through the updater', o: { older: 'OLDER?' }, press: 'dfu-write', words: 'OLDER?', yes: 'Write the older firmware', sends: ['dfu', new Uint8Array([1])], moves: { FILE, GONE, NEWDFU } },
];
for (const p of PLACES) test('update page, ' + p.name + ': nothing goes out before the yes, on a no, or when what was asked about changed', async () => {
  const open = async () => { const r = await updatePage(p.o); if (p.first) p.first(r); r.$(p.press).fire('click'); await flush(); return r; };
  const r = await open();
  assert.match(r.a.words() || 'no question', p.words instanceof RegExp ? p.words : new RegExp('^' + p.words.replace('?', '\\?') + '$'));
  assert.deepEqual([r.done, r.a.labels(), r.used], [[], [p.yes], []]);
  r.$(p.press).fire('click'); await flush(); assert.equal(r.a.shown.length, 1, 'pressed again: still one question');
  r.a.cancel(); await flush(); assert.deepEqual(r.done, [], 'a no');
  r.$(p.press).fire('click'); await flush(); r.a.escape(); await flush(); assert.deepEqual(r.done, [], 'Escape');
  r.$(p.press).fire('click'); await flush(); r.a.press(p.yes); await flush(); assert.deepEqual(r.done, [p.sends], 'the yes, once');
  for (const [what, move] of Object.entries(p.moves)) {
    const m = await open(); await move(m); await flush(); m.a.press(p.yes); await flush();
    assert.deepEqual(m.done, [], what + ' changed behind the question');
    assert.match(m.$('upd-why').textContent + m.$('dfu-why').textContent, /changed while the question was open/, what);
  }
});

test('update page: both questions, one after the other, and a no to either writes nothing', async () => {
  for (const id of ['upd-write', 'dfu-write']) for (const yes of [true, false]) {
    const r = await updatePage({ model: 'MODEL?', older: 'OLDER?' });
    r.$(id).fire('click'); await flush(); r.a.press('Write this firmware'); await flush();
    assert.equal(r.a.words(), 'OLDER?'); assert.deepEqual(r.done, []);
    if (yes) r.a.press('Write the older firmware'); else r.a.cancel();
    await flush(); assert.equal(r.done.length, yes ? 1 : 0);
  }
});

// ---- the update stick ----
async function stickPage(action) {
  const a = askRig(), doc = anyDocument(), calls = [], fw = { v: { ok: true, img: new Uint8Array(1), label: 'fw' } }, drives = [{ key: 'one', model: 'A', action }, { key: 'two', model: 'B', action }];
  const w = { pmrAsk: a.ask, PmrImage: { stickAsk: () => 'STICK?' }, pmrFirmware: { chosen: () => fw.v },
    PmrStick: { offer: d => ({ action: d.action, button: 'Write', say: '' }), listSay: () => '', driveLabel: () => '', confirmText: () => '', NEXT_STEPS: [], makeArgs: d => ({ key: d.key }) },
    __TAURI__: { core: { invoke: async (c, x) => { if (c === 'stick_list') return drives; calls.push(c); return c === 'stick_confirm' ? 'token' : 'Written.'; } } } };
  const used = pluginWindow(w);
  new Function('window', 'document', read('stick-ui.js'))(w, doc);
  await doc.$('stick-look').fire('click'); await flush();
  const radios = doc.made.filter(e => e.tagName === 'INPUT'); radios[0].fire('change');
  return { a, calls, used, fw, radios, $: doc.$ };
}
test('the update stick: no write and no format dialog before the page\'s yes', async () => {
  for (const [action, out] of [['write', ['stick_make']], ['format', ['stick_confirm', 'stick_make']]]) {
    const r = await stickPage(action), press = async () => { r.$('stick-write').fire('click'); await flush(); assert.equal(r.a.words(), 'STICK?'); };
    await press(); assert.deepEqual([r.calls, r.used], [[], []]); r.a.cancel(); await flush(); assert.deepEqual(r.calls, []);
    await press(); r.radios[1].fire('change'); r.a.press('Make the stick'); await flush(); assert.deepEqual(r.calls, [], 'another drive picked');
    await press(); r.fw.v = { ok: true, img: new Uint8Array(2), label: 'other' }; r.a.press('Make the stick'); await flush(); assert.deepEqual(r.calls, [], 'another file');
    assert.match(r.$('stick-say').textContent, /changed while the question was open/);
    await press(); r.a.press('Make the stick'); await flush(); assert.deepEqual(r.calls, out);
  }
});

// ---- Radio settings: a stand-in for settings.js that asks what it is handed and keeps what it then sends ----
async function settingsPage(kind) {
  const a = askRig(), doc = anyDocument(), sent = [], item = { item: 5, kind, label: 'Row', value: { text: '3' } };
  class Settings {
    constructor() { this.items = [item]; this.byId = new Map([[5, item]]); }
    async read() {} async rebound() {} async refresh() {} pages() { return []; } groups() { return []; } path() { return 'Menu, Row'; } fieldValue() { return '3'; }
    async change(s, id, raw, how, ask) { if (!(await ask('4'))) return { sent: false, ok: false, error: 'not one of its steps' }; sent.push('change'); return { sent: true, ok: true }; }
    async run(s, id, ask) { if (!(await ask('Replace every channel'))) return null; sent.push('run'); return item; }
    async stepButton(s, id, d, v, ask) { if (!(await ask('3'))) return { declined: true }; sent.push('step'); return { ok: true }; }
  }
  const w = { pmrAsk: a.ask, Oproto: O, OprotoSettings: Object.assign({}, require('../settings.js'), { Settings }),
    PmrFace: require('../face.js'), location: { hash: '' }, addEventListener() {} };
  const used = pluginWindow(w);
  new Function('window', 'document', 'location', read('settings-ui.js'))(w, doc, w.location);
  const s = { connected: true, access: O.Access.CONTROL, state: {}, has: () => false, on() { return this; }, request: async () => ({}) };
  w.pmrViews.connected(s); await doc.$('set-read').fire('click'); await flush();
  const tr = { dataset: { item: '5' }, querySelector: () => null }, target = more => ({ dataset: more.dataset, value: more.value, closest: q => (q === 'tr' ? tr : q.startsWith('a[') ? null : target(more)) });
  const act = { change: () => doc.$('set-tree').handlers.change({ target: target({ value: '3.7', dataset: { act: 'value' } }) }), press: () => doc.$('set-tree').handlers.click({ target: target({ dataset: { act: 'up' } }) }) };
  return { a, sent, used, s, item, act, $: doc.$ };
}
test('Radio settings: a rounded value, an action and a TX step wait for the page\'s yes, and for what was asked to stand', async () => {
  for (const [kind, how, yes, out] of [[1, 'change', 'Send 4', 'change'], [5, 'press', 'Go ahead: Row', 'run'], [1, 'press', 'Change Row', 'step']]) {
    const r = await settingsPage(kind), press = async () => { r.act[how](); await flush(); assert.ok(r.a.words(), out + ' asks'); assert.deepEqual([r.sent, r.used], [[], []]); };
    await press(); r.a.cancel(); await flush(); assert.deepEqual(r.sent, [], out);
    await press(); r.s.access = O.Access.LISTEN; r.a.press(yes); await flush(); assert.deepEqual(r.sent, [], out + ': control lost'); r.s.access = O.Access.CONTROL;
    await press(); r.item.value = { text: '9' }; r.a.press(yes); await flush(); assert.deepEqual(r.sent, [], out + ': the row moved');
    await press(); r.a.press(yes); await flush(); assert.deepEqual(r.sent, [out]);
  }
});

test('two radios on USB: the page asks which, and a no connects to none', async () => {
  const a = askRig(), window = { pmrAsk: a.ask }, used = pluginWindow(window), cut = read('app.js').match(/\n  async function choosePort\(ports\) \{[\s\S]*?\n  \}\n/);
  assert.ok(cut, 'choosePort is found');
  const choose = new Function('window', 'return ' + cut[0].trim())(window), ports = [{ path: '/dev/a', serial: 'A2' }, { path: '/dev/b' }];
  const pick = () => L.NativeTransport.pick(choose, { invoke: async () => ports });
  const p = pick(); await flush();
  assert.deepEqual([a.labels(), used], [['Connect to /dev/a, serial A2', 'Connect to /dev/b'], []]);
  a.press('Connect to /dev/b'); assert.equal((await p).port, ports[1]);
  const q = pick(); await flush(); a.cancel(); await assert.rejects(q, /No radio picked/);
});
