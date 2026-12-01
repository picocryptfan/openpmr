// Opens web/index.html from disk in headless Chromium, runs the demo radio through the page
// (connect, ask, accept, tune, hold PTT by mouse and by Space, let go on blur), prints each check,
// and saves screenshots. Usage: timeout 120 node tools/web-smoke.js OUTDIR [chromium]
'use strict';
const { spawn } = require('node:child_process');
const fs = require('node:fs');
const path = require('node:path');
const out = path.resolve(process.argv[2] || path.join(__dirname, '..', 'build', 'web-smoke')); // never the repository root
const browser = process.argv[3] || 'chromium';
const page = 'file://' + path.resolve(__dirname, '../web/index.html');
fs.mkdirSync(out, { recursive: true });
const ch = spawn(browser, ['--headless=new', '--disable-gpu', '--no-first-run', '--no-default-browser-check',
  '--user-data-dir=' + path.join(out, 'profile'), '--remote-debugging-port=0', 'about:blank'], { stdio: ['ignore', 'ignore', 'pipe'] });
const wait = ms => new Promise(r => setTimeout(r, ms));
let failed = 0;
const check = (name, ok, got) => { if (!ok) failed++; console.log((ok ? 'ok   ' : 'FAIL ') + name + (ok ? '' : ' -> ' + JSON.stringify(got))); };

(async () => {
  const port = await new Promise((resolve, reject) => {
    let err = '';
    ch.stderr.on('data', d => { err += d; const m = /DevTools listening on ws:\/\/[^:]+:(\d+)/.exec(err); if (m) resolve(m[1]); });
    setTimeout(() => reject(new Error('no DevTools port in 15 s')), 15000);
  });
  const list = await (await fetch('http://127.0.0.1:' + port + '/json/list')).json();
  const ws = new WebSocket(list.find(t => t.type === 'page').webSocketDebuggerUrl);
  await new Promise(r => ws.addEventListener('open', r));
  let id = 0; const waiting = {}, problems = [];
  ws.addEventListener('message', ev => {
    const m = JSON.parse(ev.data);
    if (m.id && waiting[m.id]) { waiting[m.id](m); delete waiting[m.id]; }
    if (m.method === 'Runtime.exceptionThrown') problems.push(m.params.exceptionDetails.exception?.description || m.params.exceptionDetails.text);
    if (m.method === 'Runtime.consoleAPICalled' && m.params.type === 'error') problems.push(m.params.args.map(a => a.value).join(' '));
    if (m.method === 'Log.entryAdded' && m.params.entry.level === 'error') problems.push(m.params.entry.text);
  });
  const cdp = (method, params) => new Promise(r => { waiting[++id] = r; ws.send(JSON.stringify({ id, method, params: params || {} })); });
  const js = async expr => (await cdp('Runtime.evaluate', { expression: expr, returnByValue: true })).result.result.value;
  const text = sel => js(`document.querySelector(${JSON.stringify(sel)}).textContent`);
  const shot = async name => fs.writeFileSync(path.join(out, name), Buffer.from((await cdp('Page.captureScreenshot', { captureBeyondViewport: true })).result.data, 'base64'));
  const metrics = (width, mobile) => cdp('Emulation.setDeviceMetricsOverride', { width, height: mobile ? 900 : 1150, deviceScaleFactor: 1, mobile });
  const scheme = v => cdp('Emulation.setEmulatedMedia', { features: [{ name: 'prefers-color-scheme', value: v }] });
  const key = async (type, k, code, kc) => cdp('Input.dispatchKeyEvent', { type, key: k, code, windowsVirtualKeyCode: kc, text: type === 'keyDown' && k === ' ' ? ' ' : undefined });

  await cdp('Runtime.enable'); await cdp('Page.enable'); await cdp('Log.enable');
  await metrics(1100, false); await scheme('light');
  await cdp('Page.navigate', { url: page }); await wait(800);
  check('page loads with "Not connected."', (await text('#status')) === 'Not connected.', await text('#status'));
  await js("document.getElementById('demo').click()"); await wait(1200);
  check('demo connects', /Connected to the demo radio/.test(await text('#status')), await text('#status'));
  check('listen-only shown', /^Listen only/.test(await text('#access-text')), await text('#access-text'));
  check('PTT disabled while listen-only', await js("document.getElementById('ptt').disabled"), false);
  check('frequency shown', (await js("document.getElementById('freq').value")) === '14.074.000', await js("document.getElementById('freq').value"));
  check('meters stream', /dBm$/.test(await text('#m-sig')), await text('#m-sig'));
  await js("document.getElementById('ask').click()"); await wait(200);
  check('waiting shown', /^Waiting for the radio to accept/.test(await text('#access-text')), await text('#access-text'));
  check('demo operator prompt shown', !(await js("document.getElementById('operator').hidden")), true);
  await shot('waiting-light.png');
  await js("document.getElementById('op-accept').click()"); await wait(200);
  check('control shown', /You have control/.test(await text('#access-text')), await text('#access-text'));
  await js("document.getElementById('ch-read').click()"); await wait(1500);
  const row = (i, k) => `document.querySelector('#ch-table tr[data-i="${i}"]${k ? ' [data-k=' + k + ']' : ''}')`;
  check('channels read into the table', (await js("document.querySelectorAll('#ch-table tbody tr.used').length")) === 5, await text('#ch-why'));
  await js(`{ const e = ${row(0, 'name')}; e.value = 'Smoke'; e.dispatchEvent(new Event('change', { bubbles: true })); }`);
  check('an edit shows in the table', await js(`${row(0)}.classList.contains('changed') && document.getElementById('ch-write').textContent === 'Write 1 change'`), await text('#ch-why'));
  const name1 = await js(`${row(1, 'name')}.value`);
  await js(`${row(1, 'sel')}.click(); document.getElementById('ch-down').click()`); await wait(100);
  check('a move shows in the table', name1 !== '' && (await js(`${row(2, 'name')}.value`)) === name1 && await js(`${row(2)}.classList.contains('changed')`), [name1, await text('#ch-why')]);
  await js("document.getElementById('ch-write').click()"); await wait(100);
  check('the plan shows before anything is written', !(await js("document.getElementById('ch-plan').hidden")), await text('#ch-plan-text'));
  await js("document.getElementById('ch-plan-go').click()"); await wait(800);
  check('the plan writes the changes', /^Wrote 3 channels\./.test(await text('#ch-why')) && (await js("document.querySelectorAll('#ch-table tbody tr.changed').length")) === 0, await text('#ch-why'));
  check('no console errors after the channels', problems.length === 0, problems);
  await js('document.activeElement.blur()'); // the click left focus on the button, where Space would press it
  await js("document.getElementById('set-read').click()");
  for (let i = 0; i < 25 && (await js("document.querySelectorAll('#set-tree tr[data-item]').length")) < 27; i++) await wait(200);
  check('the radio\'s menu reads into the Settings view', (await js("document.querySelectorAll('#set-tree tr[data-item]').length")) === 28, await text('#set-why'));
  await js(`document.querySelector('#set-tree tr[data-item="11"] [data-act=up]').click(); document.activeElement.blur()`); await wait(300);
  check('a step shows the value as the radio stores it', (await js(`document.querySelector('#set-tree tr[data-item="11"] [data-k=text]').textContent`)) === '51%', await text('#set-why'));
  await js(`document.querySelector('#pn-keys [data-key=BW]').click(); document.activeElement.blur()`); await wait(300);
  check('a front panel key reaches the radio', /^Pressed BW/.test(await text('#pn-why')), await text('#pn-why'));
  check('the FT8 panel shows for the demo radio', (await js("document.getElementById('ft8').hidden")) === false, await js("typeof window.OprotoFt8 + ' ' + Object.keys(window.pmrViews || {}) + ' ' + String(window.pmrViews && window.pmrViews.connected).slice(0, 80)"));
  await js("const m = document.getElementById('ft8-mode'); m.value = '2'; m.dispatchEvent(new Event('change'))"); await wait(300);
  await js("document.getElementById('ft8-clock').click(); document.activeElement.blur()"); await wait(300);
  const ft8Rows = () => js("document.querySelectorAll('#ft8-table tbody tr').length");
  for (let i = 0; i < 50 && (await ft8Rows()) < 3; i++) await wait(200); // one FT4 slot: up to 7.5 s
  check('FT4 decodes from the demo show in the FT8 panel', (await ft8Rows()) >= 3, [await text('#ft8-why'), await text('#ft8-state')]);
  check('the JS8 panel shows for the demo radio', (await js("document.getElementById('js8').hidden")) === false, '');
  await js("document.getElementById('js8-mode').value = '3'; document.getElementById('js8-set').click(); document.activeElement.blur()"); await wait(300);
  const js8Rows = () => js("document.querySelectorAll('#js8-frames tbody td.num').length + ' ' + document.querySelectorAll('#js8-msgs tbody td.utc').length");
  for (let i = 0; i < 60 && (await js8Rows()).split(' ').some(n => +n < 1); i++) await wait(200); // one Turbo slot: up to 6 s
  check('JS8 Turbo frames and a message from the demo show in the JS8 panel', (await js8Rows()).split(' ').every(n => +n >= 1), [await js8Rows(), await text('#js8-why'), await text('#js8-state')]);
  await key('keyDown', 'ArrowUp', 'ArrowUp', 38); await key('keyUp', 'ArrowUp', 'ArrowUp', 38); await wait(200);
  check('arrow up tunes 1 kHz', (await js("document.getElementById('freq').value")) === '14.075.000', await js("document.getElementById('freq').value"));
  await js("document.getElementById('cw-text').value = 'cq'; document.getElementById('cw-form').requestSubmit(); document.activeElement.blur()");
  for (let i = 0; i < 20 && !/^CQ/.test(await text('#cw-rx')); i++) await wait(200); // about 0.9 s at 20 wpm, longer on a busy machine
  check('CW sent goes to the demo keyer and its text comes back', /^CQ/.test(await text('#cw-rx')), [await text('#cw-rx'), await text('#cw-why')]);
  const box = await js("JSON.stringify(document.getElementById('ptt').getBoundingClientRect())").then(JSON.parse);
  const x = box.x + box.width / 2, y = box.y + box.height / 2;
  await cdp('Input.dispatchMouseEvent', { type: 'mousePressed', x, y, button: 'left', buttons: 1, clickCount: 1 }); await wait(1600);
  check('mouse hold transmits past the 1 s keep-alive', /^Transmitting/.test(await text('#ptt')), await text('#ptt-why'));
  check('forward power while keyed', (await text('#m-fwd')) === '5.0 W', await text('#m-fwd'));
  await shot('transmitting-light.png');
  await cdp('Input.dispatchMouseEvent', { type: 'mouseReleased', x, y, button: 'left', buttons: 0, clickCount: 1 }); await wait(300);
  check('release stops', (await text('#ptt')) === 'Hold to transmit' && /^Not transmitting/.test(await text('#ptt-why')), await text('#ptt-why'));
  await js('document.body.focus()');
  await key('keyDown', ' ', 'Space', 32); await wait(500);
  check('Space held transmits', /^Transmitting/.test(await text('#ptt')), await text('#ptt-why'));
  await key('keyUp', ' ', 'Space', 32); await wait(300);
  check('Space released stops', (await text('#ptt')) === 'Hold to transmit', await text('#ptt'));
  await key('keyDown', ' ', 'Space', 32); await wait(400);
  await js("window.dispatchEvent(new Event('blur'))"); await wait(300);
  check('leaving the window stops', (await text('#ptt')) === 'Hold to transmit', await text('#ptt'));
  await key('keyUp', ' ', 'Space', 32);
  await scheme('dark'); await wait(300); await shot('control-dark.png');
  await metrics(390, true); await wait(600); await shot('phone-dark.png');
  await scheme('light'); await wait(300); await shot('phone-light.png');
  await js("document.getElementById('disconnect').click()"); await wait(300);
  check('disconnect', (await text('#status')) === 'Disconnected.', await text('#status'));
  check('no errors in the console', problems.length === 0, problems);
  await cdp('Browser.close').catch(() => {});
  ws.close();
})().catch(e => { failed++; console.log('FAIL ' + e.message); }).finally(async () => {
  await wait(500);
  if (ch.exitCode === null) ch.kill();
  console.log(failed ? failed + ' failed' : 'all passed');
  process.exitCode = failed ? 1 : 0;
});
