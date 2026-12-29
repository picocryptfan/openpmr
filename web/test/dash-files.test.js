'use strict';
// Files on the page inside Dashboard: which keys save or open one, and a restore there. The whole way, with real downloads
// and file fields, is in app/connector/tests/webview.py.
const { test } = require('node:test');
const assert = require('node:assert/strict');
const fs = require('node:fs'), path = require('node:path');
const L = require('../link.js'), S = require('../settings.js'), C = require('../channels.js');
const read = f => fs.readFileSync(path.join(__dirname, '..', f), 'utf8');
const VOX = 16890, LOCK = 16553, VOLUME = 4154;

test('every key that saves or opens a file carries .saves, so none shows where files do not work', () => {
  const html = read('index.html');
  // never shown inside Dashboard at all: the pictures' Send box, the stock radio's backup, the update
  const never = ['sstv-file', 'sb-file', 'sr-file', 'upd-stock-file', 'dfu-file', 'upd-file'];
  const fields = [...html.matchAll(/<label([^>]*)>[^<]*<input[^>]*type="file"[^>]*>/g)].map(m => [m[0].match(/id="([^"]+)"/)[1], /\bsaves\b/.test(m[1])]);
  for (const [id, has] of fields) assert.ok(has || never.includes(id), id);
  assert.equal(fields.filter(f => f[1]).length, 7);
  for (const id of ['ch-export', 'ch-chirp', 'ch-backup', 'log-export', 'log-pota', 'set-backup', 'sstv-save', 'wefax-save', 'sweep-csv', 'ct-export', 'report-save']) {
    assert.match(html.match(new RegExp('<button[^>]*id="' + id + '"[^>]*>'))[0], /class="saves"/, id);
  }
  // a script with a download of its own is one of these; a new one has to say where its key stands
  const known = ['app.js', 'contest-ui.js', 'devreport.js', 'log-ui.js', 'nbems-ui.js', 'settings-ui.js', 'sstv-ui.js', 'stockbackup-ui.js', 'stockrestore-ui.js', 'sweep-ui.js', 'update-ui.js', 'wefax-ui.js'];
  const got = fs.readdirSync(path.join(__dirname, '..')).filter(f => f.endsWith('.js') && /\.download = |, download: /.test(read(f)));
  assert.deepEqual(got.sort(), known);
  for (const f of ['sweep-ui.js', 'sstv-ui.js', 'nbems-ui.js']) assert.match(read(f), /'saves'/, f);
});

const change = (item, value, label) => ({ item, value, label: 'Menu / ' + label });
test('a settings file there: what turns a sending off first, then what needs the finger, and nothing that turns one on', () => {
  const plan = { changes: [change(VOLUME, 7, 'Volume'), change(LOCK, 0, 'TX lock'), change(VOX, 20, 'VOX'), change(16928, 0, 'APRS beacon'), change(4101, 1, 'Next')] };
  const said = S.forDash(plan, L.BY_ITSELF, L.HOLDS_TX);
  assert.deepEqual(plan.changes.map(c => c.item), [16928, LOCK, VOLUME, 4101]);
  assert.match(said, /: VOX\. Turn that on at the radio/);
  assert.equal(S.forDash({ changes: [change(VOLUME, 7, 'Volume')] }, L.BY_ITSELF, L.HOLDS_TX), '');
});

test('the rows that need a finger are the ones the program behind the page asks one for', () => {
  const rs = fs.readFileSync(path.join(__dirname, '..', '..', 'app', 'link', 'src', 'hub.rs'), 'utf8');
  assert.deepEqual(L.HOLDS_TX, rs.match(/pub const HOLDS_TX: &\[u16\] = &\[([^\]]+)\]/)[1].split(',').map(Number));
});

const held = () => Object.assign(new Error('x'), { code: 5, why: 'VOX is on and may transmit by itself, so nothing was changed.', held: true });
test('a restore stops at the first change that is held back, and says what it did', async () => {
  const run = async (at, more) => {
    const s = new S.Settings(), sent = [];
    s.set = async (_, item, value) => { sent.push(item); if (sent.length > at) throw more || held(); return { value: { value, text: String(value) } }; };
    const r = await s.restore({ stops: 0 }, { changes: [change(1, 1, 'A'), change(2, 2, 'B'), change(3, 3, 'C')] }, () => true);
    return [sent.length, S.restored(r)];
  };
  assert.deepEqual(await run(0), [1, 'VOX is on and may transmit by itself, so nothing was changed. Then open the file again.']);
  assert.deepEqual(await run(1), [2, 'Set 1. Then it stopped, as the radio sends or may send by itself; the rest is as it was. Open the file again to set it.']);
  const [n, text] = await run(1, new Error('no'));   // any other refusal is that row's alone
  assert.equal(n, 3);
  assert.match(text, /^Set 1; refused: Menu \/ B \(no\), Menu \/ C \(no\)\.$/);
});

test('writing channels stops there too, and keeps what was not written', async () => {
  const stored = [0, 1, 2].map(index => ({ index, rx_hz: 146520000 })), work = stored.map(c => Object.assign({}, c, { name: 'N' + c.index }));
  let n = 0;
  const out = await C.writeChanged({ request: async (_, f) => { if (n++) throw held(); return Object.assign({}, f); } }, stored, work, '1.1', null);
  assert.equal(n, 2);
  assert.deepEqual([out.stored.map(c => c.index), out.errors, /^VOX is on/.test(out.stopped)], [[0], [], true]);
  assert.deepEqual(C.changed(stored, work).map(c => c.index), [1, 2]);
});
