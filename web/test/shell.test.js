'use strict';
// The page's shell: its name (OpenPMR, 4 Dec 2026), and the addresses it may reach for firmware on GitHub, in the
// browser (the page's own CSP) and in the native app (Tauri's CSP) (app-fixes, 7 Dec 2026).
const test = require('node:test');
const assert = require('node:assert/strict');
const fs = require('node:fs'), path = require('node:path');
const read = f => fs.readFileSync(path.join(__dirname, '..', '..', f), 'utf8');
const html = read('web/index.html'), conf = JSON.parse(read('app/tauri.conf.json'));

test('the name is OpenPMR: title, heading, the native window and product; no "web app" a user sees', () => {
  assert.equal((html.match(/<title>([^<]*)<\/title>/) || [])[1], 'OpenPMR');
  assert.match((html.match(/<h1>([\s\S]*?)<\/h1>/) || [])[1], /^OpenPMR\b/);
  const shown = html.replace(/<!--[\s\S]*?-->/g, '').replace(/<script[\s\S]*?<\/script>/g, '');
  assert.doesNotMatch(shown, /web app/i);
  assert.equal(conf.productName, 'OpenPMR');
  assert.ok(conf.app.windows.every(w => w.title === 'OpenPMR'));
  // the name the page gives the radio in HELLO, which the radio shows when it asks to allow control
  for (const f of ['web/app.js', 'web/link.js']) assert.doesNotMatch(read(f), /'web app/, f);
});

test('the firmware list and files on GitHub are allowed by the page\'s CSP and the native app\'s', () => {
  const meta = (html.match(/http-equiv="Content-Security-Policy" content="([^"]*)"/) || [])[1] || '';
  const connect = (meta.split(';').map(s => s.trim()).find(s => s.startsWith('connect-src ')) || '').split(/\s+/);
  for (const h of ['https://api.github.com', 'https://release-assets.githubusercontent.com', 'https://objects.githubusercontent.com'])
    assert.ok(connect.includes(h), 'page CSP lacks ' + h);
  assert.match(conf.app.security.csp['connect-src'], /(^|\s)https:(\s|$)/);
});
