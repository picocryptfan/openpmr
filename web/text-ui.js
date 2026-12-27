/* The Text modes dashboard (docs/app-dashboard.md § 4, "Text"): RTTY, PSK, Olivia, Contestia, NBEMS, NavTex, DSC, Hell
 * and APRS on one page with a mode switch. A radio line (frequency, mode, signal or Power and SWR while sending, band),
 * the switch, the decoder's state, the mode's pane, the macros and an audio waterfall from 0 to 3000 Hz cut from the
 * radio's spectrum. The panes are today's sections with their ids and their scripts (decoders-ui.js, olivia-ui.js,
 * nbems-ui.js): this file only switches them, says what each decoder reports, and fills the send line from a macro.
 * Page only: no decoder or protocol change. What the radio doesn't send (speed, SNR, AFC, squelch for these modes:
 * TEXT_STATE's speed is CW's only, docs/protocol.md) is said so, never made up. Hooks into app.js's pmrViews. */
(function () {
  'use strict';
  const O = window.Oproto, F = window.OprotoFt8, S = window.OprotoSpots;
  const $ = id => document.getElementById(id);
  const WF_HZ = 3000, MODE_KEY = 'pmr.text.mode', NOT_SENT = 'speed, SNR, AFC and squelch: not sent by the radio yet';
  // the switch: each mode, the pane (a section of today's page) that holds it, its text box, its send line, the
  // TEXT_SEND target of that line, the record types and the DECODER setting values (decoders.js DECODERS) it reads
  const MODES = [
    { id: 'rtty', name: 'RTTY', pane: 'kbd', rx: 'kbd-rtty', input: 'kbd-text', target: 2 },
    { id: 'psk', name: 'PSK', pane: 'kbd', rx: 'kbd-psk', input: 'kbd-text', target: 3 },
    { id: 'olivia', name: 'Olivia', pane: 'olivia', rx: 'olivia-rx', input: 'olivia-text', target: 4 },
    { id: 'contestia', name: 'Contestia', pane: 'olivia', rx: 'olivia-rx', input: 'olivia-text', target: 4 },
    { id: 'nbems', name: 'NBEMS', pane: 'nbems', rx: 'nbems-got' },
    { id: 'navtex', name: 'NavTex', pane: 'dec', rx: 'dec-list', types: ['navtex'], dec: [1] },
    { id: 'dsc', name: 'DSC', pane: 'dec', rx: 'dec-list', types: ['dsc', 'dsctext'], dec: [2, 3] },
    { id: 'hell', name: 'Hell', pane: 'dec', rx: 'dec-list', input: 'hell-text', target: 5, types: ['hell'], dec: [4] },
    { id: 'aprs', name: 'APRS', pane: 'dec', rx: 'dec-list', types: ['packet'], dec: [5] },
  ];
  // The macros: {ME} is My call, {CALL} is To. They fill the send line after what's there; nothing sends until Send.
  const MACROS = [['CQ', 'CQ CQ CQ DE {ME} {ME} {ME} K'], ['Answer', '{CALL} DE {ME} '], ['Over', '{CALL} DE {ME} K'],
    ['73', '{CALL} DE {ME} 73 SK'], ['My call', '{ME} ']];
  let session = null, state = null, meters = null, keyed = false, mode = MODES[0];
  const queued = {};   // the last TEXT_STATE by target
  const el = (tag, cls, text) => { const e = document.createElement(tag); if (cls) e.className = cls; if (text !== undefined) e.textContent = text; return e; };
  const kids = e => Array.from((e && e.children) || []);
  const mhz = hz => { const s = String(Math.round(hz)).padStart(7, '0'); return s.slice(0, -6) + '.' + s.slice(-6, -3) + '.' + s.slice(-3); };
  const on = (id, ev, f) => { const e = $(id); if (e && e.addEventListener) e.addEventListener(ev, f); };

  // --- the radio line --------------------------------------------------------------------------------------
  function drawLine() {
    const st = state || (session && session.state) || null;
    $('txt-f').textContent = st ? mhz(st.rx_hz) : '-';
    $('txt-rmode').textContent = st ? ((O.RADIO_MODES || [])[st.mode] || 'mode ' + st.mode) : '';
    const m = $('txt-meter');
    m.textContent = '';
    if (keyed) m.append('Power ', el('b', '', meters ? (meters.fwd_dw / 10).toFixed(1) + ' W' : '-'), ' SWR ', el('b', '', meters && meters.swr_x100 ? (meters.swr_x100 / 100).toFixed(1) : '-'));
    else m.append('Signal ', el('b', '', meters ? Math.round(meters.signal_dbm_x10 / 10) + ' dBm' : '-'));
    $('txt-rline').classList.toggle('sending', keyed);
    $('txt-band').textContent = st && S ? S.band(st.rx_hz) : '-';
  }

  // --- the decoder's state, by mode ------------------------------------------------------------------------
  const selected = id => { const s = $(id); const o = s && s.options ? s.options[s.selectedIndex] : null; return o ? o.text : ''; };
  function stateLine() {
    const p = $(mode.pane), out = [];
    if (!session || !session.connected) return mode.name + ': not connected.';
    if (p.hidden) return mode.name + ": this radio's firmware has no " + (mode.pane === 'olivia' ? 'Olivia or Contestia receiver' : 'decoder for it') + '.';
    if (mode.pane === 'kbd') {
      out.push(mode.name + " from the radio's decoder");
      const q = queued[mode.target];
      out.push('send queue ' + (q && q.queued ? q.queued + ' characters' : 'empty'));
    } else if (mode.pane === 'olivia') {
      const v = Number($('olivia-pair').value), name = selected('olivia-pair');
      out.push('Pair ' + (name || '-'), 'centre ' + ($('olivia-centre').value || '-') + ' Hz');
      if (name && (v >= 8) !== (mode.id === 'contestia')) out.push('the radio is set to ' + (v >= 8 ? 'Contestia' : 'Olivia') + ': pick a ' + mode.name + ' pair under Pair');
    } else if (mode.pane === 'nbems') {
      out.push('Forms are sent in PSK, a piece at a time as the queue takes it');
    } else {
      const v = Number($('dec-mode').value), n = kids($('dec-list')).filter(e => e.getAttribute && mode.types.includes(e.getAttribute('data-type'))).length;
      out.push("The radio's decoder: " + (selected('dec-mode') || '-'), n + (n === 1 ? ' record' : ' records'));
      if (!mode.dec.includes(v)) out.push('set Decoder to ' + (mode.id === 'dsc' ? 'DSC HF or DSC VHF' : mode.name) + ' to receive it');
    }
    if (mode.pane !== 'nbems') out.push(NOT_SENT);
    return out.join(' · ') + '.';
  }
  function drawState() { $('txt-state').textContent = stateLine(); marks(); }

  // --- the switch ------------------------------------------------------------------------------------------
  function setMode(id, keep) {
    mode = MODES.find(m => m.id === id) || MODES[0];
    $('txt').setAttribute('data-mode', mode.id);
    for (const b of kids($('txt-modes'))) b.setAttribute('aria-selected', String(b.getAttribute('data-mode') === mode.id));
    $('txt-macros').hidden = !mode.input;
    const r = $(mode.rx); if (r) r.scrollTop = r.scrollHeight;   // the newest at the foot
    if (!keep) { try { window.localStorage.setItem(MODE_KEY, mode.id); } catch (e) { /* storage off */ } }
    drawState();
  }
  for (const m of MODES) {
    const b = el('button', '', m.name);
    b.setAttribute('type', 'button'); b.setAttribute('role', 'tab'); b.setAttribute('data-mode', m.id);
    b.onclick = () => setMode(m.id);
    $('txt-modes').append(b);
  }

  // --- the macros: each fills the send line, nothing sends -------------------------------------------------
  const call = id => ($(id).value || '').trim().toUpperCase();
  function macro(text) {
    if (!mode.input) return false;
    const me = call('txt-me'), to = call('txt-call');
    if (text.includes('{ME}') && !me) { $('txt-state').textContent = 'Type My call first: the macro puts it in.'; return false; }
    if (text.includes('{CALL}') && !to) { $('txt-state').textContent = 'Type the call in To first: the macro puts it in.'; return false; }
    const i = $(mode.input), was = i.value || '', max = i.maxLength > 0 ? i.maxLength : 255;
    i.value = ((was && !/\s$/.test(was) ? was + ' ' : was) + text.split('{ME}').join(me).split('{CALL}').join(to)).slice(0, max);
    if (typeof Event === 'function' && i.dispatchEvent) i.dispatchEvent(new Event('input'));   // Olivia's air time
    if (i.focus && !i.disabled) i.focus();
    return true;
  }
  for (const [name, text] of MACROS) {
    const b = el('button', '', name);
    b.setAttribute('type', 'button'); b.title = text;
    b.onclick = () => macro(text);
    $('txt-mac').append(b);
  }

  // --- the waterfall: 0 to 3000 Hz of audio, cut from the radio's spectrum frame around the dial ------------
  function marks() {
    const mk = $('txt-mk'), olivia = mode.pane === 'olivia';
    mk.hidden = !olivia;
    if (olivia) mk.style.left = (Math.max(0, Math.min(WF_HZ, +$('olivia-centre').value || 0)) * 100 / WF_HZ).toFixed(1) + '%';
  }
  const css = n => getComputedStyle(document.documentElement).getPropertyValue(n).trim();
  const rgb = h => { const n = parseInt((h || '#000000').replace('#', '').slice(0, 6), 16) || 0; return [n >> 16, (n >> 8) & 255, n & 255]; };
  let colours = null;
  function wfRow(f) {
    const cv = $('txt-wf'), st = state || (session && session.state);
    if (!st || !cv.clientWidth || !cv.clientHeight || !f.points || !f.points.length) return;   // hidden, or nothing to cut from
    const ctx = cv.getContext('2d');
    if (cv.width !== cv.clientWidth || cv.height !== cv.clientHeight) { cv.width = cv.clientWidth; cv.height = cv.clientHeight; colours = null; }
    if (!colours) colours = [rgb(css('--paper')), rgb(css('--trace'))];
    const w = cv.width, h = cv.height, n = f.points.length, lo = f.centre_hz - f.span_hz / 2, lsb = st.mode === 0;
    const at = x => { const rf = st.rx_hz + (lsb ? -1 : 1) * x * WF_HZ / w, i = Math.floor((rf - lo) * n / f.span_hz); return i >= 0 && i < n ? f.points[i] : null; };
    const vals = []; for (let x = 0; x < w; x++) vals.push(at(x));
    const got = vals.filter(v => v !== null).sort((a, b) => a - b);
    const base = got.length ? got[Math.floor(got.length / 4)] : 0, top = got.length ? Math.max(base + 1, got[got.length - 1]) : 1;
    if (h > 1) ctx.drawImage(cv, 0, 0, w, h - 1, 0, 1, w, h - 1);
    const img = ctx.createImageData(w, 1), [p, t] = colours;
    vals.forEach((v, x) => {
      const k = v === null ? 0 : Math.max(0, Math.min(1, (v - base) / (top - base)));
      for (let c = 0; c < 3; c++) img.data[x * 4 + c] = Math.round(p[c] + (t[c] - p[c]) * k);
      img.data[x * 4 + 3] = 255;
    });
    ctx.putImageData(img, 0, 0);
  }

  for (const [id, ev] of [['dec-mode', 'change'], ['olivia-pair', 'change'], ['olivia-centre', 'change'], ['dec-clear', 'click']]) on(id, ev, () => drawState());

  const views = window.pmrViews || {};
  window.pmrViews = Object.assign({}, views, {
    connected(s) {
      if (views.connected) views.connected(s);
      session = s; state = s.state || null; meters = null; keyed = false;
      for (const k of Object.keys(queued)) delete queued[k];
      // after the pane's own script has drawn, and after its awaits (the DECODER read shows #dec)
      const later = () => setTimeout(() => { if (session === s) drawState(); }, 0);
      s.on('state', st => { if (session === s) { state = st; drawLine(); } })
        .on('meters', m => { if (session === s) { meters = m; drawLine(); } })
        .on('ptt', f => { if (session === s) { keyed = !!f.on; drawLine(); } })
        .on('spectrum', f => { if (session === s) wfRow(f); })
        .on('textstate', f => { queued[f.target] = f; later(); })
        .on('decode', later).on('packet', later).on('setting', later).on('access', later);
      if (F) F.readStation(s).then(st => { if (session === s && st && st.call && !$('txt-me').value) { $('txt-me').value = st.call; } });
      drawLine(); drawState();
      later();
    },
    closed() { if (views.closed) views.closed(); session = null; keyed = false; drawLine(); drawState(); },
  });
  let start = 'rtty';
  try { start = window.localStorage.getItem(MODE_KEY) || start; } catch (e) { /* storage off */ }
  setMode(start, true); drawLine();
  window.pmrText = { setMode, macro, MODES, MACROS };
})();
