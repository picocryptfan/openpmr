// Renders docs/screen-mockup.html's main view at the panel's 320x240 to PNGs in headless
// Chromium, one per scene, for comparison with panelsim's. The page's state object S is
// set per scene in a copy of the page. Usage: timeout 120 node tools/mockup-shot.js OUTDIR [chromium]
'use strict';
const { spawn } = require('node:child_process');
const fs = require('node:fs');
const path = require('node:path');
const out = path.resolve(process.argv[2] || path.join(__dirname, '..', 'build', 'panelsim'));
const browser = process.argv[3] || 'chromium';
const src = fs.readFileSync(path.join(__dirname, '../docs/screen-mockup.html'), 'utf8');
const END = 'last:performance.now()};';
const SCENES = {
  mockup_main: {}, mockup_lsb: { mode: 0 }, mockup_fm: { mode: 4, filt: 0 },
  mockup_strong: { strong: true }, mockup_split: { split: true }, mockup_spec: { disp: 1 }, mockup_wf: { disp: 2 },
  mockup_apps: { view: 'apps' }, mockup_set: { view: 'set' }, mockup_links: { view: 'links' }, mockup_keys: { view: 'keys' }, mockup_keysentry: { view: 'keys', keys: { sel: 0, page: 'entry', slots: [null, null, null, null], net: 'TESTNET', pass: 6, ch: 'k', prog: 0, id: '3F2A' } }, mockup_keysmake: { view: 'keys', keys: { sel: 0, page: 'making', slots: [null, null, null, null], net: 'TESTNET', pass: 0, ch: '', prog: 0.42, id: '3F2A' } }, mockup_vswr: { view: 'swr' },
  mockup_linked: { view: 'linked' }, mockup_text: { view: 'dec', home: 'dec', mode: 2 }, mockup_ft8: { view: 'ft8', home: 'ft8', mode: 9 },
  mockup_wspr: { view: 'wspr', home: 'wspr', mode: 10, f: [10138700, 10138700], ws: { top: 0, full: false } },
  mockup_wsprfull: { view: 'wspr', home: 'wspr', mode: 10, f: [10138700, 10138700], ws: { top: 2, full: true } },
  mockup_js8: { view: 'js8', home: 'js8', mode: 11, f: [14078000, 14076000] },
  mockup_js8tx: { view: 'js8', home: 'js8', mode: 11, f: [14078000, 14076000], js8: { sel: 0, sort: 0, sub: 0, tx: { fr: 2, n: 3, t: 'Q2DEF SNR -12 TNX FER CALL' } } },
  mockup_js8auto: { view: 'js8', home: 'js8', mode: 11, f: [14078000, 14076000], js8: { sel: 0, sort: 0, sub: 0, tx: { fr: 2, n: 3, t: 'Q2DEF SNR -12 TNX FER CALL', auto: true } } },
  mockup_fdv: { view: 'fdv', home: 'fdv', mode: 6, f: [14236000, 14236000], fdv: { sub: 1, nosync: false, tx: false, scroll: 0 } },
  mockup_fdvns: { view: 'fdv', home: 'fdv', mode: 6, f: [14236000, 14236000], fdv: { sub: 1, nosync: true, tx: false, scroll: 0 } },
  mockup_fdvtx: { view: 'fdv', home: 'fdv', mode: 6, f: [14236000, 14236000], fdv: { sub: 1, nosync: false, tx: true, scroll: 0 } },
  mockup_fdvset: { mode: 6, popup: { id: 'MFDV', row: 0 } },
  mockup_modes: { popup: { id: 'modes', row: 1 } },
  mockup_modesdigi: { mode: 5, popup: { id: 'modes', row: 11 } },
  mockup_digipage: { mode: 5, popup: { id: 'MDIGI', row: 0 } },
  mockup_digimain: { mode: 5 },
  mockup_startup: { view: 'boot' }, mockup_startfail: { view: 'boot', bootFail: true },
};
fs.mkdirSync(out, { recursive: true });
const prof = fs.mkdtempSync(path.join(out, 'profile-'));
const ch = spawn(browser, ['--headless=new', '--disable-gpu', '--no-first-run', '--no-default-browser-check',
  '--user-data-dir=' + prof, '--remote-debugging-port=0', 'about:blank'], { stdio: ['ignore', 'ignore', 'pipe'] });
const wait = ms => new Promise(r => setTimeout(r, ms));
const done = code => {   /* the profile goes once Chromium has exited */
  ch.once('exit', () => { fs.rmSync(prof, { recursive: true, force: true }); process.exit(code); });
  ch.kill();
};

(async () => {
  if (src.split(END).length !== 2) throw new Error('the state object S was not found');
  const port = await new Promise((resolve, reject) => {
    let err = '';
    ch.stderr.on('data', d => { err += d; const m = /DevTools listening on ws:\/\/[^:]+:(\d+)/.exec(err); if (m) resolve(m[1]); });
    setTimeout(() => reject(new Error('no DevTools port in 15 s')), 15000);
  });
  const page = (await (await fetch(`http://127.0.0.1:${port}/json/list`)).json()).find(t => t.type === 'page');
  const ws = new WebSocket(page.webSocketDebuggerUrl);
  await new Promise(r => { ws.onopen = r; });
  let id = 0;
  const pend = new Map();
  const errs = [];   /* script errors on the page: a page that throws can still paint a canvas */
  ws.onmessage = ev => { const m = JSON.parse(ev.data); if (m.id && pend.has(m.id)) { pend.get(m.id)(m); pend.delete(m.id); }
    if (m.method === 'Runtime.exceptionThrown') { const d = m.params.exceptionDetails; errs.push(((d.exception && d.exception.description) || d.text).split('\n')[0]); } };
  const send = (method, params = {}) => new Promise(r => { const i = ++id; pend.set(i, r); ws.send(JSON.stringify({ id: i, method, params })); });
  const evaluate = async expr => ((await send('Runtime.evaluate', { expression: expr, returnByValue: true })).result || {}).result || {};
  await send('Runtime.enable');
  let fails = 0;
  for (const [name, set] of Object.entries(SCENES)) {
    const extra = Object.entries(set).map(([k, v]) => `,${k}:${JSON.stringify(v)}`).join('');
    const file = path.join(out, name + '.html');
    fs.writeFileSync(file, src.replace(END, END.replace('}', extra + '}')));
    errs.length = 0;
    await send('Page.navigate', { url: 'file://' + file });
    await wait(3000);   /* the waterfall fills a few rows; the key labels show for 5 s after load */
    const png = (await evaluate(`(()=>{const c=document.getElementById('lcd'),d=document.createElement('canvas');d.width=320;d.height=240;
      d.getContext('2d').drawImage(c,0,0,320,240);return d.toDataURL('image/png')})()`)).value;
    const plex = (await evaluate(`[...document.fonts].some(f=>f.family.includes('IBM Plex Mono')&&f.status==='loaded')`)).value;
    fs.unlinkSync(file);
    if (!png || errs.length) { fails++; console.log('FAIL ' + name + (errs.length ? ': ' + errs[0] : '')); continue; }
    fs.writeFileSync(path.join(out, name + '.png'), Buffer.from(png.split(',')[1], 'base64'));
    console.log('ok   ' + path.join(out, name + '.png') + (plex ? '' : ' (IBM Plex Mono not loaded: fallback monospace)'));
  }
  ws.close();
  done(fails ? 1 : 0);
})().catch(e => { console.log('FAIL ' + e.message); done(1); });
