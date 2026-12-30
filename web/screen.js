/* dash-screen: the virtual screen (docs/app-dashboard.md § 2, § 8 job 2). Wider than 40rem the strip becomes the radio's
 * screen, with the scope under it in the same box: a status line whose items are buttons (the mode, the VFO, the filter
 * and power open their sheets as popups; NR and NB open the DSP view), the frequency by digit (a click or tap picks a
 * digit; the wheel or a drag over a digit tunes that digit; with the dial focused the up and down arrows tune the picked
 * digit, left and right pick another, and a typed digit opens the frequency field, where Enter sets it), the VFO, step
 * and split under it, and the S-meter in S units with dBm beside it, Forward and SWR in its place while keyed. Under 40rem
 * none of it shows: the phone keeps its strip. STATE carries no AGC, RIT, tuner state or the idle VFO's frequency
 * (docs/protocol.md, STATE and its flags), so the status line leaves those out until the radio sends them. */
(function (root) {
  'use strict';
  const MAX_HZ = 999999999, DRAG_PX = 12, PLACES = 9;
  // What each status button opens: a sheet of the strip (strip.js), or a view by its address (nav.js).
  const STATUS = { 'st-mode': ['sheet', 'mode'], 'st-vfo': ['sheet', 'freq'], 'st-filter': ['sheet', 'filter'],
    'st-nr': ['view', 'operate/receive'], 'st-nb': ['view', 'operate/receive'], 'st-pa': ['sheet', 'power'], 'sub-step': ['sheet', 'freq'] };

  // Hz -> the dial's characters: the MHz without leading zeros, then kHz and Hz in threes, the Hz smaller. Each digit
  // carries its place (10^place Hz); the dots carry none.
  function split(hz) {
    const s = String(Math.max(0, Math.round(hz))).padStart(7, '0'), out = [];
    for (let i = 0; i < s.length; i++) {
      const place = s.length - 1 - i;
      out.push({ ch: s[i], place, small: place < 3 });
      if (place === 6 || place === 3) out.push({ ch: '.', place: null, small: place === 3 });
    }
    return out;
  }
  const clamp = (v, lo, hi) => Math.max(lo, Math.min(hi, v));
  // One digit's tuning: n steps of 10^place Hz, kept between 0 and the dial's nine digits; the radio clamps to its range.
  const bump = (hz, place, n) => clamp(Math.round(hz) + n * Math.pow(10, place), 0, MAX_HZ);
  // The digit a step tunes: 10 Hz -> 1, 1 kHz -> 3, 12.5 kHz -> 4.
  const placeOf = step => clamp(Math.floor(Math.log10(step > 0 ? step : 1000) + 1e-9), 0, PLACES - 1);
  // A drag: every 12 px up is one step up, down one down; a wheel turn is one step, up tunes up.
  const dragSteps = dy => Math.trunc(-dy / DRAG_PX);
  const wheelSteps = dy => (dy < 0 ? 1 : dy > 0 ? -1 : 0);
  // A key on the focused dial: tune the picked digit, pick another (left is the higher place), or type a frequency.
  function keyAction(key, sel, top) {
    if (key === 'ArrowUp' || key === 'ArrowDown') return { tune: key === 'ArrowUp' ? 1 : -1 };
    if (key === 'ArrowLeft') return { sel: Math.min(top, sel + 1) };
    if (key === 'ArrowRight') return { sel: Math.max(0, sel - 1) };
    if (/^[0-9.]$/.test(key)) return { type: key };
    if (key === 'Enter') return { type: '' };
    return null;
  }
  // dBm -> S units, 6 dB each, S9 at -73 dBm up to 30 MHz and -93 dBm above (IARU Region 1's recommendation R.1);
  // and where the bar ends, S0 to S9 over the first 60 %, S9 to S9+60 over the rest.
  function sUnits(dbm, hz) {
    const over = dbm - (hz > 30e6 ? -93 : -73);
    const text = over > 0.5 ? 'S9+' + Math.round(over) : 'S' + clamp(Math.round(9 + over / 6), 0, 9);
    const frac = over <= 0 ? clamp((54 + over) / 54, 0, 1) * 0.6 : 0.6 + clamp(over, 0, 60) / 60 * 0.4;
    return { text, frac };
  }
  const SCALE = [['1', 1 / 9 * 0.6], ['3', 3 / 9 * 0.6], ['5', 5 / 9 * 0.6], ['7', 7 / 9 * 0.6], ['9', 0.6], ['+20', 0.6 + 0.4 / 3], ['+40', 0.6 + 0.8 / 3], ['+60', 1]];
  // The status line's texts, from what the strip's controls hold, STATE's flags and NOISE_STATE.
  function status(v) {
    const S = root.PmrStrip || (typeof require === 'function' ? require('./strip.js') : null);
    const l = S.labels(v), f = v.flags || 0, n = v.noise;
    return { mode: l.mode, vfo: f & 4 ? 'VFO B' : 'VFO A', filter: l.filter, pa: l.power === 'Power' ? 'PA' : 'PA ' + l.power.replace(/^Step /, ''),
      nr: n ? 'NR ' + (n.nr ? 'on' : 'off') : 'NR', nb: n ? 'NB ' + (n.nb ? 'on' : 'off') : 'NB', split: f & 2 ? 'on' : 'off', vfoLetter: f & 4 ? 'B' : 'A',
      rx: v.rit ? 'RIT ' + (v.rit > 0 ? '+' : '') + v.rit : v.xit ? 'XIT ' + (v.xit > 0 ? '+' : '') + v.xit : '' };
  }
  // A point typed at the cursor (from, to: what is picked) of the frequency box; null when it has one, as in the radio's entry
  function typePoint(value, from, to) {
    const a = value.slice(0, from), b = value.slice(to);
    return (a + b).includes('.') ? null : { value: a + '.' + b, at: from + 1 };
  }
  const placeName = p => (p >= 6 ? Math.pow(10, p - 6) + ' MHz' : p >= 3 ? Math.pow(10, p - 3) + ' kHz' : Math.pow(10, p) + ' Hz');
  const fmt = hz => split(hz).map(c => c.ch).join('');

  // The page: doc, the window (pmrTune, location, Date) and the strip's wiring (its show, open and sheets).
  function wire(doc, win, strip) {
    const g = id => doc.getElementById(id), dial = g('dial'), freq = g('freq');
    if (!dial || !freq || !g('strip')) return null;
    const wrap = dial.parentElement || dial.parent;
    let hz = null, flags = 0, rit = 0, xit = 0, sel = 3, pend = null, pendT = 0, noiseNow = null, drag = null;
    const may = () => !!(win.pmrTune && win.pmrTune.may());
    const picked = s => (s && s.selectedIndex >= 0 && s.options[s.selectedIndex] ? s.options[s.selectedIndex].text : '');
    function render() {
      const parts = hz === null ? null : split(hz);
      const top = parts ? parts.filter(c => c.place !== null).length - 1 : 8;
      sel = clamp(sel, 0, top);
      dial.innerHTML = (parts ? parts.map(c => (c.place === null ? '<span class="dot' + (c.small ? ' s' : '') + '">.</span>'
        : '<span class="d' + (c.small ? ' s' : '') + (c.place === sel ? ' sel' : '') + '" data-place="' + c.place + '">' + c.ch + '</span>')).join('')
        : '--.---.---') + '<span class="unit">MHz</span>';
      dial.setAttribute('aria-valuenow', hz === null ? '' : String(hz));
      dial.setAttribute('aria-valuetext', (hz === null ? 'no frequency yet' : fmt(hz) + ' MHz') + '; the picked digit tunes ' + placeName(sel));
      dial.setAttribute('aria-disabled', String(!may()));
      return top;
    }
    function labels() {
      const sb = g('sideband'), pl = g('power-label'), step = g('step');
      const v = status({ mode: picked(g('mode')), sideband: sb && sb.value ? picked(sb) : '', filter: picked(g('filter')),
        power: g('power') ? g('power').value : '', watts: !pl || /W/.test(pl.textContent), flags, rit, xit, noise: noiseNow });
      const set = (id, text, name) => { const b = g(id); if (b) { b.textContent = text; b.setAttribute('aria-label', name + ': ' + text); } };
      set('st-mode', v.mode, 'Mode'); set('st-vfo', v.vfo, 'VFO'); set('st-filter', v.filter, 'Filter');
      set('st-nr', v.nr, 'Noise reduction'); set('st-nb', v.nb, 'Noise blanker'); set('st-pa', v.pa, 'Power');
      if (g('sub-vfo')) g('sub-vfo').textContent = v.vfoLetter;
      if (g('sub-split')) {   // split on is said on every page; off, only where VFO and step are
        const e = g('sub-split'), box = e.closest && e.closest('.scr-sub');
        e.textContent = v.split; if (box) box.classList.toggle('split', v.split !== 'off');
      }
      const st = g('sub-step'), stepText = picked(step) || 'step';
      if (st) { st.innerHTML = 'step <b>' + stepText + '</b>'; st.setAttribute('aria-label', 'Step: ' + stepText); }
      if (win.pmrCaptions) win.pmrCaptions(v, hz);   // the front panel's captions (settings-ui.js)
      return v;
    }
    // Tune n steps of the digit at place, from the last frequency asked for while the radio's answer is on its way.
    function go(n, place) {
      if (!n || hz === null || !may()) return null;
      const fresh = pend !== null && win.Date.now() - pendT < 1500;
      const to = bump(fresh ? pend : hz, place, n);
      pend = to; pendT = win.Date.now(); hz = to; render();
      win.pmrTune.set({ rx_hz: to, by: 2 });   // app-hand: O.By.DIAL, as the radio's knob
      return to;
    }
    function type(ch) {
      if (!may()) return false;
      wrap.classList.toggle('typing', true);
      freq.focus();
      freq.value = ch;
      if (freq.setSelectionRange) freq.setSelectionRange(ch.length, ch.length);
      return true;
    }
    const placeAt = t => { const p = t && t.getAttribute ? t.getAttribute('data-place') : null; return p === null || p === undefined ? null : +p; };
    dial.addEventListener('pointerdown', e => {
      if (e.button) return;
      drag = { y: e.clientY, place: placeAt(e.target), moved: 0 };
      if (dial.setPointerCapture && e.pointerId !== undefined) dial.setPointerCapture(e.pointerId);
    });
    dial.addEventListener('pointermove', e => {
      if (!drag) return;
      const n = dragSteps(e.clientY - drag.y) - drag.moved;
      if (n && go(n, drag.place === null ? sel : drag.place) !== null) drag.moved += n;
    });
    const end = () => { if (drag && !drag.moved && drag.place !== null) { sel = drag.place; render(); } drag = null; };
    dial.addEventListener('pointerup', end);
    dial.addEventListener('pointercancel', () => { drag = null; });
    dial.addEventListener('wheel', e => {
      const n = wheelSteps(e.deltaY), p = placeAt(e.target);
      if (!n) return;
      if (e.preventDefault) e.preventDefault();
      go(n, p === null ? sel : p);
    }, { passive: false });
    dial.addEventListener('keydown', e => {
      const top = hz === null ? 8 : split(hz).filter(c => c.place !== null).length - 1;
      const a = keyAction(e.key, sel, top);
      if (!a) return;
      e.preventDefault(); e.stopPropagation();   // the page's own arrows tune by the step and change it; on the dial they act on the digit
      if (a.tune) go(a.tune, sel);
      if (a.sel !== undefined) { sel = a.sel; render(); }
      if (a.type !== undefined) type(a.type);
    });
    freq.addEventListener('blur', () => wrap.classList.toggle('typing', false));
    for (const id in STATUS) {
      const b = g(id);
      if (!b) continue;
      b.addEventListener('click', () => {
        const [kind, to] = STATUS[id];
        if (kind === 'view') win.location.hash = '#' + to;
        else if (strip) strip.show(root.PmrStrip ? root.PmrStrip.toggled(strip.open(), to) : to);
      });
    }
    const step = g('step');
    if (step) step.addEventListener('change', () => { sel = placeOf(+step.value); render(); labels(); });
    for (const ev of ['change', 'input']) g('strip').addEventListener(ev, labels);
    doc.addEventListener('keyup', labels);   // the page's left and right arrows change the step without a change event
    function state(st) {
      if (!st) return null;
      if (pend !== null && (st.rx_hz === pend || win.Date.now() - pendT >= 1500)) pend = null;
      if (pend === null) hz = st.rx_hz;
      flags = st.flags || 0; rit = st.rit_hz || 0; xit = st.xit_hz || 0;
      render(); labels();
      return hz;
    }
    function meters(m) {
      const dbm = m.signal_dbm_x10 / 10, s = sUnits(dbm, hz || 0), t = (id, x) => { const e = g(id); if (e && e.textContent !== x) e.textContent = x; };
      t('s-units', s.text); t('s-dbm', dbm.toFixed(0) + ' dBm');
      const fill = g('s-fill'); if (fill && fill.style) fill.style.width = (s.frac * 100).toFixed(1) + '%';
      const mt = g('smeter'); if (mt) mt.setAttribute('aria-valuetext', s.text + ', ' + dbm.toFixed(0) + ' dBm');
      t('s-fwd', (m.fwd_dw / 10).toFixed(1) + ' W'); t('s-swr', m.swr_x100 ? (m.swr_x100 / 100).toFixed(2) : '–');
      t('st-bat', (m.battery_mv / 1000).toFixed(2) + ' V');
      return s;
    }
    function noise(n) { noiseNow = n; return labels(); }
    // The page's G key, and a digit from menu.js's key map: the frequency field on the screen, when the screen shows (not on a phone).
    const typeIfShown = (ch = '') => (dial.offsetParent ? type(ch) : false);
    // The front panel's point: into the frequency box being typed in, else the box opened with it. False without control.
    function point() {
      if (!may()) return false;
      if (doc.activeElement !== freq) return type('.');
      const r = typePoint(freq.value, freq.selectionStart, freq.selectionEnd);
      if (r) { freq.value = r.value; freq.setSelectionRange(r.at, r.at); }
      return true;
    }
    const scale = g('s-scale');   // the S-meter's marks where sUnits puts them
    if (scale && scale.children) Array.from(scale.children).forEach((m, i) => { if (SCALE[i] && m.style) m.style.left = (SCALE[i][1] * 100).toFixed(1) + '%'; });
    render(); labels();
    return { state, meters, noise, type, typeIfShown, point, sel: () => sel, hz: () => hz, render };
  }

  const api = { MAX_HZ, DRAG_PX, STATUS, SCALE, split, bump, placeOf, dragSteps, wheelSteps, keyAction, sUnits, status, typePoint, wire,
    state: st => api.wired && api.wired.state(st), meters: m => api.wired && api.wired.meters(m), noise: n => api.wired && api.wired.noise(n) };
  if (typeof document !== 'undefined' && root.document === document) api.wired = wire(document, root, root.PmrStrip && root.PmrStrip.wired);
  root.PmrScreen = api;
  if (typeof module !== 'undefined' && module.exports) module.exports = api;
})(typeof window !== 'undefined' ? window : globalThis);
