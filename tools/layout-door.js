// What tools/layout-check.js runs before the page's own scripts to show it as it is inside Dashboard: window.radioPage, the
// way Dashboard makes it (app/connector/src/page.rs is the real other end), with the demo radio behind it. The radio
// answers as the connector lets it: page_rule's list of what the page may send, HELLO_ACK without what it may not use,
// control from the start. The root wears Dashboard's words (data-look, data-units) before anything is drawn.
// With window.doorWhole it is the connector on this computer's cable: near_rule, HELLO_ACK without SHUT and SHUT2, and a
// change held back while a row that sends by itself is on.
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
    if (whole) { for (const b of [2, 5, 11, 14, 18, 19]) if (Math.floor(r.caps / 2 ** b) % 2) r.caps -= 2 ** b; r.caps2 = (r.caps2 | O.Cap2.HAND | O.Cap2.WATTS) & ~0x48; }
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
  // page.rs near_rule: what sends is refused, its stops are not; a change waits for a row left on. 0, or the refusal
  const SELF = [4127, 16928, 16932, 16890, 16793];
  const near = (O, f) => {
    const T = O.T, p = f.payload, u16 = p[0] | p[1] << 8, set = [T.SET_STEP, T.SET_VALUE, T.SET_TEXT].includes(f.type);
    if ([T.PTT, T.TUNER_CTL, T.FT8_SEND, T.JS8_SEND, T.SSTV_SEND, T.WSPR_CTL].includes(f.type)) return p[0] === 0 ? null : [O.Err.NOT_ON_LINK, 2];
    if (f.type === T.TEXT_SEND) return p[1] === O.TS.CLEAR ? null : [O.Err.NOT_ON_LINK, 2];
    if (f.type === T.KEY) return [O.Err.NOT_ON_LINK, 2];
    if (set && SELF.concat(16822).includes(u16)) return f.type === T.SET_VALUE && !(p[2] | p[3] | p[4] | p[5]) ? null : [O.Err.NOT_ON_LINK, 2];
    if (!set && ![T.STATE_SET, T.MEM_SET, T.CHAN_SET, T.FT8_CTL, T.FT8_CLOCK, T.FT8_STATION, T.JS8_CTL, T.VFO_CTL, T.SCAN_CTL, T.SAT_SET, T.SAT_CTL, T.TIME_SET, T.LOG_ADD, T.SAT_CLEAR, T.TUNER_MEM_CLEAR, T.RESTART].includes(f.type)) return null;
    const on = SELF.findIndex(i => { const m = radio.menu.find(x => x.item === i); return !!m && !!m.value; });
    return on < 0 ? null : [O.Err.BUSY, 0xE8 + on];
  };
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
      const no = root.doorWhole && near(O, f);
      if (no) radio.error(no[0], f.type, f.seq, no[1]);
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
  const now = document.body.dataset.view;
  if (now !== (away ? 'operate/receive' : view)) say('its address shows ' + now);
  const d = document.documentElement;
  if (d.scrollWidth > innerWidth + 1 || d.scrollHeight > innerHeight + 1) say('the page scrolls');
  for (const e of document.querySelectorAll('button, select, input, textarea')) if (e.disabled && seen(e) && !e.matches('#sb-power, table.chans *' + (window.doorWhole ? ', #pn-keys *, #ch-write, #ch-tools *, #set-search, #sweep-save, #tun-on' : ''))) say('a key that cannot work: ' + name(e));
  for (const e of document.querySelectorAll('input[type=file]')) if (seen(e.closest('label') || e)) say('a file is asked for: ' + name(e));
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

// On the cable: the menu's pages, channels to change, and a change held back by a row left on, with the key that turns it off.
exports.cable = String.raw`(async () => {
  const out = [], $ = id => document.getElementById(id), later = () => new Promise(r => setTimeout(r, 150)), r = window.demoRadio, seen = e => e.checkVisibility();
  const tiles = [...document.querySelectorAll('.menu-tile')];
  if (tiles.length !== 12 || tiles.some(t => PmrNav.away(t.dataset.addr))) out.push('the menu has ' + tiles.map(t => t.textContent).join(', '));
  for (const [view, ids] of [['operate/receive', []], ['operate/satellites', ['sats']], ['operate/panel', ['pn-keys']], ['digital/pictures', ['pic']], ['digital/ft8', ['ft8-mode', 'ft8-clock', 'ft8-call', 'ft8-station-set']],
    ['digital/js8', ['js8-mode', 'js8-set']], ['settings/radio', ['set-read']], ['radio/gps', ['gps']], ['radio/sweep', ['sweep']], ['channels/channels', ['ch-write', 'ch-world-open']]]) {
    location.hash = '#' + view; await later();
    for (const id of ids) if (!seen($(id))) out.push(id + ' does not show');
    for (const s of ['.picd-send', '#kbd-form', '#cw-form', '#ft8-enable', '#ft8-msgs', '#face', '#ptt:not(.on)']) for (const e of document.querySelectorAll(s)) if (seen(e)) out.push(view + ' offers a sending: ' + s);
  }
  if (!document.querySelector('#ch-table tbody tr')) { $('ch-read').click(); for (let i = 0; i < 80 && !document.querySelector('#ch-table tbody tr'); i++) await later(); }
  if (![...document.querySelectorAll('#ch-table tbody tr:first-child input')].some(e => seen(e) && !e.disabled)) out.push('the channels take no change');
  location.hash = '#operate/receive'; await later();
  const row = r.menu.find(m => m.item === 4127), hz = r.state ? r.state.rx_hz : 0; row.value = 1;
  $('up').click(); for (let i = 0; i < 10 && $('left-on').hidden; i++) await later();
  if (!seen($('left-on')) || !/CW beacon/.test($('left-on-say').textContent)) out.push('nothing says that the CW beacon is on');
  const b = $('left-on').getBoundingClientRect(), foot = document.querySelector('.dash-foot').getBoundingClientRect();
  if (b.right > innerWidth + 1 || b.bottom > foot.top + 1) out.push('the line about the beacon stands on the bar');
  $('left-on-off').click(); for (let i = 0; i < 10 && row.value; i++) await later();
  if (row.value) out.push('Turn it off leaves the CW beacon on');
  await later(); $('left-on-close').click(); await later();
  if (seen($('left-on'))) out.push('the line about the beacon does not close');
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
