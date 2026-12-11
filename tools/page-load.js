// Loads web/index.html in headless Chromium and fails on any uncaught script error or console error.
// Two cases: as is (then Try the demo, Ask for control, and the demo radio's frequency must show), and with
// Web Serial absent. In the first, once control is held, Hold to transmit must sit inside the viewport at
// 1366x768 and 390x844, scrolled to the page's foot (app-strip: the strip docks at the top or the bottom). A page counts as working only once rendered with no script error: the 282 node tests
// passed while app.js threw at load in test.10, because none of them loads the page.
// Usage: timeout 120 node tools/page-load.js [chromium]   Prints one summary line; exit 0 only when both cases pass.
'use strict';
const { spawn } = require('node:child_process');
const fs = require('node:fs');
const path = require('node:path');
const browser = process.argv[2] || '/usr/bin/chromium';
const page = 'file://' + path.resolve(__dirname, '..', 'web', 'index.html');
const base = process.env.CLAUDE_JOB_DIR ? path.join(process.env.CLAUDE_JOB_DIR, 'tmp') : path.resolve(__dirname, '..', 'build');
fs.mkdirSync(base, { recursive: true });
const prof = fs.mkdtempSync(path.join(base, 'wl-profile-'));
const ch = spawn(browser, ['--headless=new', '--disable-gpu', '--no-first-run', '--no-default-browser-check',
  '--user-data-dir=' + prof, '--remote-debugging-port=0', 'about:blank'], { stdio: ['ignore', 'ignore', 'pipe'] });
const wait = ms => new Promise(r => setTimeout(r, ms));
const finish = (code, line) => {   /* the profile goes once Chromium has exited */
  console.log(line);
  const t = setTimeout(() => process.exit(code), 5000);
  ch.once('exit', () => { clearTimeout(t); fs.rmSync(prof, { recursive: true, force: true }); process.exit(code); });
  ch.kill();
};

const CASES = {
  'as is': { serial: true },
  'no Web Serial': { serial: false },
};

(async () => {
  const port = await new Promise((resolve, reject) => {
    let err = '';
    ch.stderr.on('data', d => { err += d; const m = /DevTools listening on ws:\/\/[^:]+:(\d+)/.exec(err); if (m) resolve(m[1]); });
    ch.once('error', e => reject(new Error('chromium did not start: ' + e.message)));
    setTimeout(() => reject(new Error('no DevTools port in 15 s')), 15000);
  });
  const target = (await (await fetch(`http://127.0.0.1:${port}/json/list`)).json()).find(t => t.type === 'page');
  const ws = new WebSocket(target.webSocketDebuggerUrl);
  await new Promise(r => { ws.onopen = r; });
  let id = 0, loaded = null;
  const pend = new Map(), errs = [];
  ws.onmessage = ev => {
    const m = JSON.parse(ev.data);
    if (m.id && pend.has(m.id)) { pend.get(m.id)(m); pend.delete(m.id); }
    if (m.method === 'Runtime.exceptionThrown') {
      const d = m.params.exceptionDetails;
      errs.push(((d.exception && d.exception.description) || d.text).split('\n')[0] + (d.url ? ' (' + path.basename(d.url) + ':' + (d.lineNumber + 1) + ')' : ''));
    }
    if (m.method === 'Runtime.consoleAPICalled' && (m.params.type === 'error' || m.params.type === 'assert'))
      errs.push('console.' + m.params.type + ': ' + m.params.args.map(a => a.value !== undefined ? a.value : a.description).join(' '));
    if (m.method === 'Log.entryAdded' && m.params.entry.level === 'error') errs.push('log: ' + m.params.entry.text);
    if (m.method === 'Page.loadEventFired' && loaded) loaded();
  };
  const send = (method, params = {}) => new Promise(r => { const i = ++id; pend.set(i, r); ws.send(JSON.stringify({ id: i, method, params })); });
  const evaluate = async expr => ((await send('Runtime.evaluate', { expression: expr, returnByValue: true })).result || {}).result || {};
  await send('Runtime.enable');
  await send('Log.enable');
  await send('Page.enable');
  const results = [];
  for (const [name, c] of Object.entries(CASES)) {
    const script = c.serial ? '' : 'delete Navigator.prototype.serial; delete navigator.serial;';
    const added = script ? (await send('Page.addScriptToEvaluateOnNewDocument', { source: script })).result.identifier : null;
    errs.length = 0;
    const load = new Promise((resolve, reject) => { loaded = resolve; setTimeout(() => reject(new Error(name + ': no load event in 15 s')), 15000); });
    await send('Page.navigate', { url: page });
    await load;
    await wait(500);
    let problem = errs.length ? errs[0] : '';
    if (!problem && !c.serial) {
      const v = (await evaluate(`[('serial' in navigator), document.getElementById('no-serial').hidden]`)).value || [];
      if (v[0] !== false) problem = 'Web Serial still present';
      else if (v[1] !== false) problem = 'the no-Web-Serial notice did not show';
    }
    if (!problem) {   /* Try the demo, Ask for control when offered, then the frequency must show */
      await evaluate(`document.getElementById('demo').click()`);
      let freq = '';
      for (let i = 0; i < 40 && !errs.length; i++) {
        await wait(250);
        freq = (await evaluate(`(() => { const a = document.getElementById('ask'); if (a && !a.hidden && !a.disabled && !a.dataset.clicked) { a.dataset.clicked = 1; a.click(); }
          return document.getElementById('freq').value; })()`)).value || '';
        if (/^\d+\.\d{3}\.\d{3}$/.test(freq)) break;
      }
      if (errs.length) problem = errs[0];
      else if (!/^\d+\.\d{3}\.\d{3}$/.test(freq)) problem = 'the demo radio did not answer in 10 s (frequency "' + freq + '")';
    }
    if (!problem && c.serial) {   /* app-strip: Allow on the demo radio's screen, then PTT in view at both sizes */
      let held = false;
      for (let i = 0; i < 40 && !held; i++) {
        await wait(250);
        held = (await evaluate(`(() => { const b = document.getElementById('op-accept'); if (b && !b.hidden && b.offsetParent) b.click();
          return document.body.classList.contains('held'); })()`)).value;
      }
      if (!held) problem = 'control not held in 10 s (no body.held)';
      for (const [w, h, mobile] of held ? [[1366, 768, false], [390, 844, true]] : []) {
        await send('Emulation.setDeviceMetricsOverride', { width: w, height: h, deviceScaleFactor: 1, mobile });
        await wait(300);
        await evaluate(`scrollTo(0, document.documentElement.scrollHeight)`);   // at the page's foot, far from where the strip sits
        await wait(600);
        const r = (await evaluate(`(() => { const b = document.getElementById('ptt').getBoundingClientRect(), v = window.visualViewport;
          return [b.top, b.bottom, b.left, b.right, v.width, v.height, document.getElementById('ptt').disabled]; })()`)).value || [];
        if (!(r[0] >= 0 && r[1] <= r[5] && r[2] >= 0 && r[3] <= r[4] && r[6] === false)) { problem = `PTT not in view at ${w}x${h}: ` + JSON.stringify(r.map(x => typeof x === 'number' ? Math.round(x) : x)); break; }
      }
      await send('Emulation.clearDeviceMetricsOverride');
      if (!problem && errs.length) problem = errs[0];
    }
    if (added) await send('Page.removeScriptToEvaluateOnNewDocument', { identifier: added });
    results.push(problem ? 'FAIL ' + name + ': ' + problem.slice(0, 160) : 'ok ' + name);
  }
  ws.close();
  const bad = results.filter(r => r.startsWith('FAIL')).length;
  finish(bad ? 1 : 0, 'page load: ' + (bad ? bad + ' of ' + results.length + ' cases failed' : 'pass, ' + results.length + ' cases') + '; ' + results.join('; '));
})().catch(e => finish(1, 'page load: FAIL ' + e.message));
