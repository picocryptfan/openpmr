// The app's layout in every view (docs/app-nav-design.md §6 job 1): loads web/index.html in headless Chromium, takes
// the demo radio with control held (as tools/page-load.js does), then shows each view at 1366x768 and 390x844 with
// the browser's default text at 16 and 24 px (Chromium's Page.setFontSizes), and at the dashboard design's other sizes
// (docs/app-dashboard.md § 9: 1920x1080 with a mouse, 1280x800 and 820x1180 with touch emulated) at 16 px, light and
// dark, scrolled to the page's foot. In each it finds: the page scrolling either way (dash-frame: never); a panel (the side list, the view, the scope, the strip, the
// bottom bar) wider inside than its box; Hold to transmit outside the screen or covered. nav-strip: at 16 px the strip
// at most 170 px tall on a phone. dash-screen: wider than 40rem the strip and the scope are the radio's screen, one box
// (docs/app-dashboard.md § 2), so at 16 px (§ 9's fit check) SCREEN checks that box: the strip directly above the scope,
// as wide, inside the window, and the spectrum and waterfall at least half its height (the radio's own screen, which § 2
// takes as the model, gives them 176 of its 228 rows above the key line, docs/screen-plan.md § 1; § 2 gives no number of
// its own). On a phone each sheet (opened by its button or the dial) ends
// above the strip and inside the screen, leaves Hold to transmit uncovered, and closes on Esc and on a tap outside, but
// not on Esc while keyed; keyed (Hold to transmit's aria-pressed set by hand, nothing sent), the strip shows Forward and
// SWR in place of Signal. The columns scroll inside the shell, so each is scrolled to its foot. A page without views
// (before nav-shell) counts as one view. The demo radio's settings are read first, so their rows are in the Settings view.
// Failures in KNOWN are listed and allowed, each with the job that fixes it;
// any other fails the run. dash-frame: with touch, a target under 44 px (TARGETS), once per view in light.
// Usage: timeout 480 node tools/layout-check.js [--jobs N] [--page FILE] [--shots DIR] [--prefix NAME] [--list FILE] [--size WxH,...] [chromium]
// --jobs N: each size in a process and a browser of its own, N at once (tools/layout-jobs.js), the same cases and the same
// summary; a part that dies, runs out of time (450 s for all) or checks nothing fails the run and is named. Without it,
// one browser takes the sizes in turn. --result FILE writes every case and failure as JSON (how a part tells its parent).
// Prints a line as each size starts (with --jobs, as each starts or ends), every failure, grouped by kind (numbers as #)
// with its count and its count per size, then one summary line; exit 0 only when every failure is a known one.
'use strict';
const { spawn } = require('node:child_process');
const fs = require('node:fs');
const path = require('node:path');
const layoutJobs = require('./layout-jobs.js');
const args = process.argv.slice(2), opt = name => { const i = args.indexOf(name); return i < 0 ? null : args.splice(i, 2)[1]; };
const pageFile = opt('--page') || path.resolve(__dirname, '..', 'web', 'index.html');
const shots = opt('--shots'), listFile = opt('--list'), prefix = opt('--prefix') || 'nst';
const only = (opt('--size') || '').split(',').filter(Boolean);   // --size 1280x800,820x1180: only those sizes, for a quicker re-check
const jobs = opt('--jobs'), resultFile = opt('--result');
if (jobs !== null && !/^[1-9]\d?$/.test(jobs)) { console.log('layout: FAIL --jobs takes a number from 1 to 99'); process.exit(1); }
const browser = args[0] || '/usr/bin/chromium';
const page = 'file://' + path.resolve(pageFile);
const base = process.env.CLAUDE_JOB_DIR ? path.join(process.env.CLAUDE_JOB_DIR, 'tmp') : path.resolve(__dirname, '..', 'build');
fs.mkdirSync(base, { recursive: true });
if (shots) fs.mkdirSync(shots, { recursive: true });
// Known failures: "size text theme view: what" as a pattern, and the job that fixes it (docs/app-nav-design.md §6).
const KNOWN = [];

// [width, height, mobile, touch, text sizes]: under 40rem (641 px at 16 px) the phone shell, its sheets and its taller strip.
const SIZES = [[1366, 768, false, false, [16, 24]], [1920, 1080, false, false, [16]], [1280, 800, true, true, [16]],
  [820, 1180, true, true, [16]], [390, 844, true, false, [16, 24]]], THEMES = ['light', 'dark'];
const SIZES_RUN = only.length ? SIZES.filter(([w, h]) => only.includes(w + "x" + h)) : SIZES;

const isKnown = f => KNOWN.some(k => k[0].test(f));
// Prints every failure, grouped by kind; returns the exit code and the summary line. problems: --jobs' failed parts.
const report = (fails, cases, views, problems = []) => {
  if (listFile) fs.writeFileSync(listFile, fails.join('\n') + (fails.length ? '\n' : ''));
  const known = fails.filter(isKnown), fresh = fails.filter(f => !known.includes(f));
  const kinds = new Map();   // every failure, grouped by kind (its text after the tag, numbers as #), most first
  for (const f of fails) { const i = f.indexOf(': '), k = f.slice(i + 2).replace(/\d+(\.\d+)?/g, '#'); if (!kinds.has(k)) kinds.set(k, []); kinds.get(k).push(f); }
  for (const [k, fs] of [...kinds].sort((x, y) => y[1].length - x[1].length)) {
    const per = {};
    for (const f of fs) { const z = f.split(' ')[0]; per[z] = (per[z] || 0) + 1; }
    const kn = KNOWN.find(q => fs.every(f => q[0].test(f)));
    console.log(fs.length + ' x ' + k + ' (' + Object.entries(per).map(([z, c]) => z + ': ' + c).join(', ') + ')' + (kn ? ' [known: ' + kn[1] + ']' : ''));
    for (const f of fs) console.log('  ' + f);
  }
  for (const [part, why] of problems) console.log('part ' + part + ' FAILED: ' + why);
  const parts = [...new Set(problems.map(p => p[0]))];
  return [fresh.length || parts.length ? 1 : 0, 'layout: ' + (parts.length ? 'FAIL, ' + parts.length + ' failed parts (' + parts.join(', ') + '), ' + fresh.length + ' new failures' :
    fresh.length ? 'FAIL, ' + fresh.length + ' new failures' : 'pass') + ' in ' + cases + ' cases of ' + views +
    ' views; ' + known.length + ' known failures (' + KNOWN.filter(k => known.some(f => k[0].test(f))).map(k => k[1]).join(', ') + ')'];
};

if (jobs !== null) {   // the parent: no browser of its own
  const dir = fs.mkdtempSync(path.join(base, 'lc-parts-'));
  const pass = ['--page', pageFile, '--prefix', prefix, ...(shots ? ['--shots', shots] : []), browser];
  layoutJobs.runParts({ script: __filename, parts: layoutJobs.partsOf(SIZES_RUN), jobs: +jobs, pass, dir, limit: 450000,
    onStop: stop => { for (const s of ['SIGTERM', 'SIGINT']) process.once(s, stop); } }).then(got => {
    fs.rmSync(dir, { recursive: true, force: true });
    const g = layoutJobs.gather(SIZES_RUN, THEMES, got, isKnown);
    const [code, line] = report(g.fails, g.cases.length, g.views.length, g.problems);
    if (resultFile) fs.writeFileSync(resultFile, JSON.stringify({ cases: g.cases, views: g.views, fails: g.fails }));
    console.log(line);
    process.exitCode = code;
  });
  return;
}

const prof = fs.mkdtempSync(path.join(base, 'lc-profile-'));
// --disable-background-timer-throttling: headless Chromium marks the page hidden a few seconds in and then runs its timers
// once a second, so each 50 or 120 ms wait inside the page took up to 1 s: 205 of 364 s (24 Dec 2026)
const ch = spawn(browser, ['--headless=new', '--disable-gpu', '--disable-background-timer-throttling', '--no-first-run', '--no-default-browser-check', '--hide-scrollbars',
  '--user-data-dir=' + prof, '--remote-debugging-port=0', 'about:blank'], { stdio: ['ignore', 'ignore', 'pipe'] });
const wait = ms => new Promise(r => setTimeout(r, ms));
// What Chromium said last on its error output, without the addresses of a crash's stack and registers, and without what it
// says in any container that has no system bus: a FATAL line got lost among those (24 Dec 2026)
let chErr = '';
ch.stderr.on('data', d => { chErr = (chErr + d).slice(-20000); });
const NOISE = /^\s*(#\d+ 0x|(r\d+|[a-z]{2,3}): [0-9a-f]{8,}|\[end of stack trace\])|:ERROR:(dbus\/|google_apis\/gcm\/|third_party\/crashpad\/)/;
const lastWords = () => chErr.split('\n').filter(l => l.trim() && !NOISE.test(l)).slice(-12);
let finished = false, at = 'the page\'s start';
const browserFail = line => {   /* the browser failed, not the page: its last lines go first; a moment for the last of them to arrive */
  if (finished) return;
  setTimeout(() => {
    if (finished) return;
    for (const l of lastWords()) console.log(layoutJobs.BROWSER_SAID + l.slice(0, 300));
    finish(1, line);
  }, 300);
};
const finish = (code, line) => {   /* the profile goes once Chromium has exited */
  if (finished) return;
  finished = true;
  console.log(line);
  const t = setTimeout(() => process.exit(code), 5000);
  const gone = () => { clearTimeout(t); try { fs.rmSync(prof, { recursive: true, force: true, maxRetries: 10, retryDelay: 100 }); } catch { /* a browser process still writing in it: left behind */ } process.exit(code); };
  if (ch.exitCode !== null || ch.signalCode !== null) return gone();
  ch.once('exit', gone);
  ch.kill();
};
// A browser that ends by itself leaves every call unanswered, and Node would then end with code 0 and no summary
ch.once('exit', (code, sig) => browserFail('layout: FAIL chromium ended by itself (' + (sig || 'code ' + code) + ') at ' + at));
for (const s of ['SIGTERM', 'SIGINT']) process.once(s, () => browserFail('layout: FAIL stopped by ' + s + ' at ' + at));

const MEASURE = `(() => {
  const de = document.documentElement, out = [];
  if (de.scrollWidth > de.clientWidth + 1) out.push('page scrolls sideways (' + de.scrollWidth + ' > ' + de.clientWidth + ')');
  if (de.scrollHeight > de.clientHeight + 1) out.push('page scrolls (' + de.scrollHeight + ' > ' + de.clientHeight + ')');
  const name = p => p.id ? '#' + p.id : p.classList.contains('view') ? 'view' : '.' + p.classList[0];
  for (const p of document.querySelectorAll('.side, .scope-col, #strip, .bar, #dash, .view:not([hidden])')) {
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

// dash-frame: with touch, every target at least 44 px each way: buttons, fields, selects and the links of a list
// (a link in running text is exempt); a checkbox, radio button or file field counts as its label.
const TARGETS = `(() => {
  if (!matchMedia('(pointer: coarse)').matches) return ['pointer not coarse with touch emulated'];
  const out = [], seen = new Set();
  const desc = e => e.tagName.toLowerCase() + (e.id ? '#' + e.id : e.classList[0] ? '.' + e.classList[0] : '') + (e.textContent.trim() ? ' "' + e.textContent.trim().slice(0, 16) + '"' : '');
  for (const e of document.querySelectorAll('button, select, textarea, input:not([type=hidden]), a[href], summary')) {
    if (e.matches('a') && !e.closest('nav')) continue;
    const t = e.matches('input[type=checkbox], input[type=radio], input[type=file]') ? (e.closest('label') || e) : e;
    if (seen.has(t)) continue;
    seen.add(t);
    const r = t.getBoundingClientRect();
    if (!r.width || !r.height || getComputedStyle(t).visibility === 'hidden') continue;
    if (r.width < 43.5 || r.height < 43.5) out.push('target under 44 px: ' + desc(t) + ' ' + Math.round(r.width) + 'x' + Math.round(r.height));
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
    if (document.getElementById('smeter') && shown('smeter')) {   // dash-screen: off a phone the screen's S-meter gives way to Forward and SWR
      const vis = sel => !!document.querySelector('#smeter ' + sel).getClientRects().length;
      if (vis('.sm-rx') || !vis('.sm-tx')) out.push('screen meter while keyed: S-meter ' + vis('.sm-rx') + ', Forward and SWR ' + vis('.sm-tx'));
    } else if (shown('m-sig') || !shown('m-fwd') || !shown('m-swr')) out.push('meters while keyed: Signal ' + shown('m-sig') + ', Forward ' + shown('m-fwd') + ', SWR ' + shown('m-swr'));
    b.setAttribute('aria-pressed', was);
    return new Promise(r => setTimeout(r, 50));
  }).then(() => { if (s.classList.contains('tx')) out.push('strip still marked keyed'); return out; });
})()`;
// dash-screen: the screen box off a phone, the strip above the scope (see the head of this file).
const SCREEN = `(() => {
  const s = document.getElementById('strip'), c = document.querySelector('.scope-col'), sc = c && c.querySelector('.scope'), out = [];
  if (!s || !s.getClientRects().length) return [];   // a page (dash-menu) or a dashboard of its own (dash-ft8 on): no screen to check
  if (!sc || !sc.getClientRects().length) return ['screen: scope not shown'];
  const a = s.getBoundingClientRect(), b = c.getBoundingClientRect(), box = b.bottom - a.top, h = sc.getBoundingClientRect().height, n = Math.round;
  if (Math.abs(b.top - a.bottom) > 1.5 || Math.abs(b.left - a.left) > 1.5 || Math.abs(b.width - a.width) > 1.5)
    out.push('screen not one box (strip x=' + n(a.left) + '-' + n(a.right) + ' y=' + n(a.top) + '-' + n(a.bottom) + ', scope x=' + n(b.left) + '-' + n(b.right) + ' y=' + n(b.top) + '-' + n(b.bottom) + ')');
  if (a.top < -0.5 || b.bottom > innerHeight + 0.5) out.push('screen past the window (y=' + n(a.top) + '-' + n(b.bottom) + ' of ' + innerHeight + ')');
  if (h < box / 2 - 0.5) out.push('screen: scope ' + n(h) + ' px of the box\\'s ' + n(box) + ', under half (strip ' + n(a.height) + ' px)');
  return out;
})()`;
// dash-menu: off a phone, 'open' opens the menu with Menu and measures it (under the bar, inside the screen, 13 tiles,
// Hold to transmit uncovered); 'keys' checks Esc, F9, 1, Esc back to Radio, ], a digit into the dial, and a page under
// the bar with no strip. Each key is a keydown on the page; nothing is sent to the radio.
const MENU = step => `(() => {
  const out = [], m = document.getElementById('menu'), b = document.getElementById('ptt'), bar = document.getElementById('dash');
  const key = k => document.body.dispatchEvent(new KeyboardEvent('keydown', { key: k, bubbles: true, cancelable: true }));
  const later = () => new Promise(r => setTimeout(r, 120)), at = () => location.hash;
  if ('${step}' === 'open') {
    document.getElementById('dash-menu').click();
    if (m.hidden) return ['Menu did not open'];
    const r = m.getBoundingClientRect(), d = bar.getBoundingClientRect(), p = b.getBoundingClientRect();
    if (r.top < d.bottom - 0.5) out.push('menu starts inside the bar');
    if (r.bottom > innerHeight + 0.5 || r.left < -0.5 || r.right > innerWidth + 0.5) out.push('menu past the screen');
    const n = [...m.querySelectorAll('.menu-tile')].filter(t => t.getClientRects().length).length;
    if (n !== 13) out.push(n + ' tiles shown');
    const e = document.elementFromPoint((p.left + p.right) / 2, (p.top + p.bottom) / 2);
    if (!e || !(e === b || b.contains(e))) out.push('Hold to transmit covered');
    return out;
  }
  key('Escape'); if (!m.hidden) out.push('Esc did not close the menu');
  key('F9'); if (m.hidden) out.push('F9 did not open the menu');
  key('1'); if (!m.hidden || at() !== '#digital/ft8') out.push('1 did not open FT8 and FT4: ' + at());
  return later().then(() => {
    key('Escape'); return later();
  }).then(() => {
    if (at() !== '#operate/receive') out.push('Esc did not go back to Radio: ' + at());
    key(']'); return later();
  }).then(() => {
    if (at() !== '#digital/ft8') out.push('] did not step to FT8: ' + at());
    location.hash = '#operate/receive'; return later();
  }).then(() => {
    key('7'); const f = document.getElementById('freq');
    if (document.activeElement !== f || f.value !== '7') out.push('7 did not type into the dial');
    f.blur(); location.hash = '#settings/radio'; return later();
  }).then(() => {
    const s = document.getElementById('strip'), c = document.querySelector('.col').getBoundingClientRect();
    if (s.getClientRects().length) out.push('a page keeps the strip');
    if (Math.abs(c.top - bar.getBoundingClientRect().bottom) > 1) out.push('a page does not start under the bar');
    location.hash = '#operate/receive'; return later();
  }).then(() => out);
})()`;
// The group's tabs are the only way to some pages (menu.test.js counts on them), so wherever they are drawn they can be
// clicked, at the top of the view and at every size.
const WAYS = `(() => {
  const n = document.getElementById('nav-tabs');
  if (n.hidden) return [];   // a group of one view
  return [...n.querySelectorAll('a')].filter(a => {
    a.scrollIntoView({ block: 'nearest', inline: 'nearest' });
    const b = a.getBoundingClientRect(), e = document.elementFromPoint(b.left + b.width / 2, b.top + b.height / 2);
    return !e || !(e === a || a.contains(e));
  }).map(a => 'no way to ' + a.getAttribute('href') + ': its tab cannot be clicked');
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
    if (innerWidth > 640) {   // dash-menu: off a phone the sheet is a popup under the strip, inside the screen
      if (r.top < t.bottom - 0.5) out.push('starts ' + Math.round(t.bottom - r.top) + ' px into the strip');
      if (r.bottom > innerHeight + 0.5 || r.left < -0.5 || r.right > innerWidth + 0.5) out.push('past the screen');
    } else {
      if (r.bottom > t.top + 0.5) out.push('ends ' + Math.round(r.bottom - t.top) + ' px into the strip');
      if (r.top < 0) out.push('starts above the screen (' + Math.round(r.top) + ')');
    }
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
    setTimeout(() => reject(new Error('no DevTools port in 45 s')), 45000);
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
    // the page's own process ended and the browser lives on: every call after it would go unanswered
    if (m.method === 'Inspector.targetCrashed') browserFail('layout: FAIL the page\'s process crashed at ' + at);
  };
  const send = (method, params = {}) => new Promise(r => { const i = ++id; pend.set(i, r); ws.send(JSON.stringify({ id: i, method, params })); });
  const evaluate = async expr => ((await send('Runtime.evaluate', { expression: expr, returnByValue: true, awaitPromise: true })).result || {}).result || {};
  const shot = async name => fs.writeFileSync(path.join(shots, name), Buffer.from((await send('Page.captureScreenshot', { format: 'png' })).result.data, 'base64'));
  await send('Inspector.enable');
  await send('Runtime.enable');
  await send('Page.enable');
  const load = new Promise((resolve, reject) => { loaded = resolve; setTimeout(() => reject(new Error('no load event in 45 s')), 45000); });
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
  const fails = [], cases = [];
  let size = '';
  for (const [w, h, mobile, touch, texts] of SIZES_RUN) for (const text of texts) for (const theme of THEMES) {
    const phone = w < 641;
    if (size !== `${w}x${h}`) console.log(`${Math.round(performance.now() / 1000)} s: ${size = `${w}x${h}`} starts, ${cases.length} cases done`);
    at = `${w}x${h} ${text}px ${theme}`;
    await send('Emulation.setDeviceMetricsOverride', { width: w, height: h, deviceScaleFactor: 1, mobile });
    await send('Emulation.setTouchEmulationEnabled', touch ? { enabled: true, maxTouchPoints: 5 } : { enabled: false });
    await send('Page.setFontSizes', { fontSizes: { standard: text, fixed: Math.round(text * 13 / 16) } });
    await send('Emulation.setEmulatedMedia', { features: [{ name: 'prefers-color-scheme', value: theme }] });
    for (const view of views) {
      if (view) await evaluate(`location.hash = '#${view}'`);
      await wait(200);
      const ways = (await evaluate(WAYS)).value || ['tabs measure failed'];
      await evaluate(`scrollTo(0, document.documentElement.scrollHeight); for (const e of document.querySelectorAll('.col, .side, .scope-col')) e.scrollTop = e.scrollHeight`);   // at the foot, far from where the strip sits
      await wait(250);
      const tag = `${w}x${h} ${text}px ${theme} ${view || 'page'}`;
      cases.push(tag);
      at = tag;
      for (const f of ways) fails.push(tag + ': ' + f);
      for (const f of (await evaluate(MEASURE)).value || ['measure failed']) fails.push(tag + ': ' + f);
      if (touch && theme === 'light') for (const f of (await evaluate(TARGETS)).value || ['targets measure failed']) fails.push(tag + ': ' + f);
      if (text === 16 && phone) {
        const tall = (await evaluate(`Math.round(document.getElementById('strip').getBoundingClientRect().height)`)).value;
        if (!(tall <= 170)) fails.push(tag + ': strip ' + tall + ' px tall, over 170');
      } else if (text === 16) for (const f of (await evaluate(SCREEN)).value || ['screen measure failed']) fails.push(tag + ': ' + f);
      if (shots) await shot(`${prefix}-${w}-${text}-${theme}-${(view || 'page').replace('/', '-')}.png`);
    }
    const tag = `${w}x${h} ${text}px ${theme}`;
    await evaluate(`location.hash = '#operate/receive'`); await wait(200);   // dash-menu: the last view, Encryption keys, is a page with no strip
    for (const f of (await evaluate(KEYED)).value || ['keyed measure failed']) fails.push(tag + ' keyed: ' + f);
    if (!phone) {
      for (const f of (await evaluate(MENU('open'))).value || ['menu measure failed']) fails.push(tag + ' menu: ' + f);
      if (touch && theme === 'light') for (const f of (await evaluate(TARGETS)).value || ['targets measure failed']) fails.push(tag + ' menu: ' + f);
      if (shots) await shot(`${prefix}-${w}-${text}-${theme}-menu.png`);
      for (const f of (await evaluate(MENU('keys'))).value || ['menu measure failed']) fails.push(tag + ' menu: ' + f);
    }
    for (const n of ['freq', 'mode', 'filter', 'power']) {   // dash-menu: off a phone the sheets are popups under the strip
      for (const f of (await evaluate(SHEET(n, 'open'))).value || ['sheet measure failed']) fails.push(tag + ' sheet ' + n + ': ' + f);
      if (shots) await shot(`${prefix}-${w}-${text}-${theme}-sheet-${n}.png`);
      for (const f of (await evaluate(SHEET(n, 'close'))).value || ['sheet measure failed']) fails.push(tag + ' sheet ' + n + ': ' + f);
    }
  }
  await send('Emulation.clearDeviceMetricsOverride');
  ws.close();
  if (errs.length) return finish(1, 'layout: FAIL script error: ' + errs[0].slice(0, 160));
  if (resultFile) fs.writeFileSync(resultFile, JSON.stringify({ cases, views, fails }));
  finish(...report(fails, cases.length, views.length));
})().catch(e => browserFail('layout: FAIL ' + e.message));
