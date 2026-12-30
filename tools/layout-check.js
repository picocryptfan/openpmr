// The app's layout in every view (docs/app-nav-design.md §6 job 1): loads web/index.html in headless Chromium, takes
// the demo radio with control held (as tools/page-load.js does), then shows each view at 1366x768 and 390x844 with
// the browser's default text at 16 and 24 px (Chromium's Page.setFontSizes), and at the dashboard design's other sizes
// (docs/app-dashboard.md § 9: 1920x1080 with a mouse, 1280x800 and 820x1180 with touch emulated) at 16 px, light and
// dark, scrolled to the page's foot; and at 1024x600 and at 1280x568 as Dashboard holds the page (HELD). In each it finds:
// the page scrolling either way; a part of the frame wider inside than its box; Hold to transmit outside the screen or
// covered. The frame (look-frame): the strip on top, the band, the page and the bar below, in that order and nothing over
// anything, the transmit key at the band's right end and in one place on every page (FRAME). On Radio the spectrum, the
// tape and the waterfall are all drawn, and take at least half the height from the band to their foot; on FT8, JS8, CW,
// Text and Pictures the page's own waterfall is in view without scrolling, on FT8 Enable TX and on JS8 Send too. On a
// phone the band is at most 170 px tall, FT8 and JS8 show their own waterfall and the first line of the list without
// scrolling (PHONE), and each sheet (opened by its button or the dial) starts under the band, ends inside the screen,
// leaves Hold to transmit uncovered, and closes on Esc and on a tap outside, but not on Esc while keyed; keyed (Hold to
// transmit's aria-pressed set by hand, nothing sent), the strip shows Forward and SWR in place of Signal. FT8 and JS8 are
// given made-up stations first (layout-feed.js). At 1280x800 the words are measured against what they stand on, on every
// page in all four colours, light and dark (CONTRAST), and FT8's and JS8's lists keep the keyboard's focus (LISTKEYS). The demo radio's settings are read first, so their rows are in the
// Settings view.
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
const FEED = require('./layout-feed.js'), DOOR = require('./layout-door.js');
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

// [width, height, mobile, touch, text sizes, held]: held as Dashboard holds a page, and last, as the page stays held after it; under 40rem (641 px at 16 px) the phone shell, its sheets and its taller strip.
// Seventh: our page inside Dashboard (layout-door.js), at the tablet's two sizes, in a small window and in a large one. Eighth: there with the radio on the cable; a phone's size too, with the page's phone shell (layout-door.js, looks).
const SIZES = [[1366, 768, false, false, [16, 24]], [1920, 1080, false, false, [16]], [1280, 800, true, true, [16]],
  [820, 1180, true, true, [16]], [1024, 600, true, true, [16]], [390, 844, true, false, [16, 24]],
  [1280, 568, true, true, [16], true],
  [1280, 568, true, true, [16], true, true], [1280, 624, true, true, [16], true, true], [980, 600, true, true, [16], true, true], [1920, 1000, true, true, [16], true, true],
  [800, 600, true, true, [16], true, true, true], [360, 601, true, true, [16], true, true, true], [1280, 568, true, true, [16], true, true, true], [1280, 624, true, true, [16], true, true, true], [980, 600, true, true, [16], true, true, true], [1920, 1000, true, true, [16], true, true, true]], THEMES = ['light', 'dark'];
const NOT_UP = 'inside Dashboard: not connected in 15 s';
const SIZES_RUN = only.length ? SIZES.filter(s => only.includes(layoutJobs.sizeOf(s))) : SIZES;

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
  for (const p of document.querySelectorAll('.side, .scope-col, #strip, .bar, .dash-top, .dash-foot, .view:not([hidden])')) {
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
    // a message's number and its words are one key, that picks it as Next
    const t = e.matches('.ft8-txrow :is(.ft8-next input, input[readonly])') ? e.closest('.ft8-txrow') : e.matches('input[type=checkbox], input[type=radio], input[type=file]') ? (e.closest('label') || e) : e;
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
// look-frame: the frame off a phone. Its answer is [the transmit key's place, what is wrong].
const FRAME = String.raw`(() => {
  const out = [], n = Math.round, q = s => document.querySelector(s), at = document.body.dataset.view;
  const box = s => { const e = typeof s === 'string' ? q(s) : s; return e && e.getClientRects().length ? e.getBoundingClientRect() : null; };
  const held = !!document.documentElement.dataset.held, T = box('.dash-top'), S = box('#strip'), P = box('.ptt-row'), F = box('.dash-foot'), C = box('.col');
  if (!S || !P || !F || !C) return ['', ['frame: a part is not drawn']];
  if (held ? T : !T) out.push('frame: the strip on top is ' + (held ? 'drawn inside another program' : 'not drawn'));
  const top = T ? T.bottom : 0, near = (a, b) => Math.abs(a - b) <= 1.5;
  if (T && !near(T.top, 0) || !near(S.top, top)) out.push('frame: the band starts at ' + n(S.top) + ', not under the strip on top');
  if (!near(P.top, S.top) || !near(P.bottom, S.bottom) || P.left < S.right - 1.5 || !near(P.right, innerWidth)) out.push('frame: the transmit key is not the right end of the band');
  if (!near(F.bottom, innerHeight)) out.push('frame: the bar ends at ' + n(F.bottom) + ' of ' + innerHeight);
  if (C.top < S.bottom - 1.5 || C.bottom > F.top + 1.5) out.push('frame: the page is not between the band and the bar (y=' + n(C.top) + '-' + n(C.bottom) + ')');
  const hit = e => { const r = box(e); if (!r || r.top < C.top - 1 || r.bottom > C.bottom + 1) return false; const x = document.elementFromPoint((r.left + r.right) / 2, (r.top + r.bottom) / 2); return !!x && (x === e || e.contains(x)); };
  if (/^operate\/(receive|panel)$/.test(at)) {
    const sc = box('.scope-col .scope'), parts = ['#spectrum', '#tape', '#waterfall'].map(box);
    if (!sc || parts.some(p => !p)) out.push('radio: the spectrum, the tape or the waterfall is not drawn');
    else {
      if (sc.top < S.bottom - 1.5 || sc.bottom > F.top + 1.5 || sc.right > innerWidth + 1) out.push('radio: the scope is not between the band and the bar (y=' + n(sc.top) + '-' + n(sc.bottom) + ')');
      if (sc.height < (sc.bottom - S.top) / 2 - 0.5) out.push('radio: scope ' + n(sc.height) + ' px, under half from the band to its foot (' + n(sc.bottom - S.top) + ')');
      if (!(parts[0].bottom <= parts[1].top + 1.5 && parts[1].bottom <= parts[2].top + 1.5)) out.push('radio: the tape is not between the spectrum and the waterfall');
      if (parts[2].height < 64) out.push('radio: waterfall ' + n(parts[2].height) + ' px high');
    }
  } else if (/^(operate\/cw|digital\/(ft8|js8|keyboard|pictures))$/.test(at)) {
    const w = box('.view:not([hidden]) .wfs'), i = box('.view:not([hidden]) .wf-in');
    if (!w || !i) out.push('mode page: no waterfall'); else if (i.height < 60 || w.top < C.top - 1 || w.bottom > F.top + 1.5) out.push('mode page: its waterfall is not in view (y=' + n(w.top) + '-' + n(w.bottom) + ', ' + n(i.height) + ' px of picture)');
    const k = { 'digital/ft8': 'ft8-enable', 'digital/js8': 'js8-send' }[at];
    if (k && !hit(document.getElementById(k))) out.push('mode page: ' + k + ' is not in view without scrolling');
  }
  return [[n(P.left), n(P.top), n(P.right), n(P.bottom)].join(','), out];
})()`;
// look-build-4: a phone's FT8 and JS8 at the page's top: the mode's own waterfall and the list's first line, no wide scope.
const PHONE = String.raw`(() => {
  if (!/^digital\/(ft8|js8)$/.test(document.body.dataset.view)) return [];
  const out = [], box = s => { const e = document.querySelector(s); return e && e.getClientRects().length ? e.getBoundingClientRect() : null; };
  const foot = document.querySelector('.ptt-row').getBoundingClientRect().top, w = box('.view:not([hidden]) .wfs'), l = box('.view:not([hidden]) .m-list ol > :is(li, button)');
  if (box('.scope-col')) out.push('phone: the wide scope takes the room of the mode\'s own waterfall');
  if (!w || w.top < 0 || w.bottom > foot + 1) out.push('phone: the mode\'s waterfall is not in view (y=' + (w ? Math.round(w.top) + '-' + Math.round(w.bottom) : 'none') + ' of ' + Math.round(foot) + ')');
  if (!l || l.bottom > foot + 1) out.push('phone: the list\'s first line is not in view' + (l ? ' (y=' + Math.round(l.top) + '-' + Math.round(l.bottom) + ')' : ''));
  return out;
})()`;
// look-build-4: inside Dashboard (tools/radio-connector/design.md, "Pages of your own"): keys at least 52 px high and
// 8 px apart but in the pads (.pn-group, .pad: they touch), text fields in the upper half once touched, no red key.
// A line of a list, a spot on a waterfall and a link in running text aren't keys.
const HELD = String.raw`(() => {
  const out = [], n = Math.round, desc = e => (e.id ? '#' + e.id : e.className ? '.' + String(e.className).split(' ')[0] : e.tagName.toLowerCase()) + (e.textContent.trim() ? ' "' + e.textContent.trim().slice(0, 14) + '"' : '');
  const seen = e => { const r = e.getBoundingClientRect(); return r.width > 0 && r.height > 0 && e.checkVisibility({ visibilityProperty: true }); };
  const keys = [...document.querySelectorAll('button, nav a[href], .dash-foot a[href], select, summary')].filter(e => seen(e) && !e.closest('.ft8-dl, .js8-dl, .wf-marks, .sheet:not(.open)'));
  for (const e of keys) { const h = e.getBoundingClientRect().height; if (h < 51.5) out.push('inside Dashboard: key under 52 px: ' + desc(e) + ' ' + n(h)); }
  const col = document.querySelector('.col'), top = col.getBoundingClientRect().top + col.clientTop, C = { top, bottom: top + col.clientHeight }, clip = e => {
    const r = e.getBoundingClientRect(), w = e.closest('.ch-wrap, .wide'), b = w ? w.getBoundingClientRect() : C;   // a table scrolls in a box of its own
    return e.closest('.col') ? { left: r.left, right: r.right, top: Math.max(r.top, C.top, b.top), bottom: Math.min(r.bottom, C.bottom, b.bottom) } : r;
  };
  const R = keys.filter(e => !e.closest('.pn-group, .pad')).map(e => [e, clip(e)]).filter(([, r]) => r.bottom - r.top > 1);   // the part in sight: a key scrolled behind the band is near nothing
  for (let i = 0; i < R.length; i++) for (let j = i + 1; j < R.length; j++) {
    const [a, p] = R[i], [b, q] = R[j], x = Math.max(p.left, q.left) - Math.min(p.right, q.right), y = Math.max(p.top, q.top) - Math.min(p.bottom, q.bottom);
    if (a.contains(b) || b.contains(a) || Math.max(x, y) >= 7.5 || Math.max(x, y) < -2) continue;   // well over one another: a sheet or the menu on the page
    out.push('inside Dashboard: keys ' + n(Math.max(x, y)) + ' px apart: ' + desc(a) + ' and ' + desc(b));
  }
  const p = document.getElementById('ptt'), was = p.className; p.classList.add('on');
  const c = (getComputedStyle(p).backgroundColor.match(/\d+/g) || []).map(Number); p.className = was;
  if (c[0] > 150 && c[0] > 2 * c[1] && c[0] > 2 * c[2]) out.push('inside Dashboard: the transmit key is red while sending');
  for (const f of document.querySelectorAll('.view:not([hidden]) :is(textarea, input:not([type=checkbox], [type=radio], [type=range], [type=file], [type=button]))')) {
    if (!seen(f) || f.disabled || f.readOnly) continue;
    f.focus();
    const r = f.getBoundingClientRect(); if ((r.top + r.bottom) / 2 > innerHeight / 2 || r.top < 0) out.push('inside Dashboard: text field not in the upper half: ' + desc(f) + ' y=' + n(r.top));
  }
  if (document.activeElement) document.activeElement.blur();
  return out;
})()`;
// look-build-4: the drawn words against what is under them (4.5 to 1; 3 to 1 for large ones), in the colour given. A
// disabled control is left out, and so is what is drawn inside a canvas (look.test.js has those colours).
const CONTRAST = colour => String.raw`(() => {
  const de = document.documentElement, was = de.dataset.colour, out = new Set(), cv = document.createElement('canvas').getContext('2d', { willReadFrequently: true }), memo = new Map();
  const rgba = c => { if (!memo.has(c)) { cv.clearRect(0, 0, 1, 1); cv.fillStyle = c; cv.fillRect(0, 0, 1, 1); const d = cv.getImageData(0, 0, 1, 1).data; memo.set(c, [d[0], d[1], d[2], d[3] / 255]); } return memo.get(c); };
  const over = (a, b) => [0, 1, 2].map(i => a[i] * a[3] + b[i] * (1 - a[3])).concat(1);
  const lum = c => { const [r, g, b] = c.slice(0, 3).map(v => { v /= 255; return v <= 0.04045 ? v / 12.92 : ((v + 0.055) / 1.055) ** 2.4; }); return 0.2126 * r + 0.7152 * g + 0.0722 * b; };
  de.dataset.colour = '${colour}';
  let count = 0;
  for (const e of document.querySelectorAll('body *')) {
    const field = e.matches('input:not([type=checkbox], [type=radio], [type=range], [type=file]), select, textarea');
    if (!field && ![...e.childNodes].some(t => t.nodeType === 3 && t.textContent.trim()) || e.closest('[disabled], option, .ft8-mk, .js8-mk, .wf-marks') || e.closest('label')?.querySelector(':disabled')) continue;
    const r = e.getBoundingClientRect(), x = r.left + r.width / 2, y = r.top + r.height / 2;
    if (r.width < 2 || r.height < 2 || x < 0 || y < 0 || x > innerWidth || y > innerHeight || !e.checkVisibility({ opacityProperty: true, visibilityProperty: true })) continue;
    const pile = document.elementsFromPoint(x, y), i = pile.indexOf(e);
    if (i < 0 && getComputedStyle(e).pointerEvents !== 'none') continue;   // scrolled out of its box, or under a sheet
    const under = (i < 0 ? [e, ...pile] : pile.slice(i)), stack = [];
    if (under.some(u => u.tagName === 'CANVAS') || i > 0 && pile.slice(0, i).some(u => !e.contains(u))) continue;
    for (const u of under) { const c = rgba(getComputedStyle(u).backgroundColor); if (c[3] > 0) stack.push(c); if (c[3] >= 0.99) break; }
    let bg = [255, 255, 255, 1]; for (const c of stack.reverse()) bg = over(c, bg);
    const cs = getComputedStyle(e), a = lum(over(rgba(cs.color), bg)), b = lum(bg), ratio = (Math.max(a, b) + 0.05) / (Math.min(a, b) + 0.05), px = parseFloat(cs.fontSize);
    count++;
    if (ratio < (px >= 24 || px >= 18.66 && cs.fontWeight >= 700 ? 3 : 4.5) - 0.005) out.add('contrast ' + ratio.toFixed(2) + ' in ${colour}: ' + e.tagName.toLowerCase() + (e.id ? '#' + e.id : e.classList[0] ? '.' + e.classList[0] : '') + ' "' + e.textContent.trim().slice(0, 18) + '"');
  }
  de.dataset.colour = was;
  return count ? [...out] : ['contrast: nothing measured'];
})()`;
// The TX lock's key with its longest words, the ones that ask for the second tap: none cut off, and all of its row on the screen.
const LOCK = `(() => {
  const k = document.getElementById('tx-lock'), W = document.documentElement.clientWidth, out = [];
  if (!k) return ['no TX lock key'];
  const was = [k.hidden, k.textContent];
  k.hidden = false; k.textContent = 'Tap again: TX lock off';
  const r = k.getBoundingClientRect(), row = [...k.parentElement.children].filter(e => e.getClientRects().length).map(e => [e.id || e.tagName, e.getBoundingClientRect()]);
  if (!r.width) out.push('not shown');
  if (k.scrollWidth > k.clientWidth + 1 || k.scrollHeight > k.clientHeight + 1) out.push('its words are cut: ' + k.scrollWidth + 'x' + k.scrollHeight + ' in ' + k.clientWidth + 'x' + k.clientHeight);
  for (const [n, b] of row) {
    if (b.right > W + 1 || b.left < -1) out.push(n + ' is off the screen: ' + Math.round(b.left) + ' to ' + Math.round(b.right) + ' of ' + W);
    if (n !== 'tx-lock' && b.width && Math.min(b.right, r.right) - Math.max(b.left, r.left) > 1 && Math.min(b.bottom, r.bottom) - Math.max(b.top, r.top) > 1) out.push('it lies over ' + n);
  }
  [k.hidden, k.textContent] = was;
  return out;
})()`;

// dash-menu: off a phone, 'open' opens the menu with Menu and measures it (under the bar, inside the screen, 13 tiles,
// Hold to transmit uncovered); 'keys' checks Esc, F9, 1, Esc back to Radio, ], a digit into the dial, and a page under
// the bar with no strip. Each key is a keydown on the page; nothing is sent to the radio.
const MENU = step => `(() => {
  const out = [], m = document.getElementById('menu'), b = document.getElementById('ptt'), bar = document.getElementById('strip'), foot = document.querySelector('.dash-foot');
  const key = k => document.body.dispatchEvent(new KeyboardEvent('keydown', { key: k, bubbles: true, cancelable: true }));
  const later = () => new Promise(r => setTimeout(r, 120)), at = () => location.hash;
  if ('${step}' === 'open') {
    document.getElementById('dash-menu').click();
    if (m.hidden) return ['Menu did not open'];
    const r = m.getBoundingClientRect(), d = bar.getBoundingClientRect(), p = b.getBoundingClientRect();
    if (r.top < d.bottom - 0.5) out.push('menu starts inside the band');
    if (r.bottom > foot.getBoundingClientRect().top + 0.5 || r.left < -0.5 || r.right > innerWidth + 0.5) out.push('menu past the screen');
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
    if (!s.getClientRects().length) out.push('a page has no band');
    if (Math.abs(c.top - bar.getBoundingClientRect().bottom) > 1.5) out.push('a page does not start under the band');
    location.hash = '#operate/receive'; return later();
  }).then(() => out);
})()`;
// FT8 and JS8: a list drawn again keeps the keyboard's focus. Lost to the page, the next press of Space keys PTT (app.js).
const LISTKEYS = `(() => {
  const id = { 'digital/ft8': 'ft8-act', 'digital/js8': 'js8-heard' }[location.hash.slice(1)], l = id && document.getElementById(id), out = [];
  if (!l) return out;
  const rows = [...l.querySelectorAll('button')];
  if (rows.length < 2) return ['a list without made-up stations'];
  rows[1].focus(); rows[1].click();
  if (!l.contains(document.activeElement)) out.push('a line picked by keyboard loses the focus: Space would key PTT');
  if (document.activeElement && document.activeElement !== document.body) document.activeElement.blur();
  if (id === 'ft8-act' && document.documentElement.dataset.held) {
    const r = l.getBoundingClientRect(), n = [...l.querySelectorAll('.dec')].filter(d => { const q = d.getBoundingClientRect(); return q.top >= r.top - 1 && q.bottom <= r.bottom + 1; }).length;
    if (n < 5) out.push('inside Dashboard the list shows ' + n + ' messages whole, under 5');
  }
  return out;
})()`;
// The group's tabs are the only way to some pages (menu.test.js counts on them), so wherever they are drawn they can be
// clicked, at the top of the view and at every size; where they aren't, the bar below or the menu has every page of the group.
const WAYS = `(() => {
  const n = document.getElementById('nav-tabs');
  if (n.hidden) return [];   // a group of one view
  if (!n.getClientRects().length) {   // look-frame: FT8, JS8, CW, Text and Pictures have no tabs off a phone: the bar below or the menu has each page
    const ways = [...document.querySelectorAll('.dash-foot a[href], #menu a[href], #menu [data-addr]')].map(a => a.getAttribute('href') || '#' + a.dataset.addr);
    return [...n.querySelectorAll('a')].map(a => a.getAttribute('href')).filter(h => !ways.includes(h)).map(h => '?' + h);   // perhaps a tab on another page: the loop below knows
  }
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
    if (r.top < t.bottom - 0.5) out.push('starts ' + Math.round(t.bottom - r.top) + ' px into the band');
    if (r.bottom > innerHeight + 0.5 || r.left < -0.5 || r.right > innerWidth + 0.5) out.push('past the screen (y=' + Math.round(r.top) + '-' + Math.round(r.bottom) + ')');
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
  await send('Emulation.setFocusEmulationEnabled', { enabled: true });   // a window in front, as a person's is: without it no focus event comes
  // the sizes inside Dashboard have a page of their own, loaded after the others
  const ours = SIZES_RUN.filter(s => !s[6]), theirs = SIZES_RUN.filter(s => s[6]);
  let views = null; const fails = [], cases = [];
  if (theirs.length && !ours.length) await both();
  if (!ours.length) return over();
  const load = new Promise((resolve, reject) => { loaded = resolve; setTimeout(() => reject(new Error('no load event in 45 s')), 45000); });
  await send('Page.navigate', { url: page });
  await load;
  await wait(500);
  await evaluate(FEED.hold);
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
  views = (await evaluate(`window.PmrNav ? PmrNav.VIEWS.map(v => v.addr) : ['']`)).value || [''];
  await evaluate(FEED.stations);
  let size = '';
  for (const [w, h, mobile, touch, texts, held] of ours) for (const text of texts) for (const theme of THEMES) {
    const phone = w < 641, look = `document.documentElement.dataset.look = '${theme === 'dark' ? 'night' : 'day'}'`;
    let key = null; const asked = new Set(), tabs = new Set();
    if (size !== `${w}x${h}`) console.log(`${Math.round(performance.now() / 1000)} s: ${size = `${w}x${h}`} starts, ${cases.length} cases done`);
    at = `${w}x${h} ${text}px ${theme}`;
    await send('Emulation.setDeviceMetricsOverride', { width: w, height: h, deviceScaleFactor: 1, mobile });
    await send('Emulation.setTouchEmulationEnabled', touch ? { enabled: true, maxTouchPoints: 5 } : { enabled: false });
    await send('Page.setFontSizes', { fontSizes: { standard: text, fixed: Math.round(text * 13 / 16) } });
    await send('Emulation.setEmulatedMedia', { features: [{ name: 'prefers-color-scheme', value: theme }] });
    // a look the page didn't choose itself tells it that it is held; Dashboard's words follow
    if (held) await evaluate(`(async () => { const d = document.documentElement.dataset; if (!d.held) { d.look = 'x'; await new Promise(r => setTimeout(r, 60)); } d.units = 'mi ft nm'; ${look}; })()`);
    for (const view of views) {
      if (view) await evaluate(`location.hash = '#${view}'`);
      await wait(200);
      const ways = (await evaluate(WAYS)).value || ['tabs measure failed'];
      const early = phone && text === 16 ? (await evaluate(PHONE)).value || ['phone measure failed'] : [];
      if (w === 1280 && theme === 'light') early.push(...((await evaluate(LISTKEYS)).value || ['list keys measure failed']));
      if (w === 1280 && h === 800) for (const c of ['blue', 'orange', 'grey', 'grey-orange']) for (const f of (await evaluate(CONTRAST(c))).value || ['contrast measure failed']) early.push(f);
      if (shots && !phone && held) await shot(`${prefix}-top-${w}-${h}-${theme}-${view.replace('/', '-')}.png`);
      await evaluate(`scrollTo(0, document.documentElement.scrollHeight); for (const e of document.querySelectorAll('.col, .side, .scope-col')) e.scrollTop = e.scrollHeight`);   // at the foot, far from where the strip sits
      await wait(250);
      const tag = `${w}x${h} ${text}px ${theme} ${view || 'page'}`;
      cases.push(tag);
      at = tag;
      for (const f of ways.concat(early)) if (f[0] === '?') asked.add(f.slice(1)); else fails.push(tag + ': ' + f);
      for (const t of (await evaluate(`[...document.querySelectorAll('#nav-tabs a')].filter(a => a.getClientRects().length).map(a => a.getAttribute('href'))`)).value || []) tabs.add(t);
      for (const f of (await evaluate(MEASURE)).value || ['measure failed']) fails.push(tag + ': ' + f);
      if (touch && theme === 'light') for (const f of (await evaluate(TARGETS)).value || ['targets measure failed']) fails.push(tag + ': ' + f);
      if (text === 16 && phone) {
        const tall = (await evaluate(`Math.round(document.getElementById('strip').getBoundingClientRect().height)`)).value;
        if (!(tall <= 170)) fails.push(tag + ': band ' + tall + ' px tall, over 170');
      } else if (text === 16) {
        const [place, wrong] = (await evaluate(FRAME)).value || ['', ['frame measure failed']];
        for (const f of wrong) fails.push(tag + ': ' + f);
        if (place && place !== (key = key || place)) fails.push(tag + ': the transmit key moved: ' + place + ', first ' + key);
      }
      if (held) for (const f of (await evaluate(HELD)).value || ['inside Dashboard: measure failed']) fails.push(tag + ': ' + f);
      if (shots) await shot(`${prefix}-${w}-${text}-${theme}-${(view || 'page').replace('/', '-')}.png`);
    }
    const tag = `${w}x${h} ${text}px ${theme}`;
    for (const a of asked) if (!tabs.has(a)) fails.push(tag + ': no way to ' + a + ': no page has it as a tab, and neither the bar nor the menu has it');
    await evaluate(`location.hash = '#operate/receive'`); await wait(200);   // dash-menu: the last view, Encryption keys, is a page with no strip
    for (const f of (await evaluate(KEYED)).value || ['keyed measure failed']) fails.push(tag + ' keyed: ' + f);
    for (const lw of w === 820 || w === 980 ? [w, 800] : [w]) {
      if (lw !== w) { await send('Emulation.setDeviceMetricsOverride', { width: lw, height: h, deviceScaleFactor: 1, mobile }); await wait(200); }
      for (const f of (await evaluate(LOCK)).value || ['measure failed']) fails.push(tag + ' TX lock' + (lw !== w ? ' at ' + lw : '') + ': ' + f);
      if (lw !== w) { await send('Emulation.setDeviceMetricsOverride', { width: w, height: h, deviceScaleFactor: 1, mobile }); await wait(200); }
    }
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
  if (ours.some(s => s[0] === 1024)) {   // from 640 up nothing in the band stands on anything else
    await send('Emulation.setTouchEmulationEnabled', { enabled: false });
    for (const w of [641, 700, 768, 853, 920, 960, 1100, 1217, 1280]) for (const h of [378, 1100]) {
      await send('Emulation.setDeviceMetricsOverride', { width: w, height: h, deviceScaleFactor: 1, mobile: false });
      for (const view of ['operate/receive', 'digital/ft8', 'digital/js8', 'digital/keyboard']) {
        await evaluate(`location.hash = '#${view}'`); await wait(120);
        for (const f of (await evaluate(DOOR.strip)).value || ['band measure failed']) fails.push(`${w}x${h} 16px light ${view}: ${f}`);
      }
    }
  }
  if (theirs.length) { loaded = null; await both(); }
  return over();
  async function both() { for (const cable of [false, true]) if (theirs.some(s => !!s[7] === cable)) { loaded = null; await inside(cable); } }
  async function inside(cable) {   // from away; or on the cable, where the page sends too
    await send('Page.addScriptToEvaluateOnNewDocument', { source: `window.doorWhole = ${cable};` + DOOR.script });
    const there = new Promise((resolve, reject) => { loaded = resolve; setTimeout(() => reject(new Error('no load event in 45 s')), 45000); });
    await send('Emulation.setTouchEmulationEnabled', { enabled: true, maxTouchPoints: 5 });
    await send('Page.navigate', { url: page });
    await there;
    let up = false;
    for (let i = 0; i < 60 && !up; i++) { await wait(250); up = (await evaluate(`!!window.demoRadio && document.body.classList.contains('held') && document.body.dataset.view === 'operate/receive'`)).value; }
    if (!up) return fails.push(NOT_UP + ': ' + (await evaluate("document.getElementById('status').textContent")).value);
    await evaluate(FEED.stations);
    views = (await evaluate('PmrNav.VIEWS.map(v => v.addr)')).value;
    for (const s of theirs.filter(x => !!x[7] === cable)) for (const theme of THEMES) {
      const [w, h] = s, name = layoutJobs.sizeOf(s);
      at = name + ' ' + theme;
      await send('Emulation.setDeviceMetricsOverride', { width: w, height: h, deviceScaleFactor: 1, mobile: true });
      await evaluate(`document.documentElement.dataset.look = '${theme === 'dark' ? 'night' : 'day'}'`);
      for (const view of views) {
        await evaluate(`location.hash = '#${view}'`); await wait(250);
        const tag = `${name} 16px ${theme} ${view}` ;
        cases.push(tag);
        for (const what of w < 641 ? [DOOR.looks] : (await evaluate(`PmrNav.away('${view}')`)).value ? [DOOR.page(view)] : [DOOR.strip, DOOR.page(view), HELD, DOOR.looks]) for (const f of (await evaluate(what)).value || ['inside Dashboard: measure failed']) fails.push(tag + ': ' + f);
        if (shots) await shot(`${prefix}-door-${name}-${theme}-${view.replace('/', '-')}.png`);
      }
      if (w >= 641) for (const f of (await evaluate(cable ? DOOR.cable : DOOR.keys)).value || ['inside Dashboard: keys measure failed']) fails.push(name + ' 16px ' + theme + ' keys: ' + f);
      if (cable && w <= 980 && theme === THEMES[0]) await firstPress(name);
      if (cable) for (const lw of w === 980 ? [w, 800] : [w]) {   // the TX lock stands in the bar below there
        await send('Emulation.setDeviceMetricsOverride', { width: lw, height: h, deviceScaleFactor: 1, mobile: true }); await wait(200);
        for (const f of (await evaluate(LOCK)).value || ['measure failed']) fails.push(name + ' 16px ' + theme + ' TX lock at ' + lw + ': ' + f);
      }
    }
  }
  // Words typed, then the key beside the field pressed: the page comes back from over the screen's own keyboard only then, and
  // the press must land all the same (nav.js, keepField). By the mouse, held a while, and by a finger's touch.
  async function firstPress(name) {
    for (const [view, field, key] of [['operate/cw', 'cw-text', 'cw-send'], ['digital/keyboard', 'kbd-text', 'kbd-send']]) for (const hand of ['mouse', 'finger']) {
      const at = id => evaluate(`(() => { const r = document.getElementById('${id}').getBoundingClientRect(); return [r.left + r.width / 2, r.top + r.height / 2]; })()`).then(a => a.value);
      await evaluate(`location.hash = '#operate/receive'`); await wait(200); await evaluate(`location.hash = '#${view}'`); await wait(400);
      await evaluate(`(() => { const f = document.getElementById('${field}'), k = document.getElementById('${key}'); window.pressed = []; f.disabled = k.disabled = false; f.form && (f.form.onsubmit = e => e.preventDefault());
        for (const t of ['mouseup', 'click']) addEventListener(t, window.sawPress = window.sawPress || (e => window.pressed.push(e.type + ' on ' + (e.target.id || e.target.tagName))), true);
        f.scrollIntoView({ block: 'end' }); f.focus({ preventScroll: true }); })()`);
      await wait(300);
      const [x, y] = await at(key);
      if (hand === 'mouse') { await send('Input.dispatchMouseEvent', { type: 'mousePressed', x, y, button: 'left', buttons: 1, clickCount: 1 }); await wait(200); await send('Input.dispatchMouseEvent', { type: 'mouseReleased', x, y, button: 'left', clickCount: 1 }); }
      else { await send('Input.dispatchTouchEvent', { type: 'touchStart', touchPoints: [{ x, y }] }); await wait(80); await send('Input.dispatchTouchEvent', { type: 'touchEnd', touchPoints: [] }); }
      await wait(400);
      const got = (await evaluate('window.pressed.join(", ")')).value, y2 = (await at(key))[1];
      if (!got.includes('click on ' + key)) fails.push(`${name} 16px first press ${view}: by ${hand} it does not land on #${key}: ${got || 'nothing'} (the key at ${Math.round(y)}, then ${Math.round(y2)})`);
    }
  }
  async function over() {
  await send('Emulation.clearDeviceMetricsOverride');
  ws.close();
  if (errs.length) return finish(1, 'layout: FAIL script error: ' + errs[0].slice(0, 160));
  if (resultFile) fs.writeFileSync(resultFile, JSON.stringify({ cases, views, fails }));
  finish(...report(fails, cases.length, views.length));
  }
})().catch(e => browserFail('layout: FAIL ' + e.message));
