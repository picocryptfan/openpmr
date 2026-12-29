/* dash-menu: the menu, the popups and the keyboard map (docs/app-dashboard.md § 3, § 5, § 8 job 4). Wider than 40rem
 * Menu in the bar, F9 or Enter opens the menu under the bar, over the screen: a head, the radio's launcher and WSPR
 * as 13 tiles, four across, the first nine numbered 1 to 9, the side list's buttons, and a key line. The arrows move, Enter, F9, a tap or 1-9 open a
 * tile, Esc, F10 or a tap outside close it; Hold to transmit and Space stay live beside it. The strip's sheets are the
 * popups (strip.js): F1 Power, F3 Filter, F6 Mode. Digits type a frequency into the dial, [ and ] step through the
 * bar's dashboards, and Esc stops transmitting first (app.js), then closes a popup (strip.js), then goes back to Radio.
 * Under 40rem the phone shell stays as it was: none of this runs there. A classic script: in a page it wires the
 * menu; in Node it exports the tables and the key map for web/test. */
(function (root) {
  'use strict';
  const N = root.PmrNav || (typeof require === 'function' ? require('./nav.js') : null);
  // The tiles: the radio's app launcher (docs/screen-plan.md § 4), each opening a view of nav.js's GROUPS.
  const TILES = [
    { name: 'FT8 and FT4', addr: 'digital/ft8' }, { name: 'JS8', addr: 'digital/js8' }, { name: 'Text modes', addr: 'digital/keyboard' },
    { name: 'CW', addr: 'operate/cw' }, { name: 'Pictures', addr: 'digital/pictures' }, { name: 'Spots', addr: 'operate/spots' },
    { name: 'Satellites', addr: 'operate/satellites' }, { name: 'Channels', addr: 'channels/channels' }, { name: 'Log', addr: 'log/log' },
    { name: 'WSPR', addr: 'digital/wspr' }, { name: 'Settings', addr: 'settings/radio' }, { name: 'Radio', addr: 'radio/connection' }, { name: 'SWR sweep', addr: 'radio/sweep' },
  ];
  // Inside Dashboard on the cable the menu is the one way to these two from every page.
  const DASH_TILES = [{ name: 'Front panel', addr: 'operate/panel' }, { name: 'GPS', addr: 'radio/gps' }];
  const COLS = 4;
  const POPUP_KEYS = { F1: 'power', F3: 'filter', F6: 'mode' };   // the stock's USB keyboard: F1 PA, F3 BW, F6 MODE
  const FOOT = ['connect', 'demo', 'disconnect', 'theme'];       // the side list's buttons, carried in the menu's foot
  const MOVES = { ArrowLeft: -1, ArrowRight: 1, ArrowUp: -COLS, ArrowDown: COLS };
  // The arrows move from tile i; past an edge the selection stays.
  function move(i, key, n) {
    const d = MOVES[key], j = i + (d || 0), last = (n === undefined ? TILES.length : n) - 1;
    return d === undefined || j < 0 || j > last ? i : j;
  }
  // [ and ]: the dashboard before or after the one shown; from a page, ] gives the first and [ the last.
  function dashStep(current, dir) {
    const a = N.kept(N.DASH_TABS).map(t => t.addr), i = a.indexOf(current);
    if (i < 0) return dir > 0 ? a[0] : a[a.length - 1];
    return a[(i + dir + a.length) % a.length];
  }
  // A key -> what the page does, or null to leave it to the field, the button, strip.js or app.js.
  // c: { menu, popup, keyed, field, control, current } (menu open, a popup open, transmitting, focus in a text field,
  // focus on a button or link, the view shown).
  function keyAction(key, c) {
    if (c.field) return null;
    if (c.menu) {
      if (key === 'Escape') return c.keyed ? null : { act: 'close' };   // keyed: app.js stops transmitting first
      if (key === 'F10') return { act: 'close' };                       // MENU held
      if (/^[1-9]$/.test(key)) return { act: 'tile', arg: +key - 1 };
      if (key in MOVES) return { act: 'move', arg: key };
      if (key === 'F9' || (key === 'Enter' && !c.control)) return { act: 'pick' };
      if (POPUP_KEYS[key]) return { act: 'popup', arg: POPUP_KEYS[key] };   // the keys stay live beside the menu
      return null;
    }
    if (key === 'F9' || (key === 'Enter' && !c.control)) return { act: 'open' };
    if (POPUP_KEYS[key]) return { act: 'popup', arg: POPUP_KEYS[key] };
    if (/^[0-9.]$/.test(key)) return { act: 'digit', arg: key };
    if (key === '[' || key === ']') return { act: 'go', arg: dashStep(c.current, key === ']' ? 1 : -1) };
    if (key === 'Escape' && !c.keyed && !c.popup && c.current !== N.HOME) return { act: 'go', arg: N.HOME };
    return null;
  }

  // --- the page --------------------------------------------------------------------------------------------
  function wire(doc, win) {
    const $ = id => doc.getElementById(id);
    const btn = $('dash-menu'), pop = $('menu'), tiles = $('menu-tiles'), foot = $('menu-foot'), ptt = $('ptt');
    if (!btn || !pop || !tiles || !foot) return null;
    const wide = () => !win.matchMedia || win.matchMedia('(min-width: 40.0625rem)').matches;
    const shown = el => !!el && el.getClientRects().length > 0;
    const current = () => (N.page ? N.page.current() : null);
    const strip = () => root.PmrStrip && root.PmrStrip.wired;
    const sc = () => root.PmrScreen && root.PmrScreen.wired;
    let tilesHere, els;
    const make = () => { tiles.textContent = ''; tilesHere = N.kept(N.away('radio/connection') ? TILES.concat(DASH_TILES) : TILES); els = tilesHere.map((t, i) => {   // inside Dashboard: what works there
      const b = doc.createElement('button');
      b.type = 'button'; b.className = 'menu-tile'; b.dataset.addr = t.addr;
      if (i < 9) { const n = doc.createElement('span'); n.className = 'n'; n.textContent = String(i + 1); b.appendChild(n); }
      b.appendChild(doc.createTextNode(t.name));
      b.addEventListener('click', () => go(t.addr));
      tiles.appendChild(b);
      return b;
    }); };
    make(); N.onDash(() => { close(false); make(); });
    const proxies = FOOT.filter(id => $(id) && !N.away('radio/connection')).map(id => {   // inside Dashboard it connects by itself, and dark or light is Dashboard's
      const b = doc.createElement('button');
      b.type = 'button'; b.dataset.for = id;
      b.addEventListener('click', () => { $(id).click(); if (id === 'theme') mirror(); else close(false); });
      foot.appendChild(b);
      return b;
    });
    function mirror() {
      for (const b of proxies) { const r = $(b.dataset.for); b.hidden = r.hidden; b.disabled = r.disabled; b.textContent = r.textContent; }
    }
    let sel = 0;
    const focus = i => { sel = i; els[i].focus(); };
    function open() {
      const s = strip(); if (s && s.open()) s.show(null);
      mirror();
      const here = tilesHere.findIndex(t => t.addr === current());
      els.forEach((b, i) => (i === here ? b.setAttribute('aria-current', 'page') : b.removeAttribute('aria-current')));
      pop.hidden = false; btn.setAttribute('aria-expanded', 'true');
      focus(here >= 0 ? here : 0);
    }
    function close(refocus) {
      if (pop.hidden) return;
      pop.hidden = true; btn.setAttribute('aria-expanded', 'false');
      if (refocus) btn.focus();
    }
    function go(addr) {
      close(false);
      if (addr && addr !== current()) win.location.hash = '#' + addr;
    }
    btn.addEventListener('click', () => (pop.hidden ? open() : close(true)));
    win.addEventListener('hashchange', () => close(false));
    doc.addEventListener('pointerdown', e => {
      const t = e.target;
      if (!pop.hidden && !pop.contains(t) && !btn.contains(t) && !(ptt && ptt.contains(t))) close(false);
    });
    // In the capture phase, so a key the map takes never reaches app.js's tuning keys or strip.js's Esc.
    win.addEventListener('keydown', e => {
      if (e.defaultPrevented || e.ctrlKey || e.metaKey || e.altKey || !wide()) return;   // used already: an open question's Esc (ask.js)
      const t = e.target || {}, tag = t.tagName, s = strip();
      const a = keyAction(e.key, { menu: !pop.hidden, popup: !!(s && s.open()), keyed: !!ptt && ptt.getAttribute('aria-pressed') === 'true',
        field: ['INPUT', 'SELECT', 'TEXTAREA'].includes(tag) || !!t.isContentEditable, control: ['BUTTON', 'A', 'SUMMARY'].includes(tag), current: current() });
      if (!a) return;
      e.preventDefault(); e.stopPropagation();
      if (a.act === 'open') open();
      else if (a.act === 'close') close(true);
      else if (a.act === 'tile') { if (tilesHere[a.arg]) go(tilesHere[a.arg].addr); }
      else if (a.act === 'move') focus(move(els.includes(doc.activeElement) ? els.indexOf(doc.activeElement) : sel, a.arg, els.length));
      else if (a.act === 'pick') go(tilesHere[sel].addr);
      else if (a.act === 'go') go(a.arg);
      else if (a.act === 'popup') {
        const b = $('sb-' + a.arg);
        if (s && b && !b.disabled && shown($('strip'))) { close(false); s.show(a.arg); }
      } else if (a.act === 'digit') {
        const f = $('freq');
        if (f && !f.disabled && shown(f)) { close(false); f.focus(); f.value = a.arg; f.setSelectionRange(1, 1); }
        else if (sc() && sc().typeIfShown && sc().typeIfShown(a.arg)) close(false);   // dash-screen: off a phone the field shows only while typing on the screen
      }
    }, true);
    return { open, close, isOpen: () => !pop.hidden, get tiles() { return els; } };
  }

  const api = { TILES, COLS, POPUP_KEYS, FOOT, move, dashStep, keyAction, wire };
  if (typeof document !== 'undefined' && root.document === document) api.wired = wire(document, root);
  root.PmrMenu = api;
  if (typeof module !== 'undefined' && module.exports) module.exports = api;
})(typeof window !== 'undefined' ? window : globalThis);
