// The Radio page's keys and sheet in headless Chromium, with real touch events, inside Dashboard's door on this computer's
// cable (layout-door.js) with the demo radio as a PMR-171: every key does something or says why not, no key is under 44 px,
// the sheet's four ways to close, a touch beside it tunes nothing, and a sheet or a settings page swept past its end (finger
// and wheel) leaves the frequency and the picture's span as they were. Last, the same finger on the picture must move the
// frequency: else the check couldn't have seen a fault. Sizes: 1280x568, 820x1180, 390x844.
// Usage: timeout 200 node tools/face-check.js [--page FILE] [chromium]; exit 0 when nothing failed.
'use strict';
const { spawn } = require('child_process'), fs = require('fs'), os = require('os'), path = require('path');
const args = process.argv.slice(2), at = args.indexOf('--page'), page = path.resolve(at >= 0 ? args.splice(at, 2)[1] : path.join(__dirname, '..', 'web', 'index.html'));
const DOOR = require('./layout-door.js').script.replace('{ model: 1, variant: 0 }', '{}'), prof = fs.mkdtempSync(path.join(os.tmpdir(), 'face-check-'));
const wait = ms => new Promise(r => setTimeout(r, ms)), bad = [];
const ch = spawn(args[0] || '/usr/bin/chromium', ['--headless=new', '--disable-gpu', '--no-first-run', '--hide-scrollbars', '--user-data-dir=' + prof, '--remote-debugging-port=0', 'about:blank'], { stdio: ['ignore', 'ignore', 'pipe'] });
const end = code => { ch.once('exit', () => { fs.rmSync(prof, { recursive: true, force: true, maxRetries: 10, retryDelay: 100 }); process.exit(code); }); ch.kill(); };
setTimeout(() => { console.log('face-check: took too long, at ' + stage); end(2); }, +process.env.FACE_MAX || 180000);
let err = '', stage = '';
ch.stderr.on('data', async d => {
  if (err === null) return;
  err += d; const m = /ws:\/\/([^/]+)\//.exec(err); if (!m) return; err = null;
  try { let n = 0; for (const s of [[1280, 568], [820, 1180], [390, 844]].filter(s => !process.env.FACE_W || +process.env.FACE_W === s[0])) n += await size(m[1], ...s); for (const b of bad) console.log('FAIL ' + b); console.log(`face-check: ${n} checks, ${bad.length} failed`); end(bad.length ? 1 : 0); } catch (e) { console.log(e.stack); end(1); }
});
async function size(host, W, H) {
  const t = await (await fetch(`http://${host}/json/new?about:blank`, { method: 'PUT' })).json(), ws = new WebSocket(t.webSocketDebuggerUrl); await new Promise(r => { ws.onopen = r; });
  let id = 0, n = 0; const calls = new Map(), phone = W < 641;
  const ok = (good, what) => { n++; if (!good) bad.push(`${W}x${H}: ${what}`); };
  ws.onmessage = e => { const m = JSON.parse(e.data); if (m.id) { calls.get(m.id)(m.result || m.error); calls.delete(m.id); } else if (m.method === 'Runtime.exceptionThrown') ok(false, 'the page threw: ' + (m.params.exceptionDetails.exception?.description || m.params.exceptionDetails.text).slice(0, 200)); };
  const send = (method, params = {}) => new Promise(r => { calls.set(++id, r); ws.send(JSON.stringify({ id, method, params })); });
  const ev = async x => { const r = await send('Runtime.evaluate', { expression: x, returnByValue: true, awaitPromise: true }); if (r.exceptionDetails) throw new Error(x + ': ' + r.exceptionDetails.exception?.description); return r.result.value; };
  const mid = q => ev(`(()=>{const r=document.querySelector(${JSON.stringify(q)}).getBoundingClientRect();return [r.x+r.width/2,r.y+r.height/2,r.width,r.height]})()`);
  const touch = async (type, x, y) => { send('Input.dispatchTouchEvent', { type, touchPoints: type === 'touchEnd' ? [] : [{ x, y }] }); await wait(20); };   // its answer isn't waited for: Chromium holds it back while the page has the touch
  const sweep = async (x, y, dx, dy) => { await touch('touchStart', x, y); for (let i = 1; i <= 12; i++) { await touch('touchMove', x + dx * i / 12, y + dy * i / 12); await wait(16); } await touch('touchEnd'); await wait(120); };
  const tap = async q => { const [x, y] = await mid(q); await touch('touchStart', x, y); await touch('touchEnd'); await wait(200); };
  const shown = () => ev('pmrKeys.shown()'), still = () => ev(`document.getElementById('dial').textContent+' '+document.querySelector('.scale').textContent.replace(/\\s+/g,' ')+' '+scrollY+' '+visualViewport.scale`);
  await send('Runtime.enable'); await send('Page.enable'); await send('Page.bringToFront'); await send('Emulation.setFocusEmulationEnabled', { enabled: true }); await send('Page.addScriptToEvaluateOnNewDocument', { source: 'window.doorWhole = true; window.doorHome = false;' + DOOR });
  await send('Emulation.setDeviceMetricsOverride', { width: W, height: H, deviceScaleFactor: 1, mobile: true }); await send('Emulation.setTouchEmulationEnabled', { enabled: true, maxTouchPoints: 5 });
  await send('Page.navigate', { url: 'file://' + page });
  for (let i = 0; i < 60 && !(await ev(`!!window.pmrKeys && document.querySelectorAll('#fk button').length > 20 && document.getElementById('ptt').disabled === false`)); i++) await wait(250);
  stage = `${W}x${H} loaded`;
  const all = () => (phone ? tap('#fk-all') : null);
  // each key acts or says why; its size
  await all();
  const names = await ev(`[...document.querySelectorAll('#fk button[data-k]')].map(b=>b.dataset.k)`);
  ok(names.length >= 23, names.length + ' keys');
  const small = `[...document.querySelectorAll('#fk button, #fk-head button, #fk-sheet button, #dash-ctl, #tx-lock, #ptt, #up, #down, #dash-tabs a, #nav-bar a, #set-list a, #set-head button')].filter(b=>b.offsetParent&&(b.offsetHeight<44||b.offsetWidth<44)&&!(b.closest('.fk-head, #set-head')&&b.offsetHeight>=40)).map(b=>(b.id||b.dataset.k||b.textContent)+' '+b.offsetWidth+'x'+b.offsetHeight).join(', ')`;
  ok(!(await ev(small)), 'under 44 px: ' + await ev(small));
  await ev('pmrKeys.open("")');
  for (const k of names) {
    stage = `${W}x${H} the key ${k}`; await ev(`(()=>{window.sent=0;const s=pmrApp.session();if(!s.told){s.told=1;for(const m of ['request','requestNow','send']){const q=s[m].bind(s);s[m]=(...a)=>{window.sent++;return q(...a)};}}document.getElementById('fk-say').hidden=true})()`);
    await ev(`pmrKeys.act('${k}')`); await wait(250);
    const did = await ev(`pmrKeys.shown()||(!document.getElementById('fk-say').hidden&&document.getElementById('fk-say').textContent)||(window.sent?'sent':'')`);
    ok(did, 'the key ' + k + ' did nothing and said nothing');
    if (did === k) { const s = await ev(small); ok(!s, k + "'s sheet, under 44 px: " + s); }
    await ev('pmrKeys.open("")');
  }
  // the four ways to close; the touch beside
  const key = phone ? '#fk-head [data-k=band]' : '#fk [data-k=band]', was = await still();
  const until = async open => { for (let i = 0; i < 40 && !(await shown()) === open; i++) await wait(50); await wait(150); };   // two seconds at most
  const say = async (how, go) => { stage = `${W}x${H} ${how}`; await tap(key); await until(true); ok(await shown() === 'band', 'the Band key opened no sheet before: ' + how); await go(); await until(false); ok(!(await shown()), 'still open after: ' + how); ok(await still() === was, how + ' changed ' + was + ' to ' + await still()); };
  await say('Close', () => tap('#fk-close')); await say('its own key', () => (phone ? ev(`pmrKeys.act('band')`) : tap(key)));
  if (!phone) await say('Escape', async () => { await send('Input.dispatchKeyEvent', { type: 'keyDown', key: 'Escape', code: 'Escape', windowsVirtualKeyCode: 27 }); await wait(100); });
  const beside = async () => { const r = await ev(`(()=>{const r=document.querySelector('.scope').getBoundingClientRect(),y=r.y+r.height*0.12,x=r.x+r.width*0.15;return [x,y,document.elementFromPoint(x,y).id]})()`); ok(r[2] === 'fk-beside', 'the touch beside meets ' + r[2]); return r; };
  await say('a touch beside it', async () => { const [x, y] = await beside(); await touch('touchStart', x, y); await touch('touchEnd'); await wait(200); });
  await say('a drag beside it', async () => { const [x, y] = await beside(); await sweep(x, y, 120, 20); await until(false); if (await shown()) await ev('pmrKeys.open("")'); });
  // swept past its end, by a finger and by the wheel
  await ev(`pmrKeys.open('mode')`); await wait(400);
  const over = async what => { stage = `${W}x${H} ${what} swept`; const q = what === 'sheet' ? '#fk-body' : what === 'list' ? '#set-list' : '#app > .col', [x, y, , h] = await mid(q), before = await still(); for (const d of [1, 1, -1, -1, -1]) await sweep(x, y - d * h * 0.2, 0, d * h * 0.45); for (const d of [-400, -400, 400, 400, 400, 400]) { send('Input.dispatchMouseEvent', { type: 'mouseWheel', x, y, deltaX: 0, deltaY: d }); await wait(30); } ok(await still() === before, 'the ' + what + ' swept past its end changed ' + before + ' to ' + await still()); };
  await over('sheet'); await ev('pmrKeys.open("")');
  if (phone) await over('page');
  await ev(`location.hash='#settings/${phone ? 'list' : 'radio'}'`); await wait(300); await over('list'); await ev(`location.hash='#settings/radio'`); await wait(300); await over('page'); { const s = await ev(small); ok(!s, 'Settings, under 44 px: ' + s); }
  await ev(`location.hash='#operate/receive'`); await wait(400);
  const [x, y] = await mid('.scope'), f = await still(); await sweep(x - 60, y * 0.8, 150, 0); await wait(300); ok(await still() !== f, 'a finger drawn along the picture moved nothing: this check sees nothing');
  ws.close(); return n;
}
