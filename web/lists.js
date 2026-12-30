/* What the lists and the waterfall strips of the mode pages share (FT8, JS8, CW, Text, Pictures): how far away a grid is
 * and which way, Compact (one choice for the FT8 and JS8 lists), and the strip that grows with a tap. Both choices are
 * kept in this browser.
 * The strip's key and its picture are two boxes side by side in the page's grid, neither over the other: a tap on the
 * picture sets a tone and never the height, a tap on the key sets the height and never a tone. */
(function (root) {
  'use strict';
  // --- the way to a grid ------------------------------------------------------------------------------------
  // The middle of a grid of 4 or 6 characters, in degrees; null when it isn't one.
  function centre(grid) {
    const g = String(grid || '').trim().toUpperCase(), n = i => g.charCodeAt(i);
    if (!/^[A-R]{2}[0-9]{2}([A-X]{2})?$/.test(g)) return null;
    const lon = (n(0) - 65) * 20 - 180 + (n(2) - 48) * 2, lat = (n(1) - 65) * 10 - 90 + (n(3) - 48);
    return g.length === 6 ? { lat: lat + (n(5) - 65) / 24 + 1 / 48, lon: lon + (n(4) - 65) / 12 + 1 / 24 } : { lat: lat + 0.5, lon: lon + 1 };
  }
  // From one grid to another along the great circle: { km, deg }, deg null when they are the same place; null without both.
  function way(from, to) {
    const a = centre(from), b = centre(to), R = Math.PI / 180;
    if (!a || !b) return null;
    const p = a.lat * R, q = b.lat * R, d = (b.lon - a.lon) * R;
    const h = Math.sin((q - p) / 2) ** 2 + Math.cos(p) * Math.cos(q) * Math.sin(d / 2) ** 2, km = 2 * 6371 * Math.asin(Math.min(1, Math.sqrt(h)));
    const deg = Math.atan2(Math.sin(d) * Math.cos(q), Math.cos(p) * Math.sin(q) - Math.sin(p) * Math.cos(q) * Math.cos(d)) / R;
    return { km, deg: km < 0.5 ? null : (Math.round(deg) + 360) % 360 };
  }
  // The units of the program that holds this page (Dashboard's data-units, "mi ft nm"); by itself the page has km and m.
  const units = () => { const d = root.document; return (d && d.documentElement && d.documentElement.dataset && d.documentElement.dataset.units || '').split(/\s+/); };
  const LAND = { km: [1, 'km', 'km/h'], mi: [0.621371, 'mi', 'mph'], nm: [0.539957, 'nm', 'kn'] };   // how many to a km, the distance, the speed
  const land = () => { const u = units(); return LAND[['km', 'mi', 'nm'].find(w => u.includes(w)) || 'km']; };
  function far(km) {
    const [per, word] = land(), n = km * per;
    return (n < 10 && n % 1 ? n.toFixed(1) : String(Math.round(n)).replace(/\B(?=(\d{3})+$)/g, ',')) + ' ' + word;
  }
  const high = m => (units().includes('ft') ? Math.round(m / 0.3048) + ' ft' : m + ' m');
  const fast = kmh => { const [per, , word] = land(); return (kmh * per).toFixed(1) + ' ' + word; };
  const kms = v => (land() === LAND.mi ? (v * LAND.mi[0]).toFixed(3) + ' mi/s' : v.toFixed(3) + ' km/s');   // a satellite's: no knots there
  const unit = () => land()[1], toKm = n => n / land()[0], fromKm = km => km * land()[0];   // a distance typed in the unit shown
  const onUnits = f => { if (root.MutationObserver) new root.MutationObserver(f).observe(root.document.documentElement, { attributes: true, attributeFilter: ['data-units'] }); };
  const kmText = w => (w ? far(Math.round(w.km)) : '');
  const degText = w => (w && w.deg !== null ? String(w.deg).padStart(3, '0') + '°' : '');

  // --- a list whose new lines come on top --------------------------------------------------------------------
  // Drawn again from the top, it stays at the top; scrolled down, the line under your eye stays where it was. While a
  // finger is on the list it isn't drawn: the line under the finger is still the one it went down on when it lifts.
  const kidsOf = list => Array.from(list.children || []);
  const focused = () => (root.document && root.document.activeElement) || null;
  // Draws a list again without losing the focus in it: it goes back to the same line, or to the list when that line is
  // gone. Lost to the page, the next press of Space would key PTT (app.js: Space on the page itself is Hold to transmit).
  // Returns the line that has the keyboard's focus, if one does.
  function keep(list, draw) {
    const a = focused(), li = a && a !== list && list.contains && list.contains(a) ? kidsOf(list).find(c => c.contains(a)) : null, ring = !!li && a.matches(':focus-visible');
    list.textContent = ''; draw(list);
    let same = null;
    if (li) {
      same = li.dataset.k ? kidsOf(list).find(c => c.dataset.k === li.dataset.k) : null;
      const b = same && same.querySelector('button');
      if (b) b.focus({ preventScroll: true }); else { same = null; list.tabIndex = -1; list.focus({ preventScroll: true }); }
    }
    if (list.rove) list.rove();
    return ring ? same : null;
  }
  // A list of lines is one stop of the Tab key: the arrows, Home and End go through its lines, and the radio's dial
  // (the page's own arrows) stays where it is.
  function rove(list) {
    const all = () => Array.from(list.querySelectorAll ? list.querySelectorAll('button') : []);
    list.rove = () => { const r = all(), a = focused(), one = r.find(b => b === a) || r.find(b => b.classList.contains('on')) || r[0]; r.forEach(b => { b.tabIndex = b === one ? 0 : -1; }); };
    list.onkeydown = e => {
      const step = { ArrowDown: 1, ArrowUp: -1, Home: -Infinity, End: Infinity }[e.key], r = all();
      if (!step || e.ctrlKey || e.metaKey || e.altKey) return;
      e.preventDefault(); e.stopPropagation();
      if (r.length) { const i = r.indexOf(focused()); r[i < 0 ? 0 : Math.max(0, Math.min(r.length - 1, i + step))].focus(); list.rove(); }
    };
  }
  // A held Enter presses a key that sends once, as a tap does.
  const once = b => { b.onkeydown = e => { if (e.repeat && (e.key === 'Enter' || e.key === ' ')) e.preventDefault(); }; };
  function fill(list, draw) {
    if (list.finger) { list.waits = draw; return; }
    const top = list.scrollTop || 0, kids = () => kidsOf(list);
    const at = top > 4 ? kids().find(c => c.offsetTop + c.offsetHeight > top) : null, key = at && at.dataset.k, gap = at ? top - at.offsetTop : 0;
    const eye = keep(list, draw);
    const same = key && kids().find(c => c.dataset.k === key);
    list.scrollTop = same ? same.offsetTop + gap : 0;
    if (eye) eye.scrollIntoView({ block: 'nearest' });   // the line the keyboard is on stays in view
  }
  function hold(list) {
    const lift = () => setTimeout(() => { list.finger = false; const d = list.waits; list.waits = null; if (d) fill(list, d); }, 0);   // after the click
    list.onpointerdown = () => { list.finger = true; };
    list.onpointerup = list.onpointercancel = list.onpointerleave = () => { if (list.finger) lift(); };
  }

  // --- a key that sends, just moved ------------------------------------------------------------------------------
  // A note that comes, Edit opened or a line of words that grows moves the page, and a finger already on its way lands on
  // another key. A tap on a key that sends counts only when the key has stood where it is for STILL ms. Where each one
  // stands is read four times a second, and at the press itself, before the press moves anything (a text box let go does).
  const STILL = 500, MOVED = 'The keys had just moved, so nothing was sent. Tap it again.', watched = [];
  const clock = () => (root.performance && root.performance.now ? root.performance.now() : Date.now());
  function place(k) {
    const r = !(k.page && k.page.hidden) && k.key.getClientRects().length ? k.key.getBoundingClientRect() : { left: -1e4, top: -1e4 };
    if (Math.abs(r.left - k.x) > 4 || Math.abs(r.top - k.y) > 4) { k.x = r.left; k.y = r.top; k.at = k.now(); }
  }
  // steady(key, tell, now): what the key's onclick asks first. A press of Enter or Space on the key always counts.
  function steady(key, tell, now) {
    if (!key || !key.addEventListener || !key.getClientRects) return () => true;
    const k = { key, page: key.closest && key.closest('.view'), x: -1e4, y: -1e4, at: -Infinity, ok: true, now: now || clock };
    watched.push(k); place(k);
    if (watched.length === 1 && root.setInterval) { const h = root.setInterval(() => watched.forEach(place), 250); if (h && h.unref) h.unref(); }
    key.addEventListener('pointerdown', () => { place(k); k.ok = k.now() - k.at >= STILL; });
    return e => { if (!e || !e.detail || k.ok) return true; tell(MOVED); return false; };
  }

  // --- nothing is drawn for a page nobody sees -------------------------------------------------------------------
  // whenSeen(el, draw): draw, but while el's page is hidden only noted, and done once when the page opens, before it shows.
  function whenSeen(el, draw) {
    const page = root.MutationObserver && el && el.closest && el.closest('.view'); if (!page) return draw;
    let due = false;
    new root.MutationObserver(() => { if (due && !page.hidden) { due = false; draw(); } }).observe(page, { attributes: true, attributeFilter: ['hidden'] });
    return () => { if (page.hidden) due = true; else draw(); };
  }

  // --- the two choices -----------------------------------------------------------------------------------------
  const KEYS = { compact: 'pmr.compact', tall: 'pmr.strip.tall' };
  const SPEED = { short: 5, tall: 10 };   // CSS pixels a second
  function wire(doc, win) {
    const all = q => (doc.querySelectorAll ? Array.from(doc.querySelectorAll(q)) : []);
    const read = k => { try { return win.localStorage.getItem(KEYS[k]) === '1'; } catch (e) { return false; } };
    const keep = (k, on) => { try { win.localStorage.setItem(KEYS[k], on ? '1' : '0'); } catch (e) { /* kept for this page */ } };
    const now = { compact: read('compact'), tall: read('tall') };
    function show() {
      const r = doc.documentElement;
      r.dataset.compact = now.compact ? 'on' : 'off'; r.dataset.strip = now.tall ? 'tall' : 'short';
      for (const b of all('.compact-key')) b.setAttribute('aria-pressed', String(now.compact));
      for (const b of all('.wf-key')) {
        b.querySelector('span').textContent = now.tall ? 'Shorter' : 'Taller'; b.title = now.tall ? 'Put the waterfall back' : 'Three times as tall, twice as fast';
        const cv = doc.getElementById(b.dataset.for); if (cv && cv.fall) cv.fall.o.speed = now.tall ? SPEED.tall : SPEED.short;
      }
    }
    const flip = k => { now[k] = !now[k]; keep(k, now[k]); show(); };
    for (const b of all('.compact-key')) b.onclick = () => flip('compact');
    for (const b of all('.wf-key')) b.onclick = () => flip('tall');
    show();
    if (win.addEventListener) win.addEventListener('load', show);   // the pages' waterfalls are made after this file
    return { now, flip, show };
  }

  const api = { centre, way, kmText, far, high, fast, kms, unit, toKm, fromKm, onUnits, degText, fill, keep, rove, once, hold, steady, whenSeen, STILL, MOVED, wire, KEYS, SPEED };
  if (typeof document !== 'undefined' && root.document === document && document.querySelectorAll) api.wired = wire(document, root);
  root.PmrLists = api;
  if (typeof module !== 'undefined' && module.exports) module.exports = api;
})(typeof window !== 'undefined' ? window : globalThis);
