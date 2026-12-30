// How busy pages are, side by side: each in a headless Chromium of its own, all at the same moment, inside Dashboard's door
// (layout-door.js) with the demo radio as a PMR-171 on this computer's cable, at 1280x568. The figure is the processor time of
// the page's main thread, not the time that passed, so a busy computer moves it little. The page must prove that it draws: the
// drawings and the waterfall's lines are counted, and a page that drew none makes the run fail.
// Usage: node tools/page-busy.js [--s 30] [--runs 3] [--view operate/receive] [--size 1280x568] [--who] INDEX.html [INDEX.html ...]
// --who: which files and functions had the time (a sampling profile; it costs a little itself, so not for the figure).
'use strict';
const { spawn } = require('child_process'), fs = require('fs'), os = require('os'), path = require('path');
const args = process.argv.slice(2), opt = (n, d) => { const i = args.indexOf('--' + n); return i < 0 ? d : args.splice(i, 2)[1]; };
const secs = +opt('s', 30), runs = +opt('runs', 3), view = opt('view', 'operate/receive'), [W, H] = opt('size', '1280x568').split('x').map(Number);
const who = args.includes('--who'); if (who) args.splice(args.indexOf('--who'), 1);
const DOOR = require('./layout-door.js').script.replace('{ model: 1, variant: 0 }', '{}');
const wait = ms => new Promise(r => setTimeout(r, ms)), load = () => os.loadavg()[0].toFixed(1), r1 = x => Math.round(x * 10) / 10;
const open = [];
const shut = () => Promise.all(open.splice(0).map(b => new Promise(r => { b.ch.once('exit', () => { fs.rmSync(b.prof, { recursive: true, force: true, maxRetries: 10, retryDelay: 100 }); r(); }); b.ch.kill(); })));
setTimeout(() => { console.log('page-busy: took too long'); shut().then(() => process.exit(2)); }, (runs * (secs + 30) + 30) * 1000).unref();

async function start(page) {
  const prof = fs.mkdtempSync(path.join(os.tmpdir(), 'page-busy-'));
  const ch = spawn('/usr/bin/chromium', ['--headless=new', '--disable-gpu', '--no-first-run', '--hide-scrollbars', '--disable-renderer-backgrounding', '--disable-backgrounding-occluded-windows', '--disable-background-timer-throttling', '--user-data-dir=' + prof, '--remote-debugging-port=0', 'about:blank'], { stdio: ['ignore', 'ignore', 'pipe'] });
  open.push({ ch, prof });
  const host = await new Promise((ok, no) => { let err = ''; ch.once('exit', () => no(new Error('Chromium ended'))); ch.stderr.on('data', d => { err += d; const m = /ws:\/\/([^/]+)\//.exec(err); if (m) ok(m[1]); }); });
  const t = (await (await fetch(`http://${host}/json`)).json()).find(x => x.type === 'page'), ws = new WebSocket(t.webSocketDebuggerUrl); await new Promise(r => { ws.onopen = r; });
  let id = 0; const calls = new Map(), threw = [];
  ws.onmessage = e => { const m = JSON.parse(e.data); if (m.id) { calls.get(m.id)(m.result || m.error); calls.delete(m.id); } else if (m.method === 'Runtime.exceptionThrown') threw.push(m.params.exceptionDetails.exception?.description || m.params.exceptionDetails.text); };
  const send = (method, params = {}) => new Promise(r => { calls.set(++id, r); ws.send(JSON.stringify({ id, method, params })); });
  const ev = async x => (await send('Runtime.evaluate', { expression: x, returnByValue: true, awaitPromise: true })).result?.value;
  await send('Runtime.enable'); await send('Page.enable'); await send('Page.bringToFront'); await send('Emulation.setFocusEmulationEnabled', { enabled: true }); await send('Performance.enable', { timeDomain: 'threadTicks' });
  await send('Page.addScriptToEvaluateOnNewDocument', { source: 'window.doorWhole=true;' + DOOR });
  await send('Emulation.setDeviceMetricsOverride', { width: W, height: H, deviceScaleFactor: 1, mobile: true });
  await send('Page.navigate', { url: 'file://' + path.resolve(page) + '#' + view });
  const fall = `document.getElementById('waterfall').fall`;
  for (let i = 0; i < 80 && !(await ev(`!!(${fall} && ${fall}.p > 5)`)); i++) await wait(250);
  await ev(`location.hash='#${view}'`); await wait(2500);
  await ev(`(() => { const f = ${fall}; window.busyN = 0; if (f) { const t = f.tick; f.tick = function () { window.busyN++; return t.call(this); }; } })()`);
  return { send, ev, threw, look: () => ev(`(() => { const f = ${fall}; return { frames: window.busyN, lines: f ? f.p : 0, view: document.body.dataset.view, hz: demoRadio.state ? demoRadio.state.rx_hz : 0 }; })()`),
    figures: async () => Object.fromEntries((await send('Performance.getMetrics')).metrics.map(m => [m.name, m.value])) };
}
async function measure(p) {
  if (who) { await p.send('Profiler.enable'); await p.send('Profiler.setSamplingInterval', { interval: 500 }); await p.send('Profiler.start'); }
  const a = await p.figures(), la = await p.look(), t0 = performance.now(); await wait(secs * 1000);
  const b = await p.figures(), lb = await p.look(), s = (performance.now() - t0) / 1000, pc = k => r1(100 * (b[k] - a[k]) / s);
  const out = { busy: pc('TaskDuration'), script: pc('ScriptDuration'), style: pc('RecalcStyleDuration'), layout: pc('LayoutDuration'), styles: r1((b.RecalcStyleCount - a.RecalcStyleCount) / s), layouts: r1((b.LayoutCount - a.LayoutCount) / s),
    frames: r1((lb.frames - la.frames) / s), lines: r1((lb.lines - la.lines) / s), view: lb.view };
  if (who) {
    const { profile } = await p.send('Profiler.stop'), by = new Map(), files = new Map(), node = new Map(profile.nodes.map(n => [n.id, n]));
    profile.samples.forEach((n, i) => { const c = node.get(n).callFrame, d = profile.timeDeltas[i] / 1e4 / s, f = path.basename(c.url || '') || c.functionName; if (c.functionName === '(idle)') return; const k = f + ' ' + (c.functionName || '(no name)') + ':' + (c.lineNumber + 1); by.set(k, (by.get(k) || 0) + d); files.set(f, (files.get(f) || 0) + d); });
    const top = (m, n) => [...m].sort((x, y) => y[1] - x[1]).slice(0, n).map(([k, v]) => k + ' ' + v.toFixed(1)).join('; ');
    out.who = '  files: ' + top(files, 14) + '\n  functions: ' + top(by, 26);
  }
  return out;
}
(async () => {
  let bad = 0; const all = args.map(() => []);
  for (let n = 0; n < runs; n++) {
    const ps = []; for (const a of args) ps.push(await start(a));
    const from = load(), got = await Promise.all(ps.map(measure));
    got.forEach((g, i) => {
      all[i].push(g.busy); const still = view === 'operate/receive' && (g.frames < 1 || g.lines < 1); if (still || g.view !== view || ps[i].threw.length) bad++;
      console.log(`run ${n + 1} ${args[i]}: busy ${g.busy} %, script ${g.script}, style ${g.style} (${g.styles} a second), layout ${g.layout} (${g.layouts}); drawings ${g.frames} and lines ${g.lines} a second${still ? ' NOT DRAWING' : ''}${g.view === view ? '' : ' on ' + g.view}; load ${from} to ${load()}`);
      for (const t of ps[i].threw.slice(0, 2)) console.log('  threw: ' + t.slice(0, 200)); if (g.who) console.log(g.who);
    });
    await shut();
  }
  all.forEach((v, i) => console.log(`${args[i]}: ${v.join(', ')}; the middle one ${[...v].sort((x, y) => x - y)[v.length >> 1]} %`));
  process.exit(bad ? 1 : 0);
})().catch(e => { console.log('page-busy: ' + e.stack); shut().then(() => process.exit(1)); });
