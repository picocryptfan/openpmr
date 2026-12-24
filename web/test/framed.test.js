'use strict';
// sec-fixes-3: the page inside another site's page. The first test reads the page's source; the second loads it in
// headless Chromium from two addresses of this computer, framed and by itself. OPENPMR_CHROMIUM names the browser, as the
// argument of tools/page-load.js does; with none found it fails, as that check does. Set but empty skips it: GitHub's
// web tests run under an address-space cap that stops Chromium, so its own step runs this file (pr-checks.yml).
const test = require('node:test');
const assert = require('node:assert/strict');
const fs = require('node:fs');
const http = require('node:http');
const os = require('node:os');
const path = require('node:path');
const { spawn } = require('node:child_process');
const WEB = path.join(__dirname, '..'), html = fs.readFileSync(path.join(WEB, 'index.html'), 'utf8');
const BROWSER = process.env.OPENPMR_CHROMIUM !== undefined ? process.env.OPENPMR_CHROMIUM
  : ['/usr/bin/chromium', '/usr/bin/chromium-browser', '/usr/bin/google-chrome'].find(p => fs.existsSync(p)) || '/usr/bin/chromium';

// Starts the browser and runs use(its DevTools port). A browser that is missing, or ends at any time before use is done,
// rejects at once with its last words; it and its profile are gone when this returns.
async function withBrowser(browser, use) {
  const prof = fs.mkdtempSync(path.join(os.tmpdir(), 'framed-'));
  const ch = spawn(browser, ['--headless=new', '--disable-gpu', '--no-first-run', '--no-default-browser-check', '--disable-features=IsolateOrigins,site-per-process',
    '--disable-site-isolation-trials', '--user-data-dir=' + prof, '--remote-debugging-port=0', 'about:blank'], { stdio: ['ignore', 'ignore', 'pipe'] });
  let err = '', timer;
  const ended = new Promise((_, reject) => {
    ch.once('error', e => reject(new Error('the browser did not start: ' + e.message)));
    ch.once('close', (code, sig) => reject(new Error('the browser ended by itself (' + (sig || 'exit ' + code) + '): ' + (err.trim().split('\n').pop() || 'it said nothing'))));
  });
  const port = new Promise((resolve, reject) => {
    ch.stderr.on('data', d => { err += d; const m = /DevTools listening on ws:\/\/[^:]+:(\d+)/.exec(err); if (m) resolve(m[1]); });
    timer = setTimeout(() => reject(new Error('no DevTools port in 15 s')), 15000);
  });
  port.catch(() => {});
  try { return await Promise.race([ended, port.then(p => { clearTimeout(timer); return use(p); })]); }
  finally {
    clearTimeout(timer);
    if (ch.pid !== undefined && ch.exitCode === null && ch.signalCode === null) {   // still running: an exit is still to come
      const gone = new Promise(r => ch.once('exit', r)), hard = setTimeout(() => ch.kill('SIGKILL'), 5000);
      ch.kill(); await gone; clearTimeout(hard);
    }
    fs.rmSync(prof, { recursive: true, force: true, maxRetries: 5 });
  }
}

test('the framing check is the page\'s first script, in its head, before anything that can open a port', () => {
  const scripts = [...html.matchAll(/<script\b([^>]*)>/g)];
  assert.equal(scripts[0][1], ' src="framed.js"');
  assert.ok(scripts[0].index < html.indexOf('</head>'), 'in the head: read before the body');
  assert.ok(scripts.every(m => /^ src="[\w-]+\.js"$/.test(m[1])), 'every script is a file of ours: none inline, async or deferred');
});

test('the page allows only its own scripts, the rule the desktop app has', () => {
  const csp = /http-equiv="Content-Security-Policy" content="([^"]*)"/.exec(html)[1], app = require('../../app/tauri.conf.json').app.security.csp;
  for (const k of ['script-src', 'worker-src']) assert.ok(csp.split('; ').includes(k + ' ' + app[k]), k + ' ' + app[k]);
  assert.doesNotMatch(html.replace(/<script[\s\S]*?<\/script>/g, ''), /<[^>]+\son[a-z]+\s*=\s*["']/, 'no inline handler, which the rule would stop');
});

test('refuse() takes the ports away, stops the load and shows the page\'s own address, without its query', () => {
  const { framed, refuse } = require('../framed.js');
  const made = [], node = tag => ({ tag, kids: [], append(...k) { this.kids.push(...k); }, remove() {} });
  let stopped = 0;
  const w = { navigator: { serial: {}, usb: {} }, stop() { stopped++; }, location: { href: 'https://us.example/openpmr/?stock-restore#tune=1' },
    document: { createElement: t => { const e = node(t); made.push(e); return e; }, querySelectorAll: () => [], documentElement: node('html') } };
  w.self = w; w.top = {};
  assert.equal(framed(w), true);
  refuse(w);
  assert.deepEqual([w.navigator.serial, w.navigator.usb, stopped], [undefined, undefined, 1]);
  assert.equal(made.find(e => e.tag === 'a').href, 'https://us.example/openpmr/');
  w.top = w;
  assert.equal(framed(w), false);
});

test('a browser that ends at once, or is missing, fails the check in seconds and says why', { timeout: 20000 }, async t => {
  const dir = fs.mkdtempSync(path.join(os.tmpdir(), 'framed-stub-')), stub = path.join(dir, 'browser');
  t.after(() => fs.rmSync(dir, { recursive: true, force: true }));
  fs.writeFileSync(stub, '#!/bin/sh\necho "no sandbox here" >&2\nexit 1\n', { mode: 0o755 });
  const never = () => assert.fail('there is no browser to use'), from = Date.now();
  await assert.rejects(withBrowser(stub, never), /^Error: the browser ended by itself \(exit 1\): no sandbox here$/);
  await assert.rejects(withBrowser(path.join(dir, 'none'), never), /^Error: the browser did not start: spawn .*none ENOENT$/);
  // one that opens its port and then ends, while the check waits on it
  fs.writeFileSync(stub, '#!/bin/sh\necho "DevTools listening on ws://127.0.0.1:9/x" >&2\nsleep 0.3\nkill -9 $$\n', { mode: 0o755 });
  await assert.rejects(withBrowser(stub, () => new Promise(() => {})), /the browser ended by itself \(SIGKILL\)/);
  assert.ok(Date.now() - from < 10000, 'in seconds');
});

test('in Chromium: framed by another address it loads nothing and has no port; by itself it runs', { skip: BROWSER ? false : 'OPENPMR_CHROMIUM is empty', timeout: 60000 }, async t => {
  const got = [];
  const ours = http.createServer((q, r) => {
    const f = path.join(WEB, path.basename(new URL(q.url, 'http://x').pathname) || 'index.html');
    got.push(path.basename(f));
    if (!fs.existsSync(f)) { r.writeHead(404).end(); return; }
    r.writeHead(200, { 'content-type': f.endsWith('.js') ? 'text/javascript' : 'text/html' }).end(fs.readFileSync(f));
  });
  await new Promise(r => ours.listen(0, '127.0.0.1', r));
  const page = 'http://127.0.0.1:' + ours.address().port + '/index.html';
  const other = http.createServer((q, r) => r.writeHead(200, { 'content-type': 'text/html' }).end('<iframe allow="serial; usb; bluetooth" src="' + page + '"></iframe>'));
  await new Promise(r => other.listen(0, '127.0.0.1', r));
  t.after(() => { ours.closeAllConnections(); other.closeAllConnections(); ours.close(); other.close(); });
  await withBrowser(BROWSER, port => check(port, { got, page, other }));
});

async function check(port, { got, page, other }) {
  const tab = (await (await fetch('http://127.0.0.1:' + port + '/json/list')).json()).find(x => x.type === 'page');
  const ws = new WebSocket(tab.webSocketDebuggerUrl);
  await new Promise(r => { ws.onopen = r; });
  let id = 0, loaded = () => {}, contexts = [];
  const pend = new Map();
  ws.onmessage = ev => {
    const m = JSON.parse(ev.data);
    if (m.id) { pend.get(m.id)(m.result || {}); pend.delete(m.id); }
    if (m.method === 'Page.loadEventFired') loaded();
    if (m.method === 'Runtime.executionContextCreated') contexts.push(m.params.context);
    if (m.method === 'Runtime.executionContextsCleared') contexts = [];
  };
  const send = (method, params = {}) => new Promise(r => { pend.set(++id, r); ws.send(JSON.stringify({ id, method, params })); });
  await send('Runtime.enable'); await send('Page.enable');
  const open = async url => { got.length = 0; const l = new Promise(r => { loaded = r; }); await send('Page.navigate', { url }); await l; await new Promise(r => setTimeout(r, 500)); };
  const LOOK = '[!!navigator.serial, typeof window.Oproto, document.body.innerText, document.scripts.length]';
  const ask = async contextId => (await send('Runtime.evaluate', { expression: LOOK, returnByValue: true, contextId })).result.value;

  await open('http://localhost:' + other.address().port + '/');
  const inner = contexts.find(c => c.origin === new URL(page).origin);
  assert.ok(inner, 'the frame did load: ' + contexts.map(c => c.origin).join(' '));
  const [serial, oproto, text, scripts] = await ask(inner.id);
  assert.deepEqual([serial, oproto, scripts], [false, 'undefined', 1]);
  assert.match(text, /does not run inside another page[\s\S]*Open OpenPMR by itself/);

  await open(page);
  const top = await ask(contexts.find(c => c.origin === new URL(page).origin).id);
  assert.deepEqual([top[0], top[1]], [true, 'object'], 'by itself: the port and the app');
  assert.ok(top[3] > 70 && got.includes('app.js') && !/does not run inside/.test(top[2]));
}
