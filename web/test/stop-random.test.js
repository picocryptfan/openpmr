'use strict';
// After a Stop nothing asked for before it starts, and every send on the radio has its stop, whatever the order: the
// page's own scripts, with app.js's own PTT and CW parts, on a fake radio made from the firmware's glue and a fake clock,
// in some orders by name and in seeded random ones of presses, Stops, answers (apart or in one read), refusals, frames
// lost both ways, a slow radio, modes, control lost, given and asked, another link, and links dropped and made again.
// stop-takes-back.test.js has the page's side of each case by name. No radio, no browser.
const test = require('node:test');
const assert = require('node:assert/strict');
const fs = require('node:fs'), path = require('node:path'), vm = require('node:vm');
const read = f => fs.readFileSync(path.join(__dirname, '..', f), 'utf8');
const src = {}; const code = f => src[f] || (src[f] = new vm.Script(read(f), { filename: f }));
const cut = (t, a, b) => { const i = t.indexOf(a), j = t.indexOf(b, i); if (i < 0 || j < 0) throw new Error('app.js: ' + a); return t.slice(i, j); };
const app = read('app.js');
const APP = new vm.Script(`(function () {
  const O = window.Oproto, Cw = window.OprotoCw, PmrTxStop = window.PmrTxStop, $ = id => document.getElementById(id), CW_KEY = 'cw';
  const ui = new Proxy({}, { get: (t, k) => $(k) });
  let session = null, demo = null, state = null, ticker = null, txStateTimer = 0;
  const control = () => !!(session && session.connected && session.access === O.Access.CONTROL);
  const fmtHz = String; function startTicker() {}
  ${cut(app, 'let pttClient = false;', '  // Esc from any box')}
  ${cut(app, 'const cwDefaults =', "  // The presets (A-CALL's slots)")}
  window.app = {
    connect(s) {
      session = s; cwSender.radio(null);
      s.on('txstate', () => { clearTimeout(txStateTimer); txStateTimer = setTimeout(() => txHub.unkeyed(), 1000); txHub.keyed(); })
        .on('access', f => { if (f.access !== O.Access.CONTROL) { releasePtt(); cwStop(); } showPttButton(); })
        .on('ptt', showPtt)
        .on('starts', e => txHub.changed(e))
        .on('error', cwRefused)
        .on('textstate', f => { if (f.target === 1) { if (cwSender.radio(f, performance.now())) cwHalt(true); cwShowQueue(); } })
        .on('halt', () => cwHalt())
        .on('close', () => {
          txHub.lost(); for (const id of ['ptt', 'tune']) txHub.report(id, false); txHub.unkeyed();
          ui['ptt-why'].textContent = ''; window.pmrViews.closed(); showPttButton(); cwStop(); session = null;
        });
      cwSpeed(); return window.pmrViews.connected(s);
    },
    esc: oneStop, button() { if (stopFirst()) return true; pressPtt(); releasePtt(); return false; }, cw: cwQueue,
  };
})()`, { filename: 'app-part.js' });
const settle = async (n = 6) => { for (let i = 0; i < n; i++) await new Promise(r => setImmediate(r)); };

// A page, a clock and a radio of its own
function world() {
  let t = 1e6, ids = 0; const timers = new Map();
  const clock = { now: () => t, set: (f, ms, every) => { timers.set(++ids, { at: t + (ms || 0), f, every: every ? ms || 1 : 0 }); return ids; }, clear: id => timers.delete(id) };
  const advance = async ms => {
    const end = t + ms;
    for (;;) {
      let k = null, b = null; for (const [i, x] of timers) if (x.at <= end && (!b || x.at < b.at)) { k = i; b = x; }
      if (!b) break;
      t = Math.max(t, b.at); if (b.every) b.at = t + b.every; else timers.delete(k);
      b.f(); await settle(2);
    }
    t = end; await settle(2);
  };
  const stub = () => { const p = new Proxy(function () {}, { get: (q, k) => (k === Symbol.toPrimitive ? () => '' : k === 'then' ? undefined : k === Symbol.iterator ? function* () {} : p), set: () => true, apply: () => p }); return p; };
  const els = {};
  const el = id => {
    const o = { id, value: '', textContent: '', hidden: false, disabled: false, checked: false, type: '', dataset: {}, children: [], options: [], style: {}, handlers: {},
      classList: { toggle() {}, add() {}, remove() {}, contains: () => false }, addEventListener(e, f) { this.handlers[e] = f; } };
    return new Proxy(o, { get: (q, k) => (k in q ? q[k] : stub()) });
  };
  class D extends Date { constructor(...a) { if (a.length) super(...a); else super(t); } static now() { return t; } }
  const geo = [];
  const ctx = { console, TextEncoder, TextDecoder, Date: D, performance: { now: () => t }, localStorage: { getItem: () => null, setItem() {} },
    setTimeout: (f, ms) => clock.set(f, ms), clearTimeout: i => clock.clear(i), setInterval: (f, ms) => clock.set(f, ms, true), clearInterval: i => clock.clear(i),
    Option: class { constructor(text, value) { this.text = text; this.value = value; } }, createImageBitmap: async () => ({ width: 320, height: 256 }), Uint8ClampedArray,
    navigator: { geolocation: { getCurrentPosition: (ok, no) => clock.set(() => ok({ coords: { latitude: 1, longitude: 1, altitude: 0 } }), 3000) } } };
  ctx.window = ctx;
  ctx.document = { getElementById: id => (els[id] = els[id] || el(id)), createElement: () => el(''), querySelector: () => el(''), querySelectorAll: () => [], addEventListener() {} };
  const $ = ctx.document.getElementById;
  for (const [id, v] of [['nbems-call', 'X1DEMO'], ['nbems-name', 'test'], ['nbems-form', 'plaintext'], ['sstv-mode', '0'], ['olivia-pair', '0'], ['js8-hz', '1000'], ['ft8-hz', '1500'], ['ft8-parity', '0'],
    ['cw-call', 'X1DEMO'], ['cw-grid', 'FN74'], ['cw-nr', '1'], ['cw-wpm', '20'], ['cw-eff', '0'], ['cw-tone', '600'], ['sat-down', '145.9'], ['sat-up', '435.1'], ['sat-pick', '0']]) $(id).value = v;
  $('sat-here').checked = true; $('sstv-file').files = [{}];
  $('sstv-tx').getContext = () => ({ fillRect() {}, drawImage() {}, getImageData: (x, y, w, h) => ({ data: new Uint8ClampedArray(w * h * 4) }) });
  vm.createContext(ctx);
  for (const f of ['oproto.js', 'link.js', 'cw.js', 'ft8.js', 'js8.js', 'spots.js', 'memories.js', 'channels.js', 'settings-table.js', 'settings.js', 'sstv.js', 'decoders.js', 'olivia.js', 'nbems.js', 'sat.js', 'txstop.js', 'dash-line.js',
    'ft8-ui.js', 'js8-ui.js', 'sstv-ui.js', 'decoders-ui.js', 'olivia-ui.js', 'nbems-ui.js', 'sat-ui.js', 'cw-ui.js']) code(f).runInContext(ctx);
  APP.runInContext(ctx);
  $('nbems-call').value = 'X1DEMO'; $('nbems-fields').handlers.input();
  const O = ctx.Oproto, T = O.T;
  const w = { ctx, $, O, T, clock, advance, settle, hub: ctx.pmrTxStop, log: [], op: 0, reqs: [], app: ctx.app };

  // --- the fake radio ---
  // From the firmware's glue (pmr171_oproto_glue.c, pmr171_cwtext_glue.c, pmr171_olivia_glue.c, pmr171_dec_glue.c): one
  // mode at a time and its refusals, one sender on the air, text that takes its time with its end mark and its tail, the
  // push after a clear that dropped text, TX_STATE every 200 ms while keyed, a second link, A-CALL, the beacons, VOX.
  // Frames get lost both ways; a slow radio (deafTill) then reads all that waits in one pass. S: the sends it holds.
  const R = w.radio = { mode: 'psk', S: {}, tx: null, ids: 0, inbox: [], out: [], values: {}, control: true, screen: false, refuse: 0, lose: 0, loseIn: 0, deafTill: 0 };
  const startIs = (type, f) => type === T.FT8_SEND ? f.action !== 0 && 'ft8' : type === T.JS8_SEND ? (f.action === 4 ? f.value !== 0 && 'auto' : f.action !== 0 && 'js8')
    : type === T.SSTV_SEND ? f.action !== 0 && 'sstv' : type === T.TEXT_SEND ? f.flags & 1 && String(f.target)
      : type === T.SET_VALUE ? (f.item === 0x101F && f.value && 'beacon') || (f.item === 0x4220 && f.value && 'aprs') || (f.item === 0x41FA && f.value && 'vox')
        : type === T.SET_STEP ? f.steps > 0 && ((f.item === 0x101F && 'beacon') || (f.item === 0x4220 && 'aprs')) : type === T.KEY ? f.action === 0 && f.key >= 1 && f.key <= 8 && 'acall' : type === T.SAT_CTL ? f.action && 'sat' : false;
  const stopIs = (type, f) => type === T.FT8_SEND ? f.action === 0 && 'ft8' : type === T.JS8_SEND ? (f.action === 4 ? f.value === 0 && 'auto' : f.action === 0 && 'js8') : type === T.SSTV_SEND ? f.action === 0 && 'sstv'
    : type === T.TEXT_SEND ? f.flags === O.TS.CLEAR && !f.text && String(f.target) : type === T.PTT ? !f.on && 'ptt' : false;
  const push = (a, seq) => { if (!R.lose || w.rnd() >= R.lose) R.out.push(O.encode(a[0], seq || 0, a[1])); };
  w.push = a => push(a);
  const run = k => (R.S[k] ? R.S[k].run || 1 : 0), okDt = t => R.mode === (t === 2 ? 'rtty' : 'psk'), mine = s => s.port === 'A';
  const state = {
    ft8: () => [T.FT8_TX, { run: run('ft8'), step: 0, frame: 0, frames: 0, stop: 0, parity: 0, hz: 1500, wd_s: 0, text: '' }],
    js8: () => [T.JS8_TX, { run: run('js8'), frame: 0, frames: 0, stop: 0, flags: (R.auto || 0) << 1, hz: 1000, wd_s: 0, text: '' }],
    sstv: () => [T.SSTV_TX, { state: R.S.sstv ? 1 : R.sstvEnd || 0, mode: 0, want: 0, row: 0, late: 0 }],
  };
  const holds = (target, queued, room) => [T.TEXT_STATE, { target, wpm: target === 1 ? 20 : 0, queued, room }];
  const text = t => {
    if (t === 1) { const c = R.S.cw || R.S.beacon, n = c ? c.n : 0; return holds(1, n, 126 - n); }
    if (t === 4) { const s = R.S.ol, idle = s && s.st === 'idle'; return holds(4, !s ? 0 : idle ? s.q : s.eot ? 0 : s.len - s.pos, R.mode === 'olivia' && (!s || idle) ? 255 - (s ? s.q : 0) : 0); }
    const s = R.S.dt, n = s && okDt(t) ? s.q + s.n : 0;
    return holds(t, s && s.t === t ? n : 0, okDt(t) && !(s && s.eot) ? 126 - n : 0);
  };
  const row = item => [T.SETTING, { item, flags: 0, value: R.values[item] || 0, min: 0, max: 60, text: String(R.values[item] || 0) }];
  const begin = (k, port, o) => (R.S[k] = Object.assign({ k, id: ++R.ids, port }, o));
  const off = k => { if (R.tx && R.tx.by === k) R.tx = null; };
  const kill = R.kill = k => {
    const s = R.S[k]; if (!s) return;
    delete R.S[k]; off(k);
    if (k === 'dt' && mine(s)) R.dtDrop = s.t;
    if (k === 'ol' && mine(s)) R.olDrop = true;
    if ((k === 'cw' || k === 'beacon') && mine(s)) R.cwHad = true;
    if (k === 'beacon') R.values[0x101F] = 0;
    if (k === 'sstv') R.sstvEnd = 4;
  };
  // TEXT_SEND from this link (A) or another (B): 0 or the ERROR's code
  R.send = (port, t, fl, n) => {
    const clear = fl === 2 && !n;
    if (clear) kill('acall');   // between its calls too
    if (t === 1) {
      if (R.S.beacon) { if (R.S.beacon.port !== port || !(fl & 2)) return 7; kill('beacon'); return 0; }
      if (fl & 2) kill('cw');
      if (!n) return 0;
      if (R.mode !== 'cw') return 9;
      const c = R.S.cw || begin('cw', port, { n: 0, last: t0() });
      if (c.n + n > 126) return 7;
      c.n += n; c.port = port; return 0;
    }
    const k = t === 4 ? 'ol' : 'dt', s = R.S[k], busy = !!R.tx;
    if (s && s.port !== port && !clear) return 7;
    if (fl & 2) kill(k);
    let c = R.S[k];
    if (!n) { if (fl & 1 && c) { if (c.st === 'idle' && busy) return 7; c.held = false; } return 0; }
    if (t === 4 ? R.mode !== 'olivia' : !okDt(t)) return 9;
    if (c && (c.eot || (t === 4 && c.st !== 'idle'))) return 7;   // Olivia takes a text whole
    if (fl & 1 && (!c || c.st === 'idle') && busy) return 7;
    if (c && c.q + c.n + n > (t === 4 ? 255 : 126)) return 7;
    if (!c) c = begin(k, port, { t, st: 'idle', q: 0, n: 0, held: !(fl & 1) });
    if (c.st === 'idle') c.q += n; else c.n += n;
    if (fl & 1) c.held = false;
    c.port = port; if (k === 'dt') R.dtDrop = 0;   // Olivia's drop stays to be pushed
    return 0;
  };
  const t0 = () => t;
  R.handle = fr => {
    const { type, seq, f } = fr, say = a => push(a, seq), err = c => { fr.refused = true; push([T.ERROR, { code: c, about_type: type, about_seq: seq, detail: 0 }], seq); };
    if (R.loseIn && w.rnd() < R.loseIn) { fr.lost = true; return; }
    const st = startIs(type, f), sp = stopIs(type, f);
    if (!R.control && (st || type === T.SET_VALUE || type === T.SET_STEP || type === T.KEY)) return err(4);
    if ((st || type === T.SET_VALUE || type === T.SET_GET) && R.refuse && w.rnd() < R.refuse) return err(7);   // past the pass's work; a stop never is
    if (sp && sp !== 'auto') { if (R.S.vox) R.values[0x41FA] = 0; kill('vox'); }   // ends VOX's TX and locks it
    const go = (k, on, stop) => { if (stop) kill(k); else if (R.mode !== k) return err(9); else { delete R.S[k]; off(k); begin(k, 'A', { at: t }); } say(state[k]()); };
    switch (type) {
      case T.CONTROL: R.control = !!f.want; say([T.ACCESS, { access: f.want ? O.Access.CONTROL : O.Access.LISTEN, reason: f.want ? 1 : 5 }]); break;
      case T.FT8_SEND: go('ft8', st, sp); break;
      case T.JS8_SEND: if (f.action === 4) { R.auto = f.value; say(state.js8()); } else go('js8', st, sp); break;
      case T.SSTV_SEND: go('sstv', st, sp); break;
      case T.TEXT_SEND: { const e = R.send('A', f.target, f.flags, f.text.length); if (e) err(e); else say(text(f.target)); break; }
      case T.TEXT_STATE_GET: say(text(f.target)); break;
      case T.SET_VALUE: case T.SET_STEP: {
        const v = R.values[f.item] = type === T.SET_VALUE ? f.value : Math.max(0, (R.values[f.item] || 0) + f.steps);
        if (f.item === 0x101F) { if (!v) kill('beacon'); else if (R.S.beacon) { /* on already */ } else if (R.mode === 'cw' && !R.S.cw) begin('beacon', 'A', { n: 5, last: t }); else R.values[f.item] = 0; }
        if (f.item === 0x4220) { R.aprsAt = v ? t + 3000 : 0; if (!v) kill('aprs'); }
        say(row(f.item)); break;
      }
      case T.SET_GET: say(f.item >= 0x4000 + 686 && f.item < 0x4000 + 686 + 128 ? [T.SETTING, { item: f.item, flags: 0, value: 0, min: 0, max: 32, text: 'CQ CQ' }] : row(f.item)); break;
      case T.KEY: if (st && R.screen && R.mode === 'cw' && !R.S.acall) begin('acall', 'P', { n: 20, last: t + 300 }); say([T.KEY_DONE, { key: f.key, action: f.action }]); break;
      case T.PTT: {
        if (!f.on) { kill('aprs'); if (R.tx && R.tx.by === 'ptt') R.tx = null; say([T.PTT_STATE, { on: 0, reason: 0, txcheck: 0 }]); break; }
        const no = !R.control ? 2 : R.tx ? 4 : 0;
        if (!no) { for (const k of Object.keys(R.S)) if (k !== 'sstv' && k !== 'aprs') kill(k); R.tx = { by: 'ptt', port: 'A' }; }
        say([T.PTT_STATE, { on: no ? 0 : 1, reason: no, txcheck: 0 }]); break;
      }
      case T.PING: say([T.PONG, { token: f.token }]); break;
      case T.TIME_SET: case T.BYE: case T.SSTV_PUT: break;
      default: err(1);
    }
  };
  R.step = n => { if (t >= R.deafTill) for (let i = 0; i < n && R.inbox.length; i++) R.handle(R.inbox.shift()); };
  // a main loop pass: what ends by its mode or its link's control, the keying, the text that went out, the pushes
  const NEED = { ft8: 'ft8', js8: 'js8', sstv: 'sstv', ol: 'olivia', cw: 'cw', beacon: 'cw', acall: 'cw' };
  R.tick = () => {
    const S = R.S, key = (k, s) => { R.tx = { by: k, port: s.port }; };
    for (const k of Object.keys(S)) { const s = S[k]; if ((NEED[k] && R.mode !== NEED[k]) || (k === 'dt' && !okDt(s.t)) || (['ft8', 'js8', 'dt', 'ol', 'cw'].includes(k) && mine(s) && !R.control)) kill(k); }
    if (!R.control) { R.auto = 0; off('ptt'); }
    for (const k of ['ft8', 'js8']) {
      const s = S[k]; if (!s) continue;
      const a = (t - s.at) % 30000;
      if (a > 3000 && a < 15600) { if (!R.tx) { key(k, s); s.run = 3; } } else { off(k); s.run = 1; if (k === 'js8' && t - s.at > 15600) kill(k); }
    }
    const d = S.dt, o = S.ol;
    if (d) {
      if (d.st === 'idle') { if (d.held) { /* waits for its Send */ } else if (R.tx) kill('dt'); else { d.n = d.q; d.q = 0; d.st = 'wait'; d.at = t; } }
      else if (d.st === 'wait') { if (t - d.at >= 100) { key('dt', d); d.st = 'run'; d.last = t; } }
      else { if (d.n && t - d.last >= 150) { d.n--; d.last = t; } if (!d.n && !d.eot) { d.eot = t; d.mark = true; } else if (d.eot && t - d.eot > 1300) { delete S.dt; off('dt'); if (mine(d)) R.dtHad = d.t; } }
    }
    if (o) {
      if (o.st === 'idle') { if (o.held) { /* waits for its Send */ } else if (R.tx) kill('ol'); else { o.len = o.q; o.q = o.pos = 0; o.st = 'wait'; o.at = t; } }
      else if (o.st === 'wait') { if (t - o.at >= 100) { key('ol', o); o.st = 'run'; o.at = t; } }
      else { const b = Math.floor((t - o.at) / 2050), all = Math.ceil(o.len / 5) + 2; o.pos = Math.min(o.len, 5 * b); if (b >= all && !o.eot) { o.eot = t; o.mark = true; } else if (o.eot && t - o.eot > 100) { delete S.ol; off('ol'); if (mine(o)) R.olHad = true; } }
    }
    for (const k of ['cw', 'beacon', 'acall']) {
      const c = S[k]; if (!c || t < c.last) continue;   // A-CALL's key-up, and its pause between two calls
      if (!R.tx) key(k, c);
      if (R.tx.by !== k) { kill(k); continue; }
      if (t - c.last < 250) continue;
      c.last = t;
      if (c.n) c.n--; else if (k === 'cw') { delete S.cw; off('cw'); if (mine(c)) R.cwHad = true; } else if (k === 'beacon') c.n = 5; else { c.n = 20; c.last = t + 3000; off(k); }
    }
    if (R.aprsAt && t >= R.aprsAt) { R.aprsAt = t + 300000; if (!R.tx) key('aprs', begin('aprs', 'P', { at: t })); }
    if (S.aprs && t - S.aprs.at > 4000) { delete S.aprs; off('aprs'); }
    if (S.vox && !R.tx) key('vox', S.vox);
    for (const k of ['ft8', 'js8', 'sstv']) { const m = state[k](), v = JSON.stringify(m[1]); if (R.told[k] !== undefined && R.told[k] !== v) push(m); R.told[k] = v; }
    const due = (s, at) => { if (!s.mark && t - (R[at] || 0) < 500) return false; s.mark = false; R[at] = t; return true; };
    if (R.dtDrop && !S.dt) { push(holds(R.dtDrop, 0, 126)); R.dtDrop = 0; } else if (S.dt && mine(S.dt)) { if (due(S.dt, 'dtAt')) push(text(S.dt.t)); } else if (R.dtHad) { push(text(R.dtHad)); R.dtHad = 0; }
    if (R.olDrop) { R.olDrop = false; R.olAt = t; push(holds(4, 0, 255)); } else if (S.ol && mine(S.ol)) { if (due(S.ol, 'olAt')) push(text(4)); } else if (R.olHad) { R.olHad = false; push(text(4)); }
    const c = S.cw || S.beacon;
    if (c && mine(c)) { if (due(c, 'cwAt')) push(text(1)); } else if (R.cwHad) { R.cwHad = false; push(text(1)); }
    if (R.tx && t - (R.txAt || 0) >= 200) { R.txAt = t; push([T.TX_STATE, { band: 0, pins: 0, dac1: 0, dac2: 0, factor_x1000: 0, fwd_dw: 0, rev_dw: 0, swr_x100: 100 }]); }
  };
  R.live = () => Object.values(R.S).filter(s => !s.held);
  // a setting's value once the radio has read what is on the wire before this frame
  R.will = (item, till) => { let v = R.values[item] || 0; for (const x of R.inbox) { if (x === till) break; if (x.f.item !== item) continue; if (x.type === T.SET_VALUE) v = x.f.value; else if (x.type === T.SET_STEP) v = Math.max(0, v + x.f.steps); } return v; };
  R.setMode = m => { R.mode = m; if (w.s && w.s.connected) w.s.emit('state', { mode: ['ft8', 'js8', 'sstv', 'olivia', 'psk', 'rtty', 'cw'].indexOf(m) + 20 }); };
  // deliver: all waiting answers, in one chunk (as USB brings them) or one at a time
  R.deliver = async one => {
    const s = w.s, out = R.out.splice(0);
    if (!out.length || !s || !s.connected) return;
    if (one) { const b = new Uint8Array(out.reduce((n, x) => n + x.length, 0)); let at = 0; for (const x of out) { b.set(x, at); at += x.length; } s.feed(b); await settle(); } else for (const x of out) { s.feed(x); await settle(); }
  };
  // ms of the clock, a pass every 50 ms, everything answered as it is read
  w.go = async (ms, till) => {
    for (let k = 0; k < ms && !(till && till()); k += 50) {
      await w.advance(50);
      if (w.s && w.s.connected) w.s.pttTick();
      R.tick(); R.step(8); await R.deliver(true);
      if (w.watch) w.watch();
    }
  };
  w.connect = async () => {
    const dec = new O.Decoder();
    Object.assign(R, { S: {}, tx: null, inbox: [], out: [], told: {}, control: true, auto: 0, dtDrop: 0, dtHad: 0, olDrop: false, olHad: false, cwHad: false, lose: 0, loseIn: 0, refuse: 0, deafTill: 0 });
    const s = w.s = new ctx.OprotoLink.Session({ open: async () => {}, close: async () => {}, write(b) {
      for (const fr of dec.feed(b, 0)) {
        const x = { type: fr.type, seq: fr.seq, f: O.decodePayload(fr.type, fr.payload), op: w.op };
        R.inbox.push(x); const st = startIs(x.type, x.f), sp = stopIs(x.type, x.f);
        const wasOn = st === 'vox' && R.will(x.f.item, x) > 0;
        if (st || sp || x.type === T.CONTROL || x.type === T.PTT) w.log.push({ k: 'frame', start: st || null, stop: sp || null, wasOn, f: x.f, type: O.NAMES[x.type], x });
      }
      return Promise.resolve();
    } }, { name: 'sim', replyMs: 1000, now: () => t });
    const req = s.request.bind(s);
    s.request = (type, f, ...r) => {
      const q = { type: O.NAMES[type], start: startIs(type, f) || null, op: w.op, end: null, t }; w.reqs.push(q);
      const p = req(type, f, ...r); p.then(() => { q.end = 'ok'; }, e => { q.end = e.takenBack ? 'back' : e.message; }); return p;
    };
    s.connected = true; s.radio = { caps: 0xFFFFFFFF, caps2: 0xFFFFFFFF, model: 6, variant: 0, minor: 6 }; s.access = O.Access.CONTROL;
    s.on('access', f => { if (f.access !== O.Access.CONTROL) w.soft = w.op; }).on('close', () => { w.soft = w.op; }); const done = ctx.app.connect(s); w.settings = new ctx.OprotoSettings.Settings(); w.panel = new ctx.OprotoSettings.Panel(s);
    for (const item of [0x101F, 0x4220, 0x1000, 0x41FA]) w.settings.byId.set(item, { item, kind: 2, label: 'x', value: { value: R.values[item] || 0, min: 0, max: 60, text: '' } });
    s.on('setting', f => w.settings.apply(f));   // as settings-ui.js
    for (let i = 0; i < 80; i++) { R.step(8); await R.deliver(false); }
    await done; $('sstv-file').onchange(); await settle(); w.reqs.length = 0; w.log.length = 0;
  };
  w.label = () => w.hub.label(); w.line = () => $('ptt-why').textContent;
  const press = { preventDefault() {} };
  const swallow = p => { if (p && p.catch) p.catch(() => {}); };
  w.press = {
    ft8: () => { $('ft8-tx-6').value = 'CQ X1DEMO FN74'; $('ft8-now-6').onclick(); },
    js8: () => $('js8-cq').onclick(), auto: () => { $('js8-auto').checked = true; $('js8-auto').onchange(); },
    autoOff: () => { $('js8-auto').checked = false; $('js8-auto').onchange(); },
    sstv: () => $('sstv-arm').onclick(), psk: () => { $('kbd-text').value = 'CQ CQ DE X1DEMO'; $('kbd-form').handlers.submit(press); },
    pskQueue: () => { $('kbd-text').value = 'LATER'; $('kbd-queue').onclick(); },
    olivia: () => { $('olivia-text').value = 'CQ CQ'; $('olivia-form').handlers.submit(press); }, nbems: () => $('nbems-send').onclick(),
    cw: () => ctx.app.cw('CQ CQ CQ DE X1DEMO X1DEMO K'), preset: () => swallow(ctx.pmrCw.fill(0)),
    beacon: () => swallow(w.settings.step(w.s, 0x101F, 1)), beaconOff: () => swallow(w.settings.set(w.s, 0x101F, 0)), aprs: () => swallow(w.settings.set(w.s, 0x4220, 5)),
    restore: () => swallow(w.settings.restore(w.s, { changes: [{ item: 0x1000, value: 3, label: 'a' }, { item: 0x1000, value: 4, label: 'b' }, { item: 0x4220, value: 5, label: 'APRS beacon', tx: true }] }, true)),
    vox: () => swallow(w.settings.set(w.s, 0x41FA, 1)), acall: () => swallow(w.panel.press('1')),
    sat: () => $('sat-start').handlers.click(), satOff: () => $('sat-stop').handlers.click(), slow: () => swallow(w.settings.refresh(w.s, 0x1000)),
  };
  return w;
}

// --- one order at a time ------------------------------------------------------------------------------------------
async function on(mode, f) { const w = world(); w.rnd = () => 0.5; await w.connect(); w.radio.setMode(mode); await w.go(400); await f(w, w.radio); }
// the page never keys to stop
const noKeyUp = w => assert.equal(w.log.filter(e => e.type === 'PTT' && e.f.on).length, 0, 'a Stop never sends PTT on');

for (const [name, first] of [
  ['Send not answered in time, Stop, Send again, all read in one pass', async (w, R) => { R.deafTill = w.clock.now() + 1800; w.press.olivia(); await w.go(1200); w.app.esc(); await w.go(300); w.press.olivia(); }],
  ['Send, Stop, Send at once, all read before the radio\'s next push', async (w, R) => { w.press.olivia(); w.app.esc(); w.press.olivia(); for (let i = 0; i < 2; i++) { R.step(8); await R.deliver(true); } }],
]) test('Olivia: ' + name + ': the button is the stop of the text on the air, and ends it', () => on('olivia', async (w, R) => {
  await first(w, R); await w.go(2000);
  assert.equal(R.tx && R.tx.by, 'ol', 'the second text is on the air');
  assert.equal(w.label(), 'Sending Olivia. Stop');
  w.app.button(); await w.go(500);
  assert.equal(R.tx, null); assert.equal(R.live().length, 0);
}));

test('NBEMS: a Stop while the radio keys the last characters and the ending is sent, and ends them', () => on('psk', async (w, R) => {
  w.press.nbems(); await w.go(200000, () => R.S.dt && R.S.dt.eot); await w.go(200);
  assert.equal(w.label(), 'Sending NBEMS. Stop');
  w.log.length = 0; w.app.button();
  assert.ok(w.log.some(e => e.stop === '3'), 'the clear went out');
  await w.go(200); assert.equal(R.tx, null, 'before its own end');
  await w.go(1200); assert.equal(w.label(), 'Hold to transmit'); assert.equal(w.line(), 'Stopped NBEMS.');
}));

test('Olivia answered late: its last two blocks keep their stop on the button until the radio unkeys', () => on('olivia', async (w, R) => {
  R.deafTill = w.clock.now() + 1500; w.press.olivia();
  await w.go(20000, () => R.S.ol && R.S.ol.st === 'run' && R.S.ol.pos >= R.S.ol.len); await w.go(1500);
  assert.equal(R.tx && R.tx.by, 'ol'); assert.equal(w.label(), 'Sending Olivia. Stop');
  w.app.button(); await w.go(300); assert.equal(R.tx, null);
  await w.go(1200); assert.equal(w.label(), 'Hold to transmit'); assert.equal(w.line(), 'Stopped Olivia.');
}));

for (const [name, mode, by, start] of [
  ['another link\'s PSK text', 'psk', 'dt', (w, R) => R.send('B', 3, 1, 60)],
  ['another link\'s RTTY text', 'rtty', 'dt', (w, R) => R.send('B', 2, 1, 60)],
  ['another link\'s CW', 'cw', 'cw', (w, R) => R.send('B', 1, 1, 60)],
  ['an APRS frame', 'psk', 'aprs', (w, R) => { R.aprsAt = w.clock.now(); }],
  ['A-CALL', 'cw', 'acall', (w, R) => { R.screen = true; w.press.acall(); }],
]) test('keyed elsewhere by ' + name + ': the button is a stop, and ends it', () => on(mode, async (w, R) => {
  start(w, R); await w.go(1500);
  assert.equal(R.tx && R.tx.by, by); assert.equal(w.label(), 'Keyed elsewhere. Stop');
  w.log.length = 0; w.app.button(); await w.go(300);
  assert.equal(R.tx, null); assert.equal(R.live().length, 0);
  assert.equal(w.line(), 'Stop sent, waiting for the radio to stop transmitting.', 'the PTT off\'s answer leaves the line');
  await w.go(1200); assert.equal(w.label(), 'Hold to transmit'); assert.equal(w.line(), 'Stopped: the radio no longer transmits.');
  noKeyUp(w);
}));

test('keyed by the microphone: the Stop can\'t end it, and says so', () => on('psk', async (w, R) => {
  R.tx = { by: 'mic', port: 'P' }; await w.go(500);
  assert.equal(w.label(), 'Keyed elsewhere. Stop');
  w.app.button(); await w.go(3200);
  assert.equal(w.line(), 'Still keyed: stop it at the radio.'); assert.equal(w.label(), 'Keyed elsewhere. Stop');
  noKeyUp(w);
}));

test('a Stop in the second after the panel\'s key 1, before the radio shows it keyed, ends A-CALL', () => on('cw', async (w, R) => {
  R.screen = true; w.press.acall(); await w.go(100);
  assert.ok(R.S.acall && !R.tx); assert.equal(w.label(), 'Hold to transmit');
  w.app.esc(); await w.go(2000);
  assert.equal(R.S.acall, undefined); assert.equal(R.tx, null); assert.equal(w.line(), 'Stop sent to the radio.');
  // and after a key the radio was slow to answer
  R.deafTill = w.clock.now() + 1700; w.press.acall(); await w.go(1500); w.app.esc(); await w.go(2000);
  assert.equal(R.S.acall, undefined); assert.equal(R.tx, null);
  w.log.length = 0; w.app.esc();
  assert.deepEqual(w.log.filter(e => e.type === 'PTT' || e.type === 'TEXT_SEND').map(e => [e.type, e.stop]), [['TEXT_SEND', '1']], 'with the radio idle and no key pressed, only the text clear goes, for what the page can\'t see');
  noKeyUp(w);
}));

// the radio sends by itself soon, and shows the page nothing of it yet: every Stop carries the text clear for target 1
for (const port of ['A', 'B']) test('the CW beacon ' + (port === 'A' ? 'switched on here' : 'of another link') + ', a Stop before the radio shows it' + (port === 'A' ? ' (seed 5454) ends it' : ' is refused, and the button is its stop once it is on the air'), () => on('cw', async (w, R) => {
  if (port === 'A') { w.press.beacon(); for (let i = 0; i < 6 && !(R.S.beacon && !w.s.starts.length); i++) { R.step(8); await R.deliver(false); } } else { R.S.beacon = { k: 'beacon', id: 99, port: 'B', n: 5, last: w.clock.now() }; }
  assert.ok(R.S.beacon && !R.tx); assert.equal(w.label(), 'Hold to transmit');
  w.app.esc(); await w.go(3000);
  if (port === 'A') { assert.equal(R.S.beacon, undefined); assert.equal(R.tx, null); assert.equal(w.label(), 'Hold to transmit'); }
  else { assert.ok(R.S.beacon); assert.equal(w.label(), 'Keyed elsewhere. Stop'); }
  noKeyUp(w);
}));

test('A-CALL in its pause between two calls: Esc ends it, and no next call goes out', () => on('cw', async (w, R) => {
  R.screen = true; w.press.acall(); await w.go(20000, () => R.S.acall && !R.tx && R.S.acall.last > w.clock.now() + 1000); await w.go(1500);
  assert.ok(R.S.acall && !R.tx, 'in its pause'); assert.equal(w.label(), 'Hold to transmit');
  w.app.esc(); await w.go(8000);
  assert.equal(R.S.acall, undefined); assert.equal(R.tx, null);
  noKeyUp(w);
}));

test('CW pressed outside CW: the radio refuses it, the button lets go and the page says why', () => on('psk', async (w, R) => {
  w.press.cw(); await w.go(1000);
  assert.equal(w.label(), 'Hold to transmit'); assert.equal(R.tx, null);
  assert.equal(w.$('cw-why').textContent, 'The radio refused: it is not in CW, or TX lock or the TX range stops it here.');
  R.setMode('cw'); w.press.cw(); await w.go(1500); assert.equal(w.label(), 'Sending CW. Stop', 'and in CW it sends');
  // another text's refusal, or an older word's, leaves this one alone
  w.push([w.T.ERROR, { code: w.O.Err.TX_REFUSED, about_type: w.T.TEXT_SEND, about_seq: (w.s.textSeq + 100) & 255, detail: 0 }]); await w.go(100);
  assert.equal(w.label(), 'Sending CW. Stop');
  assert.match(app, /\.on\('error', cwRefused\)/, 'the page listens');
}));

test('a Stop that ends or cancels something switches the APRS beacon off, and says how often it was', () => on('psk', async (w, R) => {
  const OFF5 = 'APRS beacon off, it was every 5 minutes.';
  w.press.psk(); await w.go(500); w.app.button(); await w.go(200); assert.equal(w.line(), 'Stop sent to RTTY or PSK, waiting for the radio.', 'off already: nothing said');
  await w.go(1500);
  R.values[0x4220] = 5; w.press.psk(); await w.go(500); w.app.button(); await w.go(200);
  assert.equal(R.values[0x4220], 0); assert.equal(w.line(), 'Stop sent to RTTY or PSK, waiting for the radio. ' + OFF5);
  await w.go(1500); assert.equal(w.line(), 'Stopped RTTY or PSK. ' + OFF5);
  w.press.psk(); await w.go(5000); assert.equal(w.line(), 'Sending RTTY or PSK ended.', 'the note was the last Stop\'s');
  // Esc: a send of the page's own runs, or still waits for the radio
  R.values[0x4220] = 1; w.press.psk(); await w.go(500); w.app.esc(); await w.go(1700); assert.equal(R.values[0x4220], 0); assert.equal(w.line(), 'Stopped RTTY or PSK. APRS beacon off, it was every minute.');
  R.values[0x4220] = 5; w.press.slow(); w.press.psk(); await w.settle(); w.app.esc(); await w.go(500); assert.equal(R.values[0x4220], 0); assert.equal(w.line(), 'Cancelled before it was sent: RTTY or PSK. ' + OFF5);
  // Esc while the radio is keyed by the beacon's own packet
  w.press.aprs(); await w.go(10000, () => R.tx && R.tx.by === 'aprs'); await w.go(400); w.app.esc(); await w.go(1700);
  assert.equal(R.values[0x4220], 0); assert.equal(R.tx, null); assert.equal(w.line(), 'Stopped: the radio no longer transmits. ' + OFF5);
  // Esc while PTT is asked for and not answered yet
  R.values[0x4220] = 5; w.s.pttOn(); w.app.esc(); await w.go(300); assert.equal(R.values[0x4220], 0);
  // a busy radio: each busy twice
  let n = 0; await w.go(1500); w.press.psk(); await w.go(500); w.rnd = () => (n++ < 4 ? 0 : 1); R.refuse = 0.5; R.values[0x4220] = 5; w.app.esc(); await w.go(500); R.refuse = 0;
  assert.equal(R.values[0x4220], 0); assert.match(w.line(), /APRS beacon off, it was every 5 minutes\.$/);
  // busy for the question only: the off went first, so how often is not known
  await w.go(1500); w.press.psk(); await w.go(500); n = 0; w.rnd = () => (n++ < 1 ? 0 : 1); R.refuse = 0.5; R.values[0x4220] = 5; w.app.esc(); await w.go(500); R.refuse = 0;
  assert.equal(R.values[0x4220], 0); assert.match(w.line(), /The APRS beacon is off\.$/);
  // without control
  await w.go(1500); R.values[0x4220] = 5; w.s.giveControl(); await w.go(200); R.send('B', 3, 1, 60); await w.go(1000); w.app.esc(); await w.go(200);
  assert.equal(R.values[0x4220], 5); assert.match(w.line(), /The APRS beacon is still on, every 5 minutes: ask for control and switch it off in Settings, or switch it off on the radio\.$/);
}));

test('Esc with nothing sending, waiting or keyed changes no setting: the APRS beacon stays as it is', () => on('psk', async (w, R) => {
  R.values[0x4220] = 10; await w.go(3000);
  const seen = []; const handle = R.handle; R.handle = x => { seen.push([w.O.NAMES[x.type], x.f.item, x.f.value]); handle(x); };
  w.app.esc(); await w.go(1000);
  assert.equal(R.values[0x4220], 10); assert.deepEqual(seen.filter(x => x[0].startsWith('SET_')), []); assert.equal(w.line(), '');
  w.press.aprs(); await w.go(500); w.app.esc(); await w.go(500); assert.equal(R.values[0x4220], 5, 'just switched on, no packet yet: nothing sends');
}));

test('CW: the link or control gone, the button lets go; with no link a Stop does not say it was sent', () => on('cw', async (w, R) => {
  w.press.cw(); await w.go(1500); w.s.lost('lost'); await w.go(100);
  assert.equal(w.label(), 'Hold to transmit');
  assert.equal(w.hub.stops.get('cw')(), false);
  await w.connect(); R.setMode('cw'); await w.go(400); w.press.cw(); await w.go(1500);
  R.deafTill = w.clock.now() + 200; w.press.cw(); R.control = false; w.push([w.T.ACCESS, { access: w.O.Access.LISTEN, reason: 6 }]); await w.go(1500);
  assert.equal(R.tx, null); assert.equal(w.label(), 'Hold to transmit');
}));

test('CW again right after a Stop: no "not confirmed" while the new text goes out', () => on('cw', async (w, R) => {
  w.press.cw(); await w.go(1500); w.app.esc(); w.press.cw(); await w.go(3600);
  assert.equal(R.tx && R.tx.by, 'cw'); assert.equal(w.label(), 'Sending CW. Stop'); assert.equal(w.line(), 'Stop sent to CW. Sending the new text.');
  w.app.esc(); await w.go(500); assert.equal(R.tx, null); assert.equal(w.line(), 'Stopped CW.');
}));

// --- random orders ------------------------------------------------------------------------------------------------
// which of the radio's sources each press starts, and the presses that mean something in each mode
const SRC = { ft8: 'ft8', js8: 'js8', auto: 'auto', sstv: 'sstv', psk: '3', olivia: '4', nbems: '3', cw: '1', preset: '1', beacon: 'beacon', aprs: 'aprs', restore: 'aprs', vox: 'vox', acall: 'acall' };
const PRESS = { ft8: ['ft8'], js8: ['js8', 'auto', 'autoOff'], sstv: ['sstv'], olivia: ['olivia'], psk: ['psk', 'pskQueue', 'nbems'], rtty: ['psk', 'pskQueue'], cw: ['cw', 'preset', 'beacon', 'beaconOff', 'acall'] };
const SETTINGS = ['beacon', 'aprs', 'vox', 'acall', 'sat'];   // no send of the page's own: the radio's state is checked for these

// One order, the same for a seed every time. bad(what): something the page must never do.
async function order(seed, bad) {
  let x = (seed * 2654435761 + 12345) >>> 0;
  const rnd = () => { x ^= x << 13; x >>>= 0; x ^= x >>> 17; x ^= x << 5; x >>>= 0; return x / 4294967296; };
  const w = world(); w.rnd = rnd; await w.connect();
  const R = w.radio, pick = a => a[Math.floor(rnd() * a.length)], lossy = rnd() < 0.25, now = () => w.clock.now();
  const names = Object.keys(w.press);
  R.screen = rnd() < 0.7; R.setMode(pick(Object.keys(PRESS)));
  let since = {}, last = null, stops = 0, checked = 0, bare = null, idle = null, left = [];   // since: the presses of each source after the last Stop (or loss)
  const mark = (why, at) => { since = {}; last = { why, at: at === undefined ? w.log.length : at, op: w.op }; checked = Math.min(checked, last.at); };
  // every start on the wire after a Stop was pressed after it
  const check = () => {
    for (; checked < w.log.length; checked++) {
      const e = w.log[checked];
      if (e.k !== 'frame' || !e.start || !last || checked < last.at || e.start === 'sat' || e.wasOn) continue;
      const src = e.start === '2' ? '3' : e.start;
      if ((src === '3' && since.nbems) || (src === '1' && since[1])) continue;   // a form goes in pieces, CW a word a frame
      if (src === '1' && last.why === 'control was given back') continue;   // a word after CONTROL 0: the radio reads that first and refuses it
      if (since[src] > 0) since[src]--; else bad('a start went out after ' + last.why + ': ' + src);
    }
  };
  // the sends the page put on the wire that nothing has ended yet, by the frames alone
  const held = k => (k === '1' ? R.S.cw && R.S.cw.port === 'A' : k === '2' || k === '3' ? R.S.dt && R.S.dt.port === 'A' && R.S.dt.t === +k && !R.S.dt.held : k === '4' ? R.S.ol && R.S.ol.port === 'A' : R.S[k]);
  const open = () => {
    const o = {};
    for (const e of w.log) {
      if (e.k !== 'frame') continue;
      if (e.start && !SETTINGS.includes(e.start) && e.start !== 'auto' && !e.x.refused && !e.x.lost) o[e.start] = e;
      if (e.stop) { delete o[e.stop]; if (e.stop === '3') delete o[2]; if (e.stop === '2') delete o[3]; }
      if (e.type === 'CONTROL' && !e.f.want) for (const k of Object.keys(o)) delete o[k];
    }
    return R.control ? Object.entries(o).filter(([k, e]) => R.inbox.includes(e.x) || held(k)).map(([k]) => k) : [];
  };
  const calm = () => now() >= R.deafTill && !R.inbox.length && w.s.connected && !R.lose && !R.loseIn;
  // as the clock runs: on the air for 1.5 s with no stop on the button, or the page's own
  // send called "keyed elsewhere"; idle for 6 s with one; a send older than a Stop still held 2 s after the radio could
  // read it
  w.watch = () => {
    const c = w.hub.current();
    if (R.tx && calm() && !(c && (c.stoppable || c.id === 'ptt') && !(c.id === 'remote' && ['ft8', 'js8', 'dt', 'ol', 'cw'].includes(R.tx.by) && R.tx.port === 'A'))) { if (bare === null) bare = now(); if (now() - bare === 1500) bad('on the air by ' + R.tx.by + ' (' + R.tx.port + '), the button says "' + w.label() + '"'); } else bare = null;
    if (!R.tx && !R.live().length && calm() && w.hub.sending()) { if (idle === null) idle = now(); if (now() - idle === 6000 && !lossy) bad('shows ' + w.label() + ', the radio is idle'); } else idle = null;
    left = left.filter(s => {
      if (!calm()) { s.at = now(); return true; }
      if (now() - s.at < 2000) return true;
      for (const l of R.live()) if (s.ids.includes(l.id)) bad('a Stop left ' + l.k + ' (' + l.port + ') sending; the button said "' + s.label + '"');
      return false;
    });
  };
  // what a Stop must end: all the radio holds, but for what it had not yet shown (TX_STATE) of another link's PSK, RTTY or
  // Olivia, and another link's CW beacon, which it calls busy. A-CALL's pause between two calls shows nothing, and ends too
  const mustEnd = () => R.live().filter(s => mine(s) || w.hub.radioKeyed || s.k === 'acall' || s.k === 'cw').map(s => s.id);
  // whether the page knows of something this Stop ends: then the APRS beacon goes off with it, else nothing is set
  const ends = () => w.hub.radioKeyed || w.hub.sending() || w.s.starts.length > 0;
  const idles = () => !R.tx && !R.live().length && !ends() && !w.s.keyJustSent() && !w.s.keep.held;
  const mine = s => s.port === 'A';
  const stop = async how => {
    stops++; check();
    const live = open(), ids = mustEnd(), label = w.label(), from = w.log.length, idle = idles(), end = ends(), had = R.inbox.length, set = () => R.inbox.slice(had).some(x => x.type === w.T.SET_VALUE && x.f.item === 0x4220 && !x.f.value);
    if (how < 0.5 && w.hub.sending()) w.app.button(); else w.app.esc();
    if (idle && set()) bad('a Stop with nothing to end switched the APRS beacon off');
    if (end && w.s.access === w.O.Access.CONTROL && !set()) bad('a Stop left the APRS beacon as it was');
    mark('a Stop', from);
    const sent = w.log.slice(from).filter(e => e.k === 'frame' && e.stop).map(e => e.stop);
    for (const k of live) if (!sent.includes(k) && !(k === '2' && sent.includes('3'))) bad('a Stop sent no stop for ' + k);
    if (w.log.slice(from).some(e => e.type === 'PTT' && e.f.on)) bad('a Stop keyed');
    if (!lossy) left.push({ at: now(), ids, label });
  };
  let again = null;
  const press = name => {
    const s = SRC[name];
    if (s) since[s] = (since[s] || 0) + 1;
    if (name === 'nbems') since.nbems = 1;
    w.press[name](); again = name;
  };
  const n = 10 + Math.floor(rnd() * 20);
  for (let i = 0; i < n; i++) {
    w.op++; const d = rnd();
    if (d < 0.38) press(rnd() < 0.8 ? pick(PRESS[R.mode]) : rnd() < 0.3 ? 'slow' : pick(names));
    else if (d < 0.56) {
      await stop(rnd());
      if (again && rnd() < 0.4) { if (rnd() < 0.5) await w.go(pick([50, 300, 1200])); w.op++; press(again); }   // the same again, soon after
    }
    else if (d < 0.72) {   // a pass with only some of what waits read, its answers one at a time or in one chunk
      if (lossy) { R.lose = pick([0, 0.3]); R.loseIn = pick([0, 0.2]); }
      R.refuse = rnd() < 0.2 ? 0.7 : 0;
      if (rnd() < 0.5) R.tick();
      R.step(1 + Math.floor(rnd() * 8)); await R.deliver(rnd() < 0.5); R.refuse = 0;
    } else if (d < 0.86) await w.go(pick([50, 300, 700, 1500, 1500, 4000]));
    else if (d < 0.9) R.deafTill = now() + pick([300, 1200, 2500]);
    else if (d < 0.92) R.setMode(pick(Object.keys(PRESS)));
    else if (d < 0.935) { R.control = false; w.push([w.T.ACCESS, { access: w.O.Access.LISTEN, reason: 6 }]); R.tick(); await R.deliver(false); if (!w.s.access) mark('control was lost'); }
    else if (d < 0.95) { w.s.giveControl(); mark('control was given back'); }
    else if (d < 0.965) w.s.askControl();
    else if (d < 0.985) { const k = { psk: 3, olivia: 4, cw: 1 }[R.mode]; if (k && !R.S.dt && !R.S.ol && !R.S.cw) R.send('B', k, 1, 30); }
    else {
      w.s.lost('lost'); await settle(); left = [];
      if (w.reqs.some(q => !q.end)) bad('a request did not end with the link');
      const m = R.mode; await w.connect(); R.setMode(m); w.log.length = 0; checked = 0; mark('the link dropped');
    }
    if (rnd() < 0.6) await w.go(pick([50, 50, 100, 300])); else if (rnd() < 0.8) await settle(2);
    check();
  }
  // the radio answers everything now, and nothing more is pressed
  const quiet = async ms => { R.deafTill = R.lose = R.loseIn = R.refuse = 0; await w.go(ms); };
  w.op++; await quiet(3500); check();
  if (w.reqs.some(q => !q.end && now() - q.t > 2000)) bad('a request never ended');   // a form's pieces go on
  if (last) for (const q of w.reqs) if (q.start && q.end === 'back' && q.op > Math.max(last.op, w.soft === undefined ? -1 : w.soft)) bad('a start pressed after the last Stop was taken back: ' + q.start);
  // one more Stop, answered, always ends at an idle radio and an idle button, and nothing goes out by itself after it
  const ids = mustEnd(), end = ends();
  w.app.esc(); await quiet(2500);
  for (const s of R.live()) if (ids.includes(s.id)) bad('the radio sends after the last Stop: ' + s.k);
  if (w.hub.sending() && !R.tx) bad('still shows ' + w.label() + ' after the last Stop');
  if (R.control && ((end && R.values[0x4220]) || R.auto)) bad('the last Stop left ' + (R.auto ? 'automatic replies' : 'the APRS beacon') + ' on');
  return stops;
}

test('150 random orders of presses, Stops, answers, refusals, losses, modes and links: nothing starts after a Stop, every send has its stop on the button, and the Stop ends it', async () => {
  const found = new Map(); let stops = 0;
  for (let seed = 201; seed <= 350; seed++) stops += await order(seed, what => { if (!found.has(what)) found.set(what, []); found.get(what).push(seed); });
  assert.deepEqual([...found].map(([what, seeds]) => what + ' (seeds ' + [...new Set(seeds)].slice(0, 5).join(', ') + ')'), []);
  assert.ok(stops > 350, stops + ' Stops');
});
