// Walks web/index.html in headless Chromium at 1280x800 and 390x844: starts the demo, asks for and
// allows control, then visits each <section> and does its first harmless action. Prints JSON lines of
// faults per section and width and writes screenshots to OUTDIR.
// Usage: timeout 300 node tools/web-walk.js OUTDIR [chromium] [width: 1280 or 390]
'use strict';
const { spawn } = require('node:child_process');
const fs = require('node:fs');
const path = require('node:path');
const out = path.resolve(process.argv[2] || 'walk-out');
const browser = process.argv[3] || '/usr/bin/chromium';
const url = 'file://' + path.resolve(__dirname, '../web/index.html');
const ACT = { cw: 'cw-clear', koch: 'koch-play', channels: 'ch-read', ft8: 'ft8-clear', wefax: 'wefax-add', js8: 'js8-clear',
  dec: 'dec-clear', sats: 'sat-list-btn', log: 'log-new', settings: 'set-read', access: 'ask', operator: 'op-accept' };
fs.mkdirSync(out, { recursive: true });
const prof = fs.mkdtempSync(path.join(out, 'profile-'));
const ch = spawn(browser, ['--headless=new', '--disable-gpu', '--no-first-run', '--user-data-dir=' + prof,
  '--remote-debugging-port=0', 'about:blank'], { stdio: ['ignore', 'ignore', 'pipe'] });
const wait = ms => new Promise(r => setTimeout(r, ms));
const done = code => { ch.once('exit', () => { fs.rmSync(prof, { recursive: true, force: true }); process.exit(code); }); ch.kill(); };
const PROBE = `(label, act) => {
  const secs = [...document.querySelectorAll('section')];
  const s = secs.find(x => (x.id || x.getAttribute('aria-label')) === label);
  if (!s) return { missing: true };
  const vis = !!(s.offsetParent || s.getClientRects().length);
  const r = { visible: vis, acted: null, faults: [] };
  if (!vis) return r;
  s.scrollIntoView();
  if (act) { const b = document.getElementById(act); r.acted = b && !b.hidden && !b.disabled ? (b.click(), act) : 'not clickable: ' + act; }
  return r;
}`;
const MEASURE = `(label) => {
  const s = [...document.querySelectorAll('section')].find(x => (x.id || x.getAttribute('aria-label')) === label);
  const f = [], W = innerWidth, name = e => e.tagName.toLowerCase() + (e.id ? '#' + e.id : '') + (e.className && typeof e.className === 'string' ? '.' + e.className.split(' ')[0] : '');
  if (document.documentElement.scrollWidth > W) f.push('page wider than window: ' + document.documentElement.scrollWidth + ' > ' + W);
  const els = [...s.querySelectorAll('*')].filter(e => e.getClientRects().length && getComputedStyle(e).visibility !== 'hidden');
  const wide = els.filter(e => { const b = e.getBoundingClientRect(); return b.right > W + 1 && !e.closest('[style*="overflow"],.scroll') && getComputedStyle(e).position !== 'fixed'; });
  if (wide.length) f.push('past the right edge: ' + wide.slice(0, 3).map(name).join(', ') + (wide.length > 3 ? ' +' + (wide.length - 3) : ''));
  const clip = els.filter(e => { const c = getComputedStyle(e); return e.scrollWidth > e.clientWidth + 1 && e.clientWidth > 0 && /hidden|clip/.test(c.overflowX) && !/^(canvas|svg)$/i.test(e.tagName); });
  if (clip.length) f.push('text cut off: ' + clip.slice(0, 3).map(name).join(', '));
  const ctl = els.filter(e => /^(button|input|select|textarea)$/i.test(e.tagName) && e.type !== 'hidden' && e.type !== 'file');
  const rc = ctl.map(e => e.getBoundingClientRect()), ov = []; for (let i = 0; i < ctl.length; i++) for (let j = i + 1; j < ctl.length; j++) { const a = rc[i], b = rc[j]; if (a.width < 1 || b.width < 1) continue;
    const w = Math.min(a.right, b.right) - Math.max(a.left, b.left), h = Math.min(a.bottom, b.bottom) - Math.max(a.top, b.top);
    if (w > 2 && h > 2 && !ctl[i].contains(ctl[j]) && !ctl[j].contains(ctl[i])) ov.push(name(ctl[i]) + '/' + name(ctl[j])); }
  if (ov.length) f.push('controls overlap: ' + ov.slice(0, 3).join(', '));
  const r = s.getBoundingClientRect();
  return { faults: f, rect: { x: r.left + scrollX, y: r.top + scrollY, w: r.width, h: Math.min(r.height, 1600) } };
}`;
(async () => {
  const port = await new Promise((resolve, reject) => {
    let err = ''; ch.stderr.on('data', d => { err += d; const m = /DevTools listening on ws:\/\/[^:]+:(\d+)/.exec(err); if (m) resolve(m[1]); });
    setTimeout(() => reject(new Error('no DevTools port in 15 s')), 15000);
  });
  const pg = (await (await fetch(`http://127.0.0.1:${port}/json/list`)).json()).find(t => t.type === 'page');
  const ws = new WebSocket(pg.webSocketDebuggerUrl); await new Promise(r => { ws.onopen = r; });
  let id = 0, cur = 'load'; const pend = new Map(); let ev = [];
  ws.onmessage = e => { const m = JSON.parse(e.data); if (m.id && pend.has(m.id)) { pend.get(m.id)(m); pend.delete(m.id); return; }
    const p = m.params || {};
    if (m.method === 'Runtime.exceptionThrown') ev.push([cur, 'uncaught: ' + ((p.exceptionDetails.exception && p.exceptionDetails.exception.description) || p.exceptionDetails.text).split('\n')[0]]);
    if (m.method === 'Runtime.consoleAPICalled' && /error|warning/.test(p.type)) ev.push([cur, 'console.' + p.type + ': ' + p.args.map(a => a.value || a.description).join(' ').slice(0, 200)]);
    if (m.method === 'Log.entryAdded' && /error|warning/.test(p.entry.level)) ev.push([cur, 'log.' + p.entry.level + ': ' + p.entry.text.slice(0, 160) + ' ' + (p.entry.url || '').slice(-60)]);
    if (m.method === 'Network.loadingFailed') ev.push([cur, 'load failed: ' + (p.errorText || '') + ' ' + (p.blockedReason || '')]); };
  const send = (method, params = {}) => new Promise(r => { const i = ++id; pend.set(i, r); ws.send(JSON.stringify({ id: i, method, params }));
    setTimeout(() => { if (pend.delete(i)) { ev.push([cur, 'no answer in 20 s: ' + method]); r({}); } }, 20000); });
  const ev1 = async (expr) => { const r = (await send('Runtime.evaluate', { expression: expr, returnByValue: true, awaitPromise: true })).result; return r.result ? r.result.value : undefined; };
  for (const m of ['Runtime', 'Log', 'Network', 'Page']) await send(m + '.enable');
  const click = id => ev1(`(()=>{const b=document.getElementById('${id}');if(b&&!b.hidden&&!b.disabled){b.click();return true}return false})()`);
  const only = process.argv[4];
  for (const [w, h] of [[1280, 800], [390, 844]].filter(x => !only || String(x[0]) === only)) {
    await send('Emulation.setDeviceMetricsOverride', { width: w, height: h, deviceScaleFactor: 1, mobile: w < 600 });
    cur = 'load'; ev = [];
    await send('Page.navigate', { url }); await wait(1500);
    const labels = await ev1(`[...document.querySelectorAll('section')].map(x => x.id || x.getAttribute('aria-label'))`);
    cur = 'start'; const steps = [];
    steps.push('demo:' + await click('demo')); await wait(800);
    steps.push('ask:' + await click('ask')); await wait(800);
    steps.push('allow:' + await click('op-accept'));
    for (let i = 0; i < 24 && !await ev1("['sstv','wefax','js8','gps','keys','dec','sats','dsp'].every(i=>!document.getElementById(i).hidden)"); i++) await wait(500);   // the capability bits arrive after Allow
    await wait(500);
    console.log(JSON.stringify({ width: w, sections: labels.length, start: steps, startEvents: ev.splice(0).map(e => e[1]) }));
    for (const label of labels) {
      cur = label;
      const p = await ev1(`(${PROBE})(${JSON.stringify(label)}, ${JSON.stringify(ACT[label] || null)})`);
      await wait(500);
      const row = { width: w, section: label, visible: p.visible, acted: p.acted, faults: [] };
      if (p.visible) {
        const m = await ev1(`(${MEASURE})(${JSON.stringify(label)})`); row.faults.push(...m.faults);
        const shot = await send('Page.captureScreenshot', { format: 'png' });
        if (shot.result) fs.writeFileSync(path.join(out, `${w}-${label.replace(/\W+/g, '_')}.png`), Buffer.from(shot.result.data, 'base64'));
      }
      row.faults.push(...ev.filter(e => e[0] === label).map(e => e[1])); ev = ev.filter(e => e[0] !== label);
      row.t = Date.now() % 1000000; console.log(JSON.stringify(row));
    }
    if (ev.length) console.log(JSON.stringify({ width: w, other: ev.map(e => e.join(' | ')) }));
  }
  ws.close(); done(0);
})().catch(e => { console.log('FAIL ' + e.message); done(1); });
