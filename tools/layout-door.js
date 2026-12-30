// What tools/layout-check.js runs before the page's own scripts to show it as it is inside Dashboard: window.radioPage, the
// way Dashboard makes it (app/connector/src/page.rs is the real other end), with the demo radio behind it. The radio
// answers as the connector lets it: page_rule's list of what the page may send, HELLO_ACK without what it may not use,
// control from the start. The root wears Dashboard's words (data-look, data-units) before anything is drawn.
// With window.doorWhole it is the connector on this computer's cable: near_rule, and HELLO_ACK without SHUT. The page may
// send there: all but the encryption keys and the firmware's own messages goes through.
// LISTS, HAND, REMOTE_CAPS: page.rs and hub.rs. Model 1, board 0 is the pretended radio's: one we have no front panel for.
'use strict';
const door = () => {
  const root = window, d = { onmessage: null, onback: null, files: true };   // files: a newer Dashboard's word; from away the page shows none all the same
  let radio = null, dec = null, open = false;
  const say = m => setTimeout(() => { if (d.onmessage) d.onmessage(m); }, 0);
  const b64 = b => { let s = ''; for (const x of b) s += String.fromCharCode(x); return btoa(s); };
  const start = () => {
    const O = root.Oproto, R = root.OprotoDemo.DemoRadio;
    const whole = root.doorWhole, r = radio = new R(whole ? {} : { model: 1, variant: 0 }); dec = new O.Decoder();
    if (whole) { if (Math.floor(r.caps / 2 ** 19) % 2) r.caps -= 2 ** 19; r.caps2 |= O.Cap2.HAND | O.Cap2.WATTS; }
    else r.caps &= O.Cap.STATE | O.Cap.METERS | O.Cap.SPECTRUM | O.Cap.TEXT | O.Cap.MEMORIES | O.Cap.AUDIO | O.Cap.CHANNELS | O.Cap.FT8 | O.Cap.JS8;
    if (!whole) { r.caps |= O.Cap.AUDIO; r.caps2 = O.Cap2.HAND; }
    const reply = r.reply;
    r.reply = function (type, seq, f) {
      if (type === O.T.HELLO_ACK) { f = Object.assign({}, f, { access: 2 }); setTimeout(() => { r.access = 2; }, 0); }
      return reply.call(r, type, seq, f);
    };
    root.demoRadio = r;
    r.connect(b => say(b64(b)));
    setInterval(() => r.tick(performance.now()), 10);
  };
  // page.rs near_rule: true where it says no
  const near = f => f.type >= 0xA0 && f.type <= 0xA2 || f.type >= 0xB6 && f.type <= 0xBC;
  // hub.rs remote_rule with sending off
  const may = (O, f) => {
    const T = O.T, p = f.payload, u16 = p[0] | p[1] << 8;
    if ([T.HELLO, T.BYE, T.PING, T.PONG].includes(f.type)) return true;
    if (f.type === T.STATE_GET || f.type === T.CHAN_INFO_GET) return !p.length;
    if (f.type === T.MEM_GET) return p.length === 2;
    if (f.type === T.CHAN_READ) return p.length === 4;
    if (f.type === T.SUBSCRIBE) return p.length === 4 && p[0] >= 1 && p[0] <= 5;
    if (f.type === T.SET_GET || f.type === T.SET_VALUE) return u16 === 4154 || u16 === 16688;
    if (f.type === T.CONTROL) return p.length === 1;
    if (f.type === T.STATE_SET) return !(p[0] & ~0x4D) && !!(p[0] & 0x0D);
    return f.type === T.PTT && p[0] === 0;
  };
  d.send = m => setTimeout(() => {
    const O = root.Oproto;
    if (typeof m === 'object') { if (m.open) { if (!open) { open = true; start(); } say({ up: true, home: !!root.doorHome, whole: !!root.doorWhole, writes: !!root.doorWhole, model: 6 }); } return; }
    if (!open) return;
    for (const f of dec.feed(Uint8Array.from(atob(m), c => c.charCodeAt(0)), performance.now())) {
      if (root.doorWhole && near(f)) radio.error(O.Err.NOT_ON_LINK, f.type, f.seq, 2);
      else if (root.doorWhole || may(O, f)) radio.handle(f, performance.now());
      else radio.error(O.Err.NOT_ON_LINK, f.type, f.seq, 4);
    }
  }, 0);
  root.radioPage = d;
  const dress = () => { const e = document.documentElement; if (!e) return false; e.dataset.look = 'night'; e.dataset.units = 'mi ft nm'; return true; };
  if (!dress()) new MutationObserver((_, o) => { if (dress()) o.disconnect(); }).observe(document, { childList: true });
};
exports.script = '(' + door + ')()';

// The band on top, at any size: nothing in it on anything else or past its end.
exports.strip = String.raw`(() => {
  const s = document.getElementById('strip'), out = [], n = Math.round, name = e => e.id ? '#' + e.id : e.classList[0] ? '.' + e.classList[0] : '"' + e.textContent.trim() + '"';
  if (!s.getClientRects().length) return out;
  const seen = e => e.checkVisibility({ visibilityProperty: true }) && e.getBoundingClientRect().width > 0;
  const parts = [...s.querySelectorAll('#dial, #freq, .unit, .tune button, .sheet-btns button, #smeter, .slot, .scr-status button, .scr-sub > *')].filter(e => seen(e) && !e.closest('.sheet'));
  const R = parts.map(e => [e, e.getBoundingClientRect()]), box = s.getBoundingClientRect();
  const p = document.querySelector('.ptt-row').getBoundingClientRect(), end = p.width && p.top < box.bottom - 1 && p.left > 1 ? Math.min(box.right, p.left) : box.right;
  for (const [e, r] of R) if (r.right > end + 1 || r.bottom > box.bottom + 1 || r.top < box.top - 1) out.push('in the band ' + name(e) + ' stands past its edge');
  for (let i = 0; i < R.length; i++) for (let j = i + 1; j < R.length; j++) {
    const [a, x] = R[i], [b, y] = R[j];
    if (a.contains(b) || b.contains(a) || (a.closest('.dial') && b.closest('.dial') && !b.matches('.unit'))) continue;
    if (Math.min(x.right, y.right) - Math.max(x.left, y.left) > 1 && Math.min(x.bottom, y.bottom) - Math.max(x.top, y.top) > 1) out.push('in the band ' + name(b) + ' stands on ' + name(a));
  }
  return out;
})()`;

// A page inside Dashboard: no key there that can't work, none cut off, the waterfall most of Radio, FT8's and JS8's tools in one row.
exports.page = view => String.raw`(() => {
  const out = [], view = '${view}', q = s => document.querySelector(s), n = Math.round, away = PmrNav.away(view), name = e => (e.id ? '#' + e.id : e.tagName.toLowerCase()) + ' "' + e.textContent.trim().slice(0, 14) + '"';
  const seen = e => e.checkVisibility({ visibilityProperty: true }) && e.getBoundingClientRect().height > 0, say = f => out.push('inside Dashboard: ' + f);
  // on the cable these wait for something else than the cable, as in the app: a file, a line in the log, a picture, a call, a mode
  const WAITS = ', #pn-keys *, #ch-write, #ch-tools *, #ch-export, #ch-chirp, #ch-import, #ch-backup, #ch-restore, #set-search, #set-backup, #set-restore, #sweep-save, #sweep-csv, #tun-on, #log-export, #log-pota, #sstv-save, #sstv-arm, #wspr-start, #wspr-one, #kbd-text, #kbd-send, #kbd-queue, #js8-as, #dfu-start';
  const now = document.body.dataset.view;
  if (now !== (away ? 'operate/receive' : view)) say('its address shows ' + now);
  const d = document.documentElement;
  if (d.scrollWidth > innerWidth + 1 || d.scrollHeight > innerHeight + 1) say('the page scrolls');
  for (const e of document.querySelectorAll('button, select, input, textarea')) if (e.disabled && seen(e) && !e.matches('#sb-power, table.chans *' + (window.doorWhole ? WAITS : '')) && !/^\d: empty$/.test(e.textContent)) say('a key that cannot work: ' + name(e));
  if (!window.doorWhole) for (const e of document.querySelectorAll('input[type=file]')) if (seen(e.closest('label') || e)) say('a file is asked for: ' + name(e));
  for (const a of document.querySelectorAll('a[href^="#"]')) if (seen(a) && PmrNav.away(a.getAttribute('href').slice(1))) say('a way to a page that cannot work: ' + a.textContent);
  for (const e of document.querySelectorAll('.view:not([hidden]) button, .view:not([hidden]) select')) if (seen(e)) for (let p = e.parentElement; p && !p.matches('.col'); p = p.parentElement) {
    const o = getComputedStyle(p).overflowY; if (o === 'auto' || o === 'scroll') break;
    const r = e.getBoundingClientRect(), b = p.getBoundingClientRect(); if (o === 'hidden' && (r.top < b.top - 1 || r.bottom > b.bottom + 1)) { say('cut off: ' + name(e)); break; }
  }
  if (q('#dash-ctl').textContent !== (window.doorWhole ? 'You have control' : 'Listen and tune')) say('the control key says ' + q('#dash-ctl').textContent);
  if (now === 'operate/receive') {
    const w = q('#waterfall').getBoundingClientRect(), s = q('.scope-col').getBoundingClientRect();
    if (w.width < innerWidth - 2) say('the waterfall is ' + n(w.width) + ' of ' + innerWidth + ' wide');
    if (s.height < innerHeight * 0.65 || w.height < innerHeight * 0.38) say('the waterfall is ' + n(w.height) + ' px high of ' + innerHeight);
  }
  for (const t of document.querySelectorAll('.m-tray')) if (seen(t)) { const y = [...t.children].filter(seen).map(e => { const r = e.getBoundingClientRect(); return (r.top + r.bottom) / 2; }); if (Math.max(...y) - Math.min(...y) > 12) say('the tools take two rows'); }
  for (const m of document.querySelectorAll('.ft8-mk.t, .js8-mk')) if (seen(m)) { const c = getComputedStyle(m).borderLeftColor.match(/[\d.]+/g).map(Number); if (c[0] > 150 && c[0] > 1.6 * c[1] && c[0] > 1.6 * c[2]) say('a red mark while nothing is sent'); }
  return out;
})()`;

// How a page looks, at every size and a phone's too: all words in sight, each inside its key and none on others, no key on
// another, nothing squeezed into a column of single words, no row that goes on past the edge without a sign (data-more),
// no empty band on top; and the TX lock in sight.
exports.looks = String.raw`(async () => {
  const out = new Set(), n = Math.round, say = f => out.add('inside Dashboard: ' + f), words = e => [...e.childNodes].filter(t => t.nodeType === 3 && t.textContent.trim());
  const name = e => (e.id ? '#' + e.id : e.classList[0] ? '.' + e.classList[0] : e.tagName.toLowerCase()) + ' "' + (e.value && e.matches('input') ? e.value : e.textContent.trim()).slice(0, 14) + '"';
  const app = document.getElementById('app'), LEFT = 'option, .sheet:not(.open), .wf-marks, .ft8-mk, .js8-mk, [aria-hidden=true].wf-in *', cs = new Map(), css = e => cs.get(e) || cs.set(e, getComputedStyle(e)).get(e);
  const seen = e => e.checkVisibility({ visibilityProperty: true, opacityProperty: true }) && e.getBoundingClientRect().width > 1 && !e.closest(LEFT);
  // the part of a box that is in sight; and what cuts it at the side
  const inSight = (e, r) => {
    let b = { left: r.left, right: r.right, top: r.top, bottom: r.bottom }, cut = null;
    for (let q = e; q && q !== document.body; q = q.parentElement) {
      const c = css(q), x = c.overflowX, y = c.overflowY;
      if (x === 'visible' && y === 'visible') continue;
      const o = q.getBoundingClientRect(), side = r.right > o.right + 1.5 || r.left < o.left - 1.5;
      if (side && !cut && x !== 'visible') cut = [q, /auto|scroll/.test(x) ? 'scrolls' : c.textOverflow === 'ellipsis' ? 'dots' : 'cut'];
      b = { left: Math.max(b.left, o.left), right: Math.min(b.right, o.right), top: Math.max(b.top, o.top), bottom: Math.min(b.bottom, o.bottom) };
    }
    return [b, cut];
  };
  const shut = e => { for (let q = e.parentElement; q && q !== app; q = q.parentElement) if (css(q).overflowY !== 'visible' && q.getBoundingClientRect().height < 2) return true; return false; };
  const unsaid = () => [...document.querySelectorAll('.ch-wrap, .wide, .dash-tabs, .subtabs')].some(b => b.clientWidth && !b.scrollLeft && b.scrollWidth > b.clientWidth + 2 && !b.matches('[data-more]'));
  for (let i = 0; i < 12 && unsaid(); i++) await new Promise(r => setTimeout(r, 50));   // a table that only just came in
  const T = [], K = [], pw = document.getElementById('sb-power'), was = [pw.textContent, pw.getAttribute('aria-label')];
  const tm = document.getElementById('tmem'), th = tm.hidden, row = document.createElement('tr');   // the tuner's memory, which this radio has not
  if (document.body.dataset.view === 'settings/radio') { tm.hidden = false; row.innerHTML = '<td>12</td><td>160 m</td><td class="hz">28.500.000</td><td>Antenna</td><td>127</td><td>127</td><td>1.25</td><td><button>Clear</button></td>'; document.getElementById('tmem-rows').append(row); for (let i = 0; i < 20 && !tm.querySelector('[data-more]'); i++) await new Promise(r => setTimeout(r, 50)); }
  pw.textContent = 'Step 5'; pw.setAttribute('aria-label', 'Power: Step 5');   // a radio with steps has the longest words
  for (const e of app.querySelectorAll('button, .button-like')) if (seen(e) && e.scrollWidth > e.clientWidth + 1 && e.clientWidth) say('words wider than their key: ' + name(e));
  [pw.textContent] = was; if (was[1] === null) pw.removeAttribute('aria-label'); else pw.setAttribute('aria-label', was[1]);
  for (const e of app.querySelectorAll('*')) {
    if (e.matches('button, select, summary, input:not([type=hidden], [type=radio], [type=file])') && seen(e)) { const [b] = inSight(e, e.getBoundingClientRect()); if (b.right - b.left > 1 && b.bottom - b.top > 12) K.push([e, b]); }
    if (e.closest('canvas, svg, script, style') || !words(e).length || !seen(e)) continue;
    const rg = document.createRange(), R = words(e).flatMap(t => { rg.selectNodeContents(t); return [...rg.getClientRects()]; }).filter(r => r.width > 1);
    if (!R.length) continue;
    const all = { left: Math.min(...R.map(r => r.left)), right: Math.max(...R.map(r => r.right)), top: Math.min(...R.map(r => r.top)), bottom: Math.max(...R.map(r => r.bottom)) };
    const key = e.closest('button, a, summary'), k = key && key.getBoundingClientRect(), [b, cut] = inSight(e, all);
    if (k && (all.right > k.right + 1 || all.left < k.left - 1)) say('words wider than their key: ' + name(key));
    if (cut && !shut(e)) {   // scrolled up or down out of sight it counts all the same
      if (cut[1] === 'cut' || cut[1] === 'dots' && key) say('words cut off: ' + name(e));
      else if (cut[1] === 'scrolls' && !cut[0].closest('[data-more]')) say('goes on past the edge with no sign of it: ' + name(cut[0].matches('.view, .col') ? e : cut[0]).replace(/ ".*/, ''));
    }
    const lines = new Set(R.map(r => n(r.top))).size;
    if (lines > 2 && all.right - all.left < 72) say('squeezed into ' + n(all.right - all.left) + ' px, ' + lines + ' lines: ' + name(e));
    for (const r of R) { const [v] = inSight(e, r); if (v.right - v.left > 1 && v.bottom - v.top > 1) T.push([e, v]); }
  }
  const on = (p, q, by) => Math.min(p.right, q.right) - Math.max(p.left, q.left) > by && Math.min(p.bottom, q.bottom) - Math.max(p.top, q.top) > by;
  const top = ([e, r]) => { const h = document.elementFromPoint((r.left + r.right) / 2, (r.top + r.bottom) / 2); return !!h && (h === e || e.contains(h) || h.contains(e)); };   // not under a part that stays while the page scrolls
  const TT = T.filter(top), KK = K.filter(([e]) => !e.closest('.pn-group'));
  for (let i = 0; i < TT.length; i++) for (let j = i + 1; j < TT.length; j++) { const [a, p] = TT[i], [b, q] = TT[j]; if (a !== b && on(p, q, 3)) say('words on words: ' + name(a) + ' and ' + name(b)); }
  const stays = e => { for (let q = e; q && q !== app; q = q.parentElement) if (css(q).position === 'sticky') return true; return false; };
  for (let i = 0; i < KK.length; i++) for (let j = i + 1; j < KK.length; j++) { const [a, p] = KK[i], [b, q] = KK[j]; if (!a.contains(b) && !b.contains(a) && on(p, q, 2) && !stays(a) && !stays(b)) say('a key on a key: ' + name(a) + ' and ' + name(b)); }
  const free = e => {   // under a part that stays at the foot: scrolled up, is it out from under it?
    const was = []; for (let q = e.parentElement; q; q = q.parentElement) was.push([q, q.scrollTop, q.scrollLeft]);
    e.scrollIntoView({ block: 'start' }); const r = e.getBoundingClientRect(), y = Math.min(r.bottom - 4, (r.top + r.bottom) / 2);
    const yes = [r.left + 4, r.right - 4].every(x => { const h = document.elementFromPoint(x, y); return !h || h === e || e.contains(h) || h.contains(e); });
    for (const [q, t, l] of was) { q.scrollTop = t; q.scrollLeft = l; }
    return yes;
  };
  for (const [e, b] of KK) for (const x of [b.left + 4, b.right - 4]) {
    const h = document.elementFromPoint(x, (b.top + b.bottom) / 2);
    if (h && h !== e && !e.contains(h) && !h.contains(e) && !h.closest('.ptt-row, #strip') && !(stays(h) && free(e))) { say('a key with something over it: ' + name(e) + ', under ' + name(h).replace(/ ".*/, '')); break; }
  }
  const first = document.getElementById('strip').getBoundingClientRect(); if (first.height && first.top > 1.5) say('an empty band on top, ' + n(first.top) + ' px');
  if (window.doorWhole) { const k = document.getElementById('tx-lock'), r = k.getBoundingClientRect(); if (k.hidden || !r.width || r.right > innerWidth + 1 || r.bottom > innerHeight + 1 || !top([k, r])) say('the TX lock key is not in sight'); }
  row.remove(); tm.hidden = th;
  return [...out];
})()`;

// On the cable: the menu's pages, the keys that send, the TX lock, channels to change.
exports.cable = String.raw`(async () => {
  const out = [], $ = id => document.getElementById(id), later = () => new Promise(r => setTimeout(r, 150)), seen = e => e.checkVisibility();
  const tiles = [...document.querySelectorAll('.menu-tile')];
  if (tiles.length !== 14 || tiles.some(t => PmrNav.away(t.dataset.addr))) out.push('the menu has ' + tiles.map(t => t.textContent).join(', '));
  const SENDS = { 'operate/receive': ['#ptt', '#tx-lock'], 'digital/ft8': ['#ft8-enable', '#ft8-msgs'], 'operate/panel': ['#ptt'], 'digital/pictures': ['#sstv-arm'], 'digital/keyboard': ['#kbd-send'], 'digital/wspr': ['#wspr-start'] };
  for (const [view, ids] of [['operate/receive', []], ['operate/satellites', ['sats']], ['operate/panel', ['pn-keys']], ['digital/pictures', ['pic']], ['digital/keyboard', []], ['digital/wspr', []], ['digital/ft8', ['ft8-mode', 'ft8-clock']],
    ['digital/js8', ['js8-mode', 'js8-set']], ['settings/radio', ['set-read']], ['radio/gps', ['gps']], ['radio/sweep', ['sweep']], ['channels/channels', ['ch-write', 'ch-world-open']]]) {
    location.hash = '#' + view; await later();
    for (const id of ids) if (!seen($(id))) out.push(id + ' does not show');
    for (const s of SENDS[view] || []) if (!document.querySelector(s) || !seen(document.querySelector(s))) out.push(view + ' does not offer its sending: ' + s);
      else { const e = document.querySelector(s), b = e.getBoundingClientRect(), at = document.elementFromPoint((b.left + b.right) / 2, b.bottom - 4); if (!at || !(e === at || e.contains(at))) out.push(view + ': out of sight or covered: ' + s); }
  }
  if (!document.querySelector('#ch-table tbody tr')) { $('ch-read').click(); for (let i = 0; i < 80 && !document.querySelector('#ch-table tbody tr'); i++) await later(); }
  if (![...document.querySelectorAll('#ch-table tbody tr:first-child input')].some(e => seen(e) && !e.disabled)) out.push('the channels take no change');
  location.hash = '#operate/receive'; await later();
  const k = $('ptt').getBoundingClientRect(), foot = document.querySelector('.dash-foot').getBoundingClientRect();
  if (k.right > innerWidth + 1 || k.bottom > innerHeight + 1 || Math.min(k.bottom, foot.bottom) - Math.max(k.top, foot.top) > 1) out.push('Hold to transmit stands on the bar, or past the edge');
  return out;
})()`;

// Receive's key, the menu, the channels as a list to read, Dashboard's own colours.
exports.keys = String.raw`(async () => {
  const out = [], $ = id => document.getElementById(id), later = () => new Promise(r => setTimeout(r, 150)), root = document.documentElement;
  location.hash = '#operate/receive'; await later();
  const wf = () => $('waterfall').getBoundingClientRect().height, was = wf(), foot = document.querySelector('.dash-foot').getBoundingClientRect().top;
  if ($('rx-vol').checkVisibility()) out.push('Receive shows before its key is pressed');
  $('sb-rx').click(); await later();
  for (const id of ['rx-vol', 'rx-sql', 'rxa-play']) { const e = $(id), r = e.getBoundingClientRect(); if (e.disabled || !e.checkVisibility()) out.push(id + ' is not there to use'); }
  if ($('rx-vol').getBoundingClientRect().bottom > foot) out.push('Volume stands under the bar');
  if (wf() < 60) out.push('with Receive open the waterfall is ' + Math.round(wf()) + ' px high');
  $('sb-rx').click(); await later();
  if (Math.abs(wf() - was) > 1) out.push('Receive does not close');
  $('dash-menu').click(); await later();
  const tiles = [...document.querySelectorAll('.menu-tile')];
  if (tiles.length !== 7 || tiles.some(t => PmrNav.away(t.dataset.addr))) out.push('the menu has ' + tiles.map(t => t.textContent).join(', '));
  if ([...document.querySelectorAll('.menu-foot button')].some(b => b.checkVisibility())) out.push('the menu shows Disconnect or Theme');
  $('dash-menu').click();
  location.hash = '#channels/channels'; await later();
  if (!document.querySelector('#ch-table tbody tr')) { $('ch-read').click(); for (let i = 0; i < 80 && !document.querySelector('#ch-table tbody tr'); i++) await later(); }
  const cells = [...document.querySelectorAll('#ch-table tbody tr:first-child :is(input, select)')].filter(e => e.checkVisibility());
  if (!cells.length || cells.some(e => !e.disabled)) out.push('the channels are not a list to read: ' + cells.filter(e => !e.disabled).length + ' of ' + cells.length + ' fields take a change');
  const tops = [...document.querySelectorAll('#ch-tools > label')].filter(e => e.checkVisibility()).map(e => e.getBoundingClientRect().top);
  if (tops.length !== 4 || Math.max(...tops) - Math.min(...tops) > 12) out.push('the four choices over the channels are not in one row');
  location.hash = '#operate/receive'; await later();
  root.style.setProperty('--sheet', 'rgb(1, 2, 3)');
  if (getComputedStyle($('strip')).backgroundColor !== 'rgb(1, 2, 3)') out.push('Dashboard\'s colour of the sheet is not taken');
  root.style.removeProperty('--sheet');
  return out;
})()`;
