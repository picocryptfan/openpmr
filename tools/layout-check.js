// The app's layout in every view (docs/app-nav-design.md §6 job 1): loads web/index.html in headless Chromium, takes
// the demo radio with control held (as tools/page-load.js does), then shows each view at 1366x768 and 390x844, light
// and dark, with the browser's default text at 16 and 24 px (Chromium's Page.setFontSizes), scrolled to the page's
// foot. In each it finds: the page scrolling sideways; a panel (the side list, the view, the scope, the strip, the
// bottom bar) wider inside than its box; Hold to transmit outside the screen or covered. nav-strip: at 16 px the strip
// at most 90 px tall on a laptop and 170 px on a phone; on a phone each sheet (opened by its button or the dial) ends
// above the strip and inside the screen, leaves Hold to transmit uncovered, and closes on Esc and on a tap outside, but
// not on Esc while keyed; keyed (Hold to transmit's aria-pressed set by hand, nothing sent), the strip shows Forward and
// SWR in place of Signal. The columns scroll inside the shell, so each is scrolled to its foot. A page without views
// (before nav-shell) counts as one view. The demo radio's settings are read first, so their rows are in the Settings view. Failures in KNOWN are listed and allowed, each with the job that fixes it;
// any other fails the run.
// Usage: timeout 240 node tools/layout-check.js [--page FILE] [--shots DIR] [--prefix NAME] [--list FILE] [chromium]
// Prints one summary line (and each new failure); exit 0 only when every failure is a known one.
'use strict';
const { spawn } = require('node:child_process');
const fs = require('node:fs');
const path = require('node:path');
const args = process.argv.slice(2), opt = name => { const i = args.indexOf(name); return i < 0 ? null : args.splice(i, 2)[1]; };
const pageFile = opt('--page') || path.resolve(__dirname, '..', 'web', 'index.html');
const shots = opt('--shots'), listFile = opt('--list'), prefix = opt('--prefix') || 'nst';
const browser = args[0] || '/usr/bin/chromium';
const page = 'file://' + path.resolve(pageFile);
const base = process.env.CLAUDE_JOB_DIR ? path.join(process.env.CLAUDE_JOB_DIR, 'tmp') : path.resolve(__dirname, '..', 'build');
fs.mkdirSync(base, { recursive: true });
if (shots) fs.mkdirSync(shots, { recursive: true });
const prof = fs.mkdtempSync(path.join(base, 'lc-profile-'));

// Known failures: "size text theme view: what" as a pattern, and the job that fixes it (docs/app-nav-design.md §6).
const KNOWN = [
  [/^390x844 (16|24)px \S+ operate\/panel: view wider inside \(\d+ > \d+: button, button\)$/, 'the front panel keys on a phone: review job 5'],
];

const SIZES = [[1366, 768, false], [390, 844, true]], TEXT = [16, 24], THEMES = ['light', 'dark'];
const ch = spawn(browser, ['--headless=new', '--disable-gpu', '--no-first-run', '--no-default-browser-check', '--hide-scrollbars',
  '--user-data-dir=' + prof, '--remote-debugging-port=0', 'about:blank'], { stdio: ['ignore', 'ignore', 'pipe'] });
const wait = ms => new Promise(r => setTimeout(r, ms));
const finish = (code, line) => {   /* the profile goes once Chromium has exited */
  console.log(line);
  const t = setTimeout(() => process.exit(code), 5000);
  ch.once('exit', () => { clearTimeout(t); fs.rmSync(prof, { recursive: true, force: true }); process.exit(code); });
  ch.kill();
};

const MEASURE = `(() => {
  const de = document.documentElement, out = [];
  if (de.scrollWidth > de.clientWidth + 1) out.push('page scrolls sideways (' + de.scrollWidth + ' > ' + de.clientWidth + ')');
  const name = p => p.id ? '#' + p.id : p.classList.contains('view') ? 'view' : '.' + p.classList[0];
  for (const p of document.querySelectorAll('.side, .scope-col, #strip, .bar, .view:not([hidden])')) {
    const cs = getComputedStyle(p);
    if (cs.display === 'none' || p.closest('[hidden]')) continue;
    if (p.scrollWidth <= p.clientWidth + 1) continue;
    const edge = p.getBoundingClientRect().right + 1, past = e => e.getBoundingClientRect().right > edge;
    const over = [...p.querySelectorAll('*')].filter(e => past(e) && ![...e.children].some(past));   // the innermost too wide
    const who = over.slice(0, 2).map(e => e.tagName.toLowerCase() + (e.id ? '#' + e.id : e.classList[0] ? '.' + e.classList[0] : '')).join(', ');
    out.push(name(p) + ' wider inside (' + p.scrollWidth + ' > ' + p.clientWidth + (who ? ': ' + who : '') + ')');
  }
  { // nav-polish: Hold to transmit in one line, and at least the mock-up's 10rem off a phone
    const p = document.getElementById('ptt'), fs = parseFloat(getComputedStyle(p).fontSize), rem = parseFloat(getComputedStyle(document.documentElement).fontSize);
    const rg = document.createRange(); rg.selectNodeContents(p);
    const tops = [...rg.getClientRects()].filter(r => r.width > 0).map(r => r.top).sort((a, b) => a - b);
    if (tops.length && tops[tops.length - 1] - tops[0] > fs * 0.6) out.push('Hold to transmit wraps its label');
    const pw = p.getBoundingClientRect().width;
    if (innerWidth >= 40 * rem && pw < 10 * rem - 0.5) out.push('Hold to transmit narrower than 10rem (' + Math.round(pw) + ' px)');
  }
  for (const l of document.querySelectorAll('.view label:not(.button-like, .lab, [for], td label)')) {   // a form row keeps its label beside its control
    const c = l.querySelector('input, select, textarea');
    if (!c || !l.getClientRects().length) continue;
    const cr = c.getBoundingClientRect(), rg = document.createRange();
    if (!cr.height) continue;
    let top = Infinity, bot = -Infinity;
    for (const n of l.childNodes) if (n.nodeType === 3 && n.textContent.trim()) {
      rg.selectNodeContents(n);
      for (const r of rg.getClientRects()) if (r.width > 0) { top = Math.min(top, r.top); bot = Math.max(bot, r.bottom); }
    }
    if (top !== Infinity && (bot <= cr.top + 1 || top >= cr.bottom - 1)) out.push('form row wraps its label from its control (' + (c.id ? '#' + c.id : c.tagName.toLowerCase()) + ')');
  }
  const b = document.getElementById('ptt'), r = b.getBoundingClientRect(), v = window.visualViewport;
  if (!(r.top >= 0 && r.bottom <= v.height && r.left >= 0 && r.right <= v.width))
    out.push('Hold to transmit out of view (y=' + Math.round(r.top) + '-' + Math.round(r.bottom) + ' of ' + Math.round(v.height) + ')');
  else {
    const e = document.elementFromPoint((r.left + r.right) / 2, (r.top + r.bottom) / 2);
    if (!e || !(e === b || b.contains(e))) out.push('Hold to transmit covered by ' + (e ? e.tagName.toLowerCase() + (e.id ? '#' + e.id : '') : 'nothing'));
  }
  return out;
})()`;

// Keyed by hand: aria-pressed on Hold to transmit (what the page sets while keyed), nothing sent to the radio.
const KEYED = `(() => {
  const out = [], s = document.getElementById('strip'), b = document.getElementById('ptt'), shown = id => !!document.getElementById(id).offsetParent;
  const was = b.getAttribute('aria-pressed');
  b.setAttribute('aria-pressed', 'true');
  return new Promise(r => setTimeout(r, 50)).then(() => {
    if (!s.classList.contains('tx')) out.push('strip not marked keyed');
    if (shown('m-sig') || !shown('m-fwd') || !shown('m-swr')) out.push('meters while keyed: Signal ' + shown('m-sig') + ', Forward ' + shown('m-fwd') + ', SWR ' + shown('m-swr'));
    b.setAttribute('aria-pressed', was);
    return new Promise(r => setTimeout(r, 50));
  }).then(() => { if (s.classList.contains('tx')) out.push('strip still marked keyed'); return out; });
})()`;
// A phone's sheet: 'open' opens it and measures it; 'close' checks Esc, Esc while keyed, and a tap outside.
const SHEET = (n, step) => `(() => {
  const out = [], sh = document.getElementById('sheet-${n}'), s = document.getElementById('strip'), b = document.getElementById('ptt');
  const isOpen = () => sh.classList.contains('open') && getComputedStyle(sh).display !== 'none';
  const open = () => document.getElementById('${n}' === 'freq' ? 'freq' : 'sb-${n}').click();
  const esc = () => document.body.dispatchEvent(new KeyboardEvent('keydown', { key: 'Escape', bubbles: true }));
  const tap = () => document.querySelector('.col').dispatchEvent(new PointerEvent('pointerdown', { bubbles: true }));
  if ('${step}' === 'open') {
    open();
    if (!isOpen()) return ['did not open'];
    const r = sh.getBoundingClientRect(), t = s.getBoundingClientRect(), p = b.getBoundingClientRect();
    if (r.bottom > t.top + 0.5) out.push('ends ' + Math.round(r.bottom - t.top) + ' px into the strip');
    if (r.top < 0) out.push('starts above the screen (' + Math.round(r.top) + ')');
    const e = document.elementFromPoint((p.left + p.right) / 2, (p.top + p.bottom) / 2);
    if (!e || !(e === b || b.contains(e))) out.push('Hold to transmit covered');
    return out;
  }
  esc(); if (isOpen()) out.push('Esc did not close it');
  open(); b.setAttribute('aria-pressed', 'true');
  return new Promise(r => setTimeout(r, 50)).then(() => {
    esc(); if (!isOpen()) out.push('Esc while keyed closed it');
    b.setAttribute('aria-pressed', 'false');
    return new Promise(r => setTimeout(r, 50));
  }).then(() => {
    tap(); if (isOpen()) out.push('a tap outside did not close it');
    document.activeElement && document.activeElement.blur();
    return out;
  });
})()`;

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
    if (m.method === 'Runtime.exceptionThrown') errs.push(((m.params.exceptionDetails.exception || {}).description || m.params.exceptionDetails.text).split('\n')[0]);
    if (m.method === 'Page.loadEventFired' && loaded) loaded();
  };
  const send = (method, params = {}) => new Promise(r => { const i = ++id; pend.set(i, r); ws.send(JSON.stringify({ id: i, method, params })); });
  const evaluate = async expr => ((await send('Runtime.evaluate', { expression: expr, returnByValue: true, awaitPromise: true })).result || {}).result || {};
  const shot = async name => fs.writeFileSync(path.join(shots, name), Buffer.from((await send('Page.captureScreenshot', { format: 'png' })).result.data, 'base64'));
  await send('Runtime.enable');
  await send('Page.enable');
  const load = new Promise((resolve, reject) => { loaded = resolve; setTimeout(() => reject(new Error('no load event in 15 s')), 15000); });
  await send('Page.navigate', { url: page });
  await load;
  await wait(500);
  await evaluate(`document.getElementById('demo').click()`);
  let held = false;
  for (let i = 0; i < 60 && !held && !errs.length; i++) {   // Ask for control, then Allow on the demo radio's screen: 15 s at most
    await wait(250);
    held = (await evaluate(`(() => { const a = document.getElementById('ask'); if (a && !a.hidden && !a.disabled && !a.dataset.clicked) { a.dataset.clicked = 1; a.click(); }
      const b = document.getElementById('op-accept'); if (b && !b.hidden && b.offsetParent) b.click();
      return document.body.classList.contains('held'); })()`)).value;
  }
  if (errs.length) return finish(1, 'layout: FAIL script error: ' + errs[0].slice(0, 160));
  if (!held) return finish(1, 'layout: FAIL control not held in 15 s (no body.held)');
  await evaluate(`document.getElementById('set-read') && document.getElementById('set-read').click()`);   // A-9: the settings rows' controls
  let rows = 0;
  for (let i = 0; i < 80 && !rows; i++) { await wait(250); rows = (await evaluate(`document.querySelectorAll('#set-tree tr[data-item]').length`)).value; }
  if (!rows) return finish(1, 'layout: FAIL the demo radio\'s settings not read in 20 s');
  const views = (await evaluate(`window.PmrNav ? PmrNav.VIEWS.map(v => v.addr) : ['']`)).value || [''];
  const fails = [];
  let cases = 0;
  for (const [w, h, mobile] of SIZES) for (const text of TEXT) for (const theme of THEMES) {
    await send('Emulation.setDeviceMetricsOverride', { width: w, height: h, deviceScaleFactor: 1, mobile });
    await send('Page.setFontSizes', { fontSizes: { standard: text, fixed: Math.round(text * 13 / 16) } });
    await send('Emulation.setEmulatedMedia', { features: [{ name: 'prefers-color-scheme', value: theme }] });
    for (const view of views) {
      if (view) await evaluate(`location.hash = '#${view}'`);
      await wait(200);
      await evaluate(`scrollTo(0, document.documentElement.scrollHeight); for (const e of document.querySelectorAll('.col, .side, .scope-col')) e.scrollTop = e.scrollHeight`);   // at the foot, far from where the strip sits
      await wait(250);
      cases++;
      const tag = `${w}x${h} ${text}px ${theme} ${view || 'page'}`;
      for (const f of (await evaluate(MEASURE)).value || ['measure failed']) fails.push(tag + ': ' + f);
      const tall = (await evaluate(`Math.round(document.getElementById('strip').getBoundingClientRect().height)`)).value, most = mobile ? 170 : 90;
      if (text === 16 && !(tall <= most)) fails.push(tag + ': strip ' + tall + ' px tall, over ' + most);
      if (shots) await shot(`${prefix}-${w}-${text}-${theme}-${(view || 'page').replace('/', '-')}.png`);
    }
    const tag = `${w}x${h} ${text}px ${theme}`;
    for (const f of (await evaluate(KEYED)).value || ['keyed measure failed']) fails.push(tag + ' keyed: ' + f);
    if (mobile) for (const n of ['freq', 'mode', 'filter', 'power']) {
      for (const f of (await evaluate(SHEET(n, 'open'))).value || ['sheet measure failed']) fails.push(tag + ' sheet ' + n + ': ' + f);
      if (shots) await shot(`${prefix}-${w}-${text}-${theme}-sheet-${n}.png`);
      for (const f of (await evaluate(SHEET(n, 'close'))).value || ['sheet measure failed']) fails.push(tag + ' sheet ' + n + ': ' + f);
    }
  }
  await send('Emulation.clearDeviceMetricsOverride');
  ws.close();
  if (listFile) fs.writeFileSync(listFile, fails.join('\n') + (fails.length ? '\n' : ''));
  const known = fails.filter(f => KNOWN.some(k => k[0].test(f))), fresh = fails.filter(f => !known.includes(f));
  if (errs.length) return finish(1, 'layout: FAIL script error: ' + errs[0].slice(0, 160));
  for (const f of fresh.slice(0, 12)) console.log('  ' + f);
  finish(fresh.length ? 1 : 0, 'layout: ' + (fresh.length ? 'FAIL, ' + fresh.length + ' new failures' : 'pass') + ' in ' + cases + ' cases of ' + views.length +
    ' views; ' + known.length + ' known failures (' + KNOWN.filter(k => known.some(f => k[0].test(f))).map(k => k[1]).join(', ') + ')');
})().catch(e => finish(1, 'layout: FAIL ' + e.message));
