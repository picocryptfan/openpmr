// Opens web/index.html from disk in headless Chromium, runs the demo radio through the page
// (connect, ask, accept, tune, hold PTT by mouse and by Space, let go on blur), prints each check,
// and saves screenshots. Waits poll the page (until); fixed waits only where noted. Gives up after 120 s and kills Chromium's whole process group on every exit. Usage: node tools/web-smoke.js OUTDIR [chromium]
'use strict';
const { spawn } = require('node:child_process');
const fs = require('node:fs');
const path = require('node:path');
const out = path.resolve(process.argv[2] || path.join(__dirname, '..', 'build', 'web-smoke')); // never the repository root
const browser = process.argv[3] || 'chromium';
const page = 'file://' + path.resolve(__dirname, '../web/index.html');
// The rows the demo radio lists: web/settings-table.js (made from settings.c by tools/settings-table.js), then the
// demo's UHSDR tree; a group is not a row
const SETTINGS_ROWS = new (require('../web/demo.js').DemoRadio)().menuList().filter(i => i.kind !== 0).length;
fs.mkdirSync(out, { recursive: true });
const ch = spawn(browser, ['--headless=new', '--disable-gpu', '--no-first-run', '--no-default-browser-check',
  '--user-data-dir=' + path.join(out, 'profile'), '--remote-debugging-port=0', 'about:blank'], { stdio: ['ignore', 'ignore', 'pipe'], detached: true }); // its own process group, so the whole group can be killed
const wait = ms => new Promise(r => setTimeout(r, ms));
let failed = 0;
const CAP_S = 120;
let killed = false;
const killBrowser = () => { if (killed) return; killed = true; try { process.kill(-ch.pid, 'SIGKILL'); } catch (e) { try { ch.kill('SIGKILL'); } catch (e2) {} } };
process.on('exit', killBrowser);
for (const sig of ['SIGINT', 'SIGTERM', 'SIGHUP']) process.on(sig, () => { killBrowser(); console.log('FAIL got ' + sig); process.exit(1); });
const capTimer = setTimeout(() => { killBrowser(); console.log('FAIL gave up after ' + CAP_S + ' s'); console.log('1 failed'); process.exit(1); }, CAP_S * 1000);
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
  // Polls a page expression every 100 ms until it is truthy; after ms (default 10 s) returns the last value, so the check that follows fails with what it saw.
  const until = async (expr, ms) => { const end = Date.now() + (ms || 10000); let v; for (;;) { v = await js(expr); if (v || Date.now() >= end) return v; await wait(100); } };
  const text = sel => js(`document.querySelector(${JSON.stringify(sel)}).textContent`);
  const shot = async name => fs.writeFileSync(path.join(out, name), Buffer.from((await cdp('Page.captureScreenshot', { captureBeyondViewport: true })).result.data, 'base64'));
  const metrics = (width, mobile) => cdp('Emulation.setDeviceMetricsOverride', { width, height: mobile ? 900 : 1150, deviceScaleFactor: 1, mobile });
  const scheme = v => cdp('Emulation.setEmulatedMedia', { features: [{ name: 'prefers-color-scheme', value: v }] });
  const key = async (type, k, code, kc) => cdp('Input.dispatchKeyEvent', { type, key: k, code, windowsVirtualKeyCode: kc, text: type === 'keyDown' && k === ' ' ? ' ' : undefined });

  await cdp('Runtime.enable'); await cdp('Page.enable'); await cdp('Log.enable');
  await metrics(1100, false); await scheme('light');
  await cdp('Page.navigate', { url: page }); await until("document.readyState === 'complete' && document.getElementById('status').textContent === 'Not connected.'");
  check('page loads with "Not connected."', (await text('#status')) === 'Not connected.', await text('#status'));
  check('mode list shut before connecting, and says how to start the demo', (await js("document.getElementById('mode').disabled")) && /Try the demo/.test(await text('#mode-why')), await js("document.getElementById('mode-why')?.textContent"));
  await js("document.getElementById('demo').click()"); await until("/Connected to the demo radio/.test(document.getElementById('status').textContent) && document.getElementById('freq').value === '14.074.000' && /dBm$/.test(document.getElementById('m-sig').textContent)");
  check('demo connects', /Connected to the demo radio/.test(await text('#status')), await text('#status'));
  await until("/You have control/.test(document.getElementById('access-text').textContent)");
  check('the demo starts with control: the mode list is open at once', /You have control/.test(await text('#access-text')) && !(await js("document.getElementById('mode').disabled")), [await text('#access-text'), await text('#mode-why')]);
  await js("document.getElementById('op-takeback').click()"); await until("/^Listen only/.test(document.getElementById('access-text').textContent)");   // taken back on the demo radio's screen, so listen-only, the ask and the accept run below
  check('listen-only shown', /^Listen only/.test(await text('#access-text')), await text('#access-text'));
  check('PTT disabled while listen-only', await js("document.getElementById('ptt').disabled"), false);
  check('frequency shown', (await js("document.getElementById('freq').value")) === '14.074.000', await js("document.getElementById('freq').value"));
  check('meters stream', /dBm$/.test(await text('#m-sig')), await text('#m-sig'));
  check('listen-only: mode list says to ask for control', /Ask for control/.test(await text('#mode-why')), await js("document.getElementById('mode-why')?.textContent"));
  const modeWas = await js("document.getElementById('mode').value");   // a pick refused while listen-only: the list shows the radio's mode again
  await js("{ const m = document.getElementById('mode'); m.value = '4'; m.dispatchEvent(new Event('change')); }");
  check('listen-only: a refused mode pick goes back to the radio\'s mode', (await js("document.getElementById('mode').value")) === modeWas, await js("document.getElementById('mode').value"));
  await js("document.getElementById('ask').click()"); await until("/^Waiting for the radio to accept/.test(document.getElementById('access-text').textContent)");
  check('waiting shown', /^Waiting for the radio to accept/.test(await text('#access-text')), await text('#access-text'));
  check('demo operator prompt shown', !(await js("document.getElementById('operator').hidden")), true);
  await shot('waiting-light.png');
  await js("document.getElementById('op-accept').click()"); await until("/You have control/.test(document.getElementById('access-text').textContent)");
  check('control shown', /You have control/.test(await text('#access-text')), await text('#access-text'));
  check('control: mode list open, no line beside it', !(await js("document.getElementById('mode').disabled")) && (await text('#mode-why')) === '', await text('#mode-why'));
  { // app-mode-demo: picking a mode moves the demo radio's mode, and the page shows it (FM: no sideband), then back
    const pickMode = v => js("{ const m = document.getElementById('mode'); m.value = '" + v + "'; m.dispatchEvent(new Event('change')); }");
    await pickMode(4); await until("document.getElementById('sb-mode').textContent === 'FM' && document.getElementById('sideband').value === ''");
    check('mode pick FM: the radio moves to FM and the strip shows it', (await text('#sb-mode')) === 'FM' && (await js("document.getElementById('mode').value")) === '4', await text('#sb-mode'));
    await pickMode(7); await until("document.getElementById('sb-mode').textContent === 'FT8 USB'");
    check('mode pick FT8: back on FT8, USB', (await text('#sb-mode')) === 'FT8 USB', await text('#sb-mode'));
  }
  await js("document.getElementById('ch-read').click()"); await until("document.querySelectorAll('#ch-table tbody tr.used').length === 5");
  const row = (i, k) => `document.querySelector('#ch-table tr[data-i="${i}"]${k ? ' [data-k=' + k + ']' : ''}')`;
  check('channels read into the table', (await js("document.querySelectorAll('#ch-table tbody tr.used').length")) === 5, await text('#ch-why'));
  await js(`{ const e = ${row(0, 'name')}; e.value = 'Smoke'; e.dispatchEvent(new Event('change', { bubbles: true })); }`);
  check('an edit shows in the table', await js(`${row(0)}.classList.contains('changed') && document.getElementById('ch-write').textContent === 'Write 1 change'`), await text('#ch-why'));
  const name1 = await js(`${row(1, 'name')}.value`);
  await js(`${row(1, 'sel')}.click(); document.getElementById('ch-down').click()`); await until(`${row(2)}.classList.contains('changed')`);
  check('a move shows in the table', name1 !== '' && (await js(`${row(2, 'name')}.value`)) === name1 && await js(`${row(2)}.classList.contains('changed')`), [name1, await text('#ch-why')]);
  await js("document.getElementById('ch-write').click()"); await until("!document.getElementById('ch-plan').hidden");
  check('the plan shows before anything is written', !(await js("document.getElementById('ch-plan').hidden")), await text('#ch-plan-text'));
  await js("document.getElementById('ch-plan-go').click()"); await until("/^Wrote 3 channels\\./.test(document.getElementById('ch-why').textContent)");
  check('the plan writes the changes', /^Wrote 3 channels\./.test(await text('#ch-why')) && (await js("document.querySelectorAll('#ch-table tbody tr.changed').length")) === 0, await text('#ch-why'));
  check('no console errors after the channels', problems.length === 0, problems);
  await js('document.activeElement.blur()'); // the click left focus on the button, where Space would press it
  await js("document.getElementById('set-read').click()");
  await until("/^Read \\d+ settings/.test(document.getElementById('set-why').textContent)");
  {   // one row for each of the demo menu's settings (each not a group), counted from the demo's own menu in the page and in Node (SETTINGS_ROWS)
    const rows = await js("document.querySelectorAll('#set-tree tr[data-item]').length"), want = await js('new OprotoDemo.DemoRadio().menuList().filter(m => m.kind !== 0).length');
    check('the radio\'s menu reads into the Settings view', want > 0 && rows === want && rows === SETTINGS_ROWS, [rows, want, SETTINGS_ROWS, await text('#set-why')]);
  }
  await js(`document.querySelector('#set-tree tr[data-item="11"] [data-act=up]').click(); document.activeElement.blur()`); await until(`document.querySelector('#set-tree tr[data-item="11"] [data-k=text]').textContent === '51%'`);
  check('a step shows the value as the radio stores it', (await js(`document.querySelector('#set-tree tr[data-item="11"] [data-k=text]').textContent`)) === '51%', await text('#set-why'));
  // off a phone the keys are drawn around the screen (#face), on a phone in the Front panel view (#pn-keys)
  await js(`document.querySelector('#pn-keys [data-key=BW], #face [data-key=BW]').click(); document.activeElement.blur()`); await until("/^Pressed BW/.test(document.getElementById('pn-why').textContent)");
  check('a front panel key reaches the radio', /^Pressed BW/.test(await text('#pn-why')), await text('#pn-why'));
  // preamp-row: B brings RF gain to 48 and the page shows the radio's own answer
  await js(`(() => { const g = document.getElementById('rx-rfg'); g.value = 80; g.onchange({ target: g }); })()`); await until("document.getElementById('rx-rfg-v').textContent === '80'");
  await js(`(() => { const p = document.getElementById('rx-pre'); p.value = '1'; p.onchange({ target: p }); })()`); await until("document.getElementById('rx-rfg-v').textContent === '48'");
  check('Preamp B set in the Receive view brings RF gain to 48', (await js("document.getElementById('rx-pre').value + ' ' + document.getElementById('rx-rfg').value + ' ' + document.getElementById('rx-pre-lab').hidden")) === '1 48 false', await text('#rx-rfg-v'));
  await js(`document.querySelector('#pn-keys [data-key=NR], #face [data-key=NR]').click()`); await until("document.getElementById('dsp-nr').checked");
  check('the front panel\'s NR key turns NR on, and the DSP panel shows it', (await js("document.getElementById('dsp-nr').checked")) === true && /^NR on/.test(await text('#pn-why')), await text('#pn-why'));
  await js(`document.querySelector('#pn-keys [data-key=NR], #face [data-key=NR]').click(); document.activeElement.blur()`); await until("!document.getElementById('dsp-nr').checked");
  check('the FT8 panel shows for the demo radio', (await js("document.getElementById('ft8').hidden")) === false, await js("typeof window.OprotoFt8 + ' ' + Object.keys(window.pmrViews || {}) + ' ' + String(window.pmrViews && window.pmrViews.connected).slice(0, 80)"));
  await js("const m = document.getElementById('ft8-mode'); m.value = '2'; m.dispatchEvent(new Event('change'))");
  await js("document.getElementById('ft8-clock').click(); document.activeElement.blur()");
  const ft8Rows = () => js("document.querySelectorAll('#ft8-act .dec').length");
  await until("document.querySelectorAll('#ft8-act .dec').length >= 3", 20000); // one FT4 slot: up to 7.5 s
  check('FT4 decodes from the demo show in the FT8 panel', (await ft8Rows()) >= 3, [await text('#ft8-why'), await text('#ft8-state')]);
  check('the JS8 panel shows for the demo radio', (await js("document.getElementById('js8').hidden")) === false, '');
  await js("document.getElementById('js8-mode').value = '3'; document.getElementById('js8-set').click(); document.activeElement.blur()");
  const js8Rows = () => js("document.querySelectorAll('#js8-frames tbody td.num').length + ' ' + document.querySelectorAll('#js8-traffic li.tm').length");
  await until("document.querySelectorAll('#js8-frames tbody td.num').length >= 1 && document.querySelectorAll('#js8-traffic li.tm').length >= 1", 20000); // one Turbo slot: up to 6 s
  check('JS8 Turbo frames and a message from the demo show in the JS8 panel', (await js8Rows()).split(' ').every(n => +n >= 1), [await js8Rows(), await text('#js8-why'), await text('#js8-state')]);
  await key('keyDown', 'ArrowUp', 'ArrowUp', 38); await key('keyUp', 'ArrowUp', 'ArrowUp', 38); await until("document.getElementById('freq').value === '14.075.000'");
  check('arrow up tunes 1 kHz', (await js("document.getElementById('freq').value")) === '14.075.000', await js("document.getElementById('freq').value"));
  await js("document.getElementById('cw-text').value = 'cq'; document.getElementById('cw-form').requestSubmit(); document.activeElement.blur()");
  await until("/^CQ/.test(document.getElementById('cw-rx').textContent)"); // about 0.9 s at 20 wpm, longer on a busy machine
  check('CW sent goes to the demo keyer and its text comes back', /^CQ/.test(await text('#cw-rx')), [await text('#cw-rx'), await text('#cw-why')]);
  // "CQ" comes back as the demo keyer starts the Q, with the word's space still to key: until that ends the button reads
  // "Sending CW. Stop", and a press there is the one stop (nav-stop), not a key-up
  await until("document.getElementById('ptt').textContent === 'Hold to transmit'");
  check('the CW send ends and the button is idle again', (await text('#ptt')) === 'Hold to transmit', [await text('#ptt'), await text('#cw-queue')]);
  const box = await js("JSON.stringify(document.getElementById('ptt').getBoundingClientRect())").then(JSON.parse);
  const x = box.x + box.width / 2, y = box.y + box.height / 2;
  await cdp('Input.dispatchMouseEvent', { type: 'mousePressed', x, y, button: 'left', buttons: 1, clickCount: 1 }); await until("/^Transmitting/.test(document.getElementById('ptt').textContent)"); await wait(1600); // kept: the check is that PTT survives 1.6 s of wall time, so there is nothing to poll
  check('mouse hold transmits past the 1 s keep-alive', /^Transmitting/.test(await text('#ptt')), await text('#ptt-why'));
  check('forward power while keyed', (await text('#m-fwd')) === '5.0 W', await text('#m-fwd'));
  await shot('transmitting-light.png');
  await cdp('Input.dispatchMouseEvent', { type: 'mouseReleased', x, y, button: 'left', buttons: 0, clickCount: 1 }); await until("document.getElementById('ptt').textContent === 'Hold to transmit' && /^Not transmitting/.test(document.getElementById('ptt-why').textContent)");
  check('release stops', (await text('#ptt')) === 'Hold to transmit' && /^Not transmitting/.test(await text('#ptt-why')), await text('#ptt-why'));
  await js('document.body.focus()');
  await key('keyDown', ' ', 'Space', 32); await until("/^Transmitting/.test(document.getElementById('ptt').textContent)");
  check('Space held transmits', /^Transmitting/.test(await text('#ptt')), await text('#ptt-why'));
  await key('keyUp', ' ', 'Space', 32); await until("document.getElementById('ptt').textContent === 'Hold to transmit'");
  check('Space released stops', (await text('#ptt')) === 'Hold to transmit', await text('#ptt'));
  await key('keyDown', ' ', 'Space', 32); await until("/^Transmitting/.test(document.getElementById('ptt').textContent)");
  await js("window.dispatchEvent(new Event('blur'))"); await until("document.getElementById('ptt').textContent === 'Hold to transmit'");
  check('leaving the window stops', (await text('#ptt')) === 'Hold to transmit', await text('#ptt'));
  await key('keyUp', ' ', 'Space', 32);
  // app-small: the Receive panel, one control to a row with nothing over its name or value; the WSPR view, idle until a press
  const lines = `(() => { const r = e => e.getBoundingClientRect(), rows = [...document.querySelectorAll('#rxctl .lab')].filter(e => !e.hidden);
    const kids = l => [...l.children].map(r).sort((a, b) => a.left - b.left);
    return rows.length >= 3 && rows.every((l, i) => (!i || r(l).top >= r(rows[i - 1]).bottom) && kids(l).every((k, j, all) => k.right <= innerWidth && (!j || k.left >= all[j - 1].right))
      && kids(l)[0].left >= r(l).left + 60); })()`;
  await js("location.hash = '#operate/receive'"); await until("!document.querySelector('.view[data-view=\"operate/receive\"]').hidden");
  for (const w of [1280, 1024, 390]) { await metrics(w, w < 500); await until('innerWidth === ' + w); check('Receive panel at ' + w + ' px: one control to a row', await until(lines, 3000), await js("document.getElementById('rxctl').innerText")); }
  await metrics(1100, false); await until('innerWidth === 1100');
  await js("location.hash = '#digital/wspr'"); await until("!document.getElementById('wspr').hidden && document.getElementById('wspr').getClientRects().length");
  check('WSPR view: shown, the beacon off, Start shut with why', (await js("document.getElementById('wspr-start').disabled")) && (await text('#wspr-run')) === 'Beacon off.' && (await text('#wspr-why')) !== '', await text('#wspr'));
  // The page's own question (ask.js), with the longest words the page has: whole in the window at each width, read out as
  // one, Cancel focused, no key to the page behind it, and only the named button a yes
  await cdp('Accessibility.enable');
  const askLong = "window.askGot = null; pmrAsk(PmrSerial.stockAsk(new Uint8Array(8), true, true), 'Erase and write the stock firmware').then(r => { window.askGot = r; })";
  const inside = "(() => { const w = innerWidth, h = innerHeight, ok = r => r.width > 0 && r.left >= 0 && r.top >= 0 && r.right <= w + 0.5 && r.bottom <= h + 0.5; const d = document.getElementById('question'); return d.open && ok(d.getBoundingClientRect()) && d.scrollWidth <= d.clientWidth && [...d.querySelectorAll('button')].every(b => ok(b.getBoundingClientRect())) && document.getElementById('ask-words').clientHeight >= 48; })()";
  for (const [w, h] of [[390, 844], [390, 480], [768, 1024], [1024, 768], [1280, 800]]) {
    await cdp('Emulation.setDeviceMetricsOverride', { width: w, height: h, deviceScaleFactor: 1, mobile: w < 700 }); await until('innerWidth === ' + w);
    await js(askLong); await wait(100);
    check('question at ' + w + ' x ' + h + ': whole in the window', await js(inside), await js("JSON.stringify([document.getElementById('question').getBoundingClientRect(), innerWidth, innerHeight])"));
    if (h !== 480) fs.writeFileSync(path.join(out, 'ask-' + w + '.png'), Buffer.from((await cdp('Page.captureScreenshot')).result.data, 'base64'));
    await js("document.getElementById('ask-no').click()"); await until('window.askGot !== null');
    check('question at ' + w + ' x ' + h + ': Cancel is a no', (await js('window.askGot')) === false, await js('window.askGot'));
  }
  await metrics(1100, false); await until('innerWidth === 1100');
  await js(askLong); await wait(100);
  check('question: Cancel has the focus', (await js('document.activeElement.id')) === 'ask-no', await js('document.activeElement.id'));
  const ax = ((await cdp('Accessibility.getFullAXTree')).result || { nodes: [] }).nodes.find(n => n.role && n.role.value === 'alertdialog');
  check('question: a screen reader gets its name and words', !!ax && ax.name.value === 'Erase and write the stock firmware?' && /^Write the stock firmware to the radio\?/.test((ax.description || {}).value), ax);
  await js('document.activeElement.blur()');
  await key('keyDown', ' ', 'Space', 32); await wait(100);
  check('question: Space behind it keys nothing', (await js("document.getElementById('ptt').getAttribute('aria-pressed')")) !== 'true' && (await js("document.getElementById('question').open")) && (await js('document.activeElement.id')) === 'ask-no', await js("document.getElementById('ptt').outerHTML"));
  await key('keyUp', ' ', 'Space', 32);
  const askHash = await js('location.hash');
  await key('keyDown', 'Escape', 'Escape', 27); await key('keyUp', 'Escape', 'Escape', 27); await until('window.askGot !== null');
  check('question: Escape is a no, and the view stays', (await js('window.askGot')) === false && (await js('location.hash')) === askHash && !(await js("document.getElementById('question').open")), [await js('window.askGot'), await js('location.hash')]);
  await js(askLong); await wait(500); await js("document.querySelector('#ask-yes button').click()"); await until('window.askGot !== null');
  check('question: the named button is the yes', (await js('window.askGot')) === true, await js('window.askGot'));
  await js("location.hash = '#operate/receive'"); await until("!document.querySelector('.view[data-view=\"operate/receive\"]').hidden");
  await scheme('dark'); await until("matchMedia('(prefers-color-scheme: dark)').matches"); await shot('control-dark.png');
  await metrics(390, true); await until("innerWidth === 390"); await wait(200); await shot('phone-dark.png');
  await scheme('light'); await until("matchMedia('(prefers-color-scheme: light)').matches"); await wait(200); await shot('phone-light.png');
  await js("document.getElementById('disconnect').click()"); await until("document.getElementById('status').textContent === 'Disconnected.'");
  check('disconnect', (await text('#status')) === 'Disconnected.', await text('#status'));
  // The update flow with no radio: one step shown, its button shut with a reason, the next step only once asked for.
  await js("document.getElementById('dfu-start').click()"); await until("!document.getElementById('dfu-flow').hidden || document.getElementById('dfu-start').disabled");
  if (await js("!navigator.usb")) check('update: no WebUSB, Update the radio shut with a reason', /Chrome or Edge/.test(await text('#dfu-start-why')), await text('#dfu-start-why'));
  else {
    check('update: step 1 shown', (await js("document.querySelector('#dfu-steps li.now').dataset.step")) === 'restart', await js("document.querySelector('#dfu-steps').innerHTML"));
    check('update: restart shut, with why', (await js("document.getElementById('dfu-ask').disabled")) && /Connect the radio first/.test(await text('#dfu-off')), await text('#dfu-off'));
    check('update: no firmware from disk, said plainly', /Use another file/.test(await text('#dfu-fw')), await text('#dfu-fw'));
    await js("document.getElementById('dfu-skip').click()"); await until("!document.getElementById('dfu-connect').hidden");
    check('update: step 2 after "in the updater already"', (await js("document.getElementById('dfu-connect').disabled")) === false, await text('#dfu-off'));
    check('update: write shut until connected', /Connect to the updater first/.test(await js("document.getElementById('dfu-write').title")), await js("document.getElementById('dfu-write').title"));
    await js("document.getElementById('dfu-leave').click()"); await until("document.getElementById('dfu-flow').hidden");
    check('update: leave closes the flow', await js("document.getElementById('dfu-flow').hidden"), false);
  }
  check('no errors in the console', problems.length === 0, problems);
  await cdp('Browser.close').catch(() => {});
  ws.close();
})().catch(e => { failed++; console.log('FAIL ' + e.message); }).finally(async () => {
  clearTimeout(capTimer);
  await wait(300);
  killBrowser();
  console.log(failed ? failed + ' failed' : 'all passed');
  process.exitCode = failed ? 1 : 0;
});
