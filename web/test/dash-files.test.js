'use strict';
// Files on the page inside Dashboard: which keys save or open one, and a restore there. The whole way, with real downloads
// and file fields, is in app/connector/tests/webview.py.
const { test } = require('node:test');
const assert = require('node:assert/strict');
const fs = require('node:fs'), path = require('node:path');
const L = require('../link.js'), S = require('../settings.js'), C = require('../channels.js');
const read = f => fs.readFileSync(path.join(__dirname, '..', f), 'utf8');

test('every key that saves or opens a file carries .saves, so none shows where files do not work', () => {
  const html = read('index.html');
  // not shown there at all: the pictures' Send box, the stock radio's backup; the update's stand in lines that carry it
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

