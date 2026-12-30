/* app-strip: the one mode list and the operating strip.
 * The mode list is the radio's own: the settings row "Mode" (O.MODE_ROW, the Mode key's modes, O.RADIO_MODES, then
 * "other"). Picking one sends SET_VALUE on that row, as the old Decoder mode list did. STATE carries the demodulator
 * (O.MODES: LSB, USB, CW, CW-R, AM, FM, DIG-L, DIG-U), so the sideband is shown beside the list from STATE, and picking
 * the other sideband sends STATE_SET's mode, as the old Mode list did: that keeps CW-R, DIG-L and DIG-U, which the
 * row has no entries for. With no row from the radio (an older radio, or no answer) the list shows the row STATE's
 * mode stands for. The strip holds the dial, step, mode, filter, power, meters and Hold to transmit (nav-strip, docs/
 * app-nav-design.md § 3): one row across the top on a laptop, three rows above the bottom bar on a phone, in place
 * whether control is held or not; the two control notices fold into one line while it is. On a phone the step, Mode
 * and Sideband, Filter and Power sit in sheets that open above the strip. While keyed the strip shows it (#strip.tx). */
(function (root) {
  'use strict';
  const O = root.Oproto || (typeof require === 'function' ? require('./oproto.js') : null);
  const OTHER = O.RADIO_MODES.length;                        // the row's last choice, "other": a mode not in the list
  const ROW_OF_STATE = [0, 1, 2, 2, 3, 4, 11, 11];           // STATE's mode -> the row: CW-R is CW, DIG-L and DIG-U are DIGI
  const SIDE_OF_STATE = ['LSB', 'USB', '', '', '', '', 'LSB', 'USB'];   // CW has no sideband (the owner, 16 Dec 2026: "Cw is its own mode"); CW-R reads as CW
  const PAIRS = [[0, 1], [0, 1], null, null, null, null, [6, 7], [6, 7]]; // STATE's mode -> its [lower, upper] modes; CW: none
  // nav-merge: the rows that start on USB (FT8, FT4, JS8, WSPR and Olivia). The sideband is never locked (the owner,
  // 15 Dec 2026: "people need the ability to change the sideband if they choose to"): picking one of these rows sets
  // USB the first time, and the user's own pick of the sideband on that row holds after that, kept per row in the
  // page's storage like the CW settings. The row stays on the mode when the sideband changes: the radio's side of
  // that is job sideband-free (uk_mode_of, firmware/uikeys/uikeys.c, moves FT8 on LSB to the LSB row until then).
  const USB_FIRST = ['FT8', 'JS8', 'WSPR', 'FT4', 'Olivia'].map(n => O.RADIO_MODES.indexOf(n));

  // The row's choices for the list: the radio's names, then "other".
  const choices = () => O.RADIO_MODES.map((name, value) => ({ name, value })).concat([{ name: 'other', value: OTHER }]);
  // freedv-out: a firmware without FreeDV keeps its number and names that choice "-". The page asks the radio for the
  // choice's name (goneAsk) and hides it only when the answer is another name than FreeDV: an older radio says
  // "FreeDV", and one that gives no answer keeps it.
  const GONE_ROW = O.RADIO_MODES.indexOf('FreeDV');
  const goneAsk = () => ({ type: O.T.SET_DESC, fields: { item: O.MODE_ROW, from: GONE_ROW } });
  const isGone = names => !!names && names.length > 0 && names[0] !== O.RADIO_MODES[GONE_ROW];
  function goneRead(session, show) {   // once a session: show(true) hides it
    const a = goneAsk();
    show(false);
    if (!session.has(O.Cap.SETTINGS)) return Promise.resolve();
    const parse = (root.OprotoSettings || require('./settings.js')).descParse;
    return session.request(a.type, a.fields, [O.T.SET_DESC_R]).then(f => {
      if (f.item === O.MODE_ROW && f.from === GONE_ROW) show(isGone(parse(f).names));
    }).catch(() => {});
  }
  // Picking a row: the request the page sends (the old Decoder mode list's SET_VALUE).
  const pick = row => ({ type: O.T.SET_VALUE, fields: { item: O.MODE_ROW, value: row } });
  // What the radio reports -> what the list shows: the row's value when the radio gave one, else STATE's mode's row.
  function shown(rowValue, stateMode) {
    const known = Number.isInteger(rowValue) && rowValue >= 0 && rowValue <= OTHER;
    return { row: known ? rowValue : (ROW_OF_STATE[stateMode] !== undefined ? ROW_OF_STATE[stateMode] : OTHER), fromRow: known,
      sideband: SIDE_OF_STATE[stateMode] || '' };
  }
  // The sideband choices beside the list, as STATE modes to send: none for CW, AM and FM, both on every other row.
  function sidebands(stateMode) {
    const p = PAIRS[stateMode];
    return p ? [{ name: 'LSB', mode: p[0] }, { name: 'USB', mode: p[1] }] : [];
  }
  // Picking a row: the sideband it should be on, 'USB' or the user's kept pick, for a USB_FIRST row; null otherwise.
  const sideFor = (row, kept) => (USB_FIRST.includes(row) ? (kept && kept[row] === 'LSB' ? 'LSB' : 'USB') : null);
  // The STATE mode for that side, from the pair STATE is on (USB and LSB when it is on none, as on AM or FM).
  const sideMode = (stateMode, side) => (PAIRS[stateMode] || [0, 1])[side === 'LSB' ? 0 : 1];
  // The user picked a sideband on a row: kept for a USB_FIRST row, so picking the row again brings it back.
  function keep(kept, row, side) {
    const k = Object.assign({}, kept);
    if (USB_FIRST.includes(row) && (side === 'LSB' || side === 'USB')) k[row] = side;
    return k;
  }
  // app-mode-demo: why the Mode list can't be picked yet, shown beside it; empty while control is held (the owner,
  // 22 Dec 2026: "when selecting the mode nothing changes": the list is shut until connected and given control).
  function modeWhy(v) {
    if (!v || !v.connected) return 'Connect the radio, or Try the demo, to pick a mode.';
    if (v.access === O.Access.CONTROL) return '';
    if (v.access === O.Access.WAITING) return 'Waiting for the radio to accept: then pick a mode.';
    return 'Listen only: Ask for control to pick a mode.';
  }
  // The notices fold while control is held (body.held); they come back as they were when it isn't.
  function dock(rootEl, held) {
    rootEl.classList.toggle('held', !!held);
    return !!held;
  }

  // nav-strip: the phone's sheets. A sheet's button opens it, and the same button, Esc or a tap outside closes it.
  // Esc while keyed leaves the sheet open: Esc stops transmitting first (docs/app-nav-design.md § 3, Keyboard), and the
  // page's own Esc key does that. A tap on Hold to transmit leaves it open too, so Power can change while keyed.
  const SHEETS = ['freq', 'mode', 'filter', 'power'];
  const toggled = (open, name) => (open === name ? null : SHEETS.includes(name) ? name : open);
  const onEsc = (open, keyed) => (keyed ? open : null);
  const tapCloses = (open, inSheet, onButton, onPtt) => !!open && !inSheet && !onButton && !onPtt;
  // The phone's buttons: what each sheet holds, or its name when it holds nothing yet.
  function labels(v) {
    const mode = [v.mode, v.sideband === v.mode ? '' : v.sideband].filter(Boolean).join(' ');   // the rows LSB and USB say their side already
    return { mode: mode || 'Mode', filter: v.filter || 'Filter', power: v.power ? (v.watts ? v.power + ' W' : 'Step ' + v.power) : 'Power' };   // a radio that has steps: never a W that isn't one
  }
  // While keyed: a red edge, and Forward and SWR in place of Signal (CSS on #strip.tx).
  function keyed(stripEl, on) {
    stripEl.classList.toggle('tx', !!on);
    return !!on;
  }
  const picked = s => (s && s.selectedIndex >= 0 && s.options[s.selectedIndex] ? s.options[s.selectedIndex].text : '');
  // The buttons follow the controls: called whenever the page enables them, and on each change in the strip.
  function refresh(doc) {
    const g = id => doc.getElementById(id), sb = g('sideband'), pl = g('power-label');
    if (!g('sb-mode')) return null;
    const l = labels({ mode: picked(g('mode')), sideband: sb && sb.value ? picked(sb) : '', filter: picked(g('filter')),
      power: g('power').value, watts: !pl || /W/.test(pl.textContent) });
    for (const [n, name] of [['mode', 'Mode'], ['filter', 'Filter'], ['power', 'Power']]) {
      const b = g('sb-' + n);
      b.textContent = l[n];
      b.setAttribute('aria-label', name + ': ' + l[n]);
      b.disabled = g(n).disabled;
    }
    return l;
  }
  function wire(doc) {
    const strip = doc.getElementById('strip'), ptt = doc.getElementById('ptt'), freq = doc.getElementById('freq');
    if (!strip || !ptt || !doc.getElementById('sb-mode')) return null;
    const sheet = n => doc.getElementById('sheet-' + n), btn = n => doc.getElementById('sb-' + n);
    let open = null;
    function show(name) {
      open = name;
      for (const n of SHEETS) {
        sheet(n).classList.toggle('open', n === open);
        const b = btn(n); if (b) b.setAttribute('aria-expanded', String(n === open));
      }
      return open;
    }
    for (const n of SHEETS) { const b = btn(n); if (b) b.addEventListener('click', () => show(toggled(open, n))); }
    if (freq) for (const ev of ['focus', 'click']) freq.addEventListener(ev, () => show('freq'));   // the dial opens the frequency's sheet, with its step
    doc.addEventListener('keydown', e => { if (e.key === 'Escape' && open) show(onEsc(open, strip.classList.contains('tx'))); });
    doc.addEventListener('pointerdown', e => {
      if (!open) return;
      const t = e.target, inSheet = sheet(open).contains(t) || (open === 'freq' && !!freq && freq.contains(t));
      if (tapCloses(open, inSheet, !!(t && t.closest && t.closest('.sheet-btn')), ptt.contains(t))) show(null);
    });
    for (const ev of ['change', 'input']) strip.addEventListener(ev, () => refresh(doc));
    const sync = () => keyed(strip, ptt.getAttribute('aria-pressed') === 'true');
    if (root.MutationObserver) new root.MutationObserver(sync).observe(ptt, { attributes: true, attributeFilter: ['aria-pressed'] });
    sync();
    refresh(doc);
    return { show, open: () => open, sync };
  }

  // ctl-rx: Volume, RF gain and Squelch in the Receive view, the settings rows tied to the radio's Audio and RF and IF
  // panels (firmware/settings/settings.c: Volume and RF gain keyless, 0x1000 + n; Squelch, 0x4000 + 304, FM's; in every other mode 0x4000 + 534).
  // Ranges and steps are the radio's; its SETTING answer (min and max with flag bit 0) is what the control shows.
  const RX_CTL = [
    { key: 'vol', item: 0x1000 + 58, name: 'Volume', min: 0, max: 30, step: 1 },
    { key: 'rfg', item: 0x1000 + 59, name: 'RF gain', min: 0, max: 100, step: 2 },
    { key: 'sql', item: 0x4000 + 304, notFm: 0x4000 + 534, name: 'Squelch', min: 0, max: 20, step: 1 },
  ];
  // preamp-row: Preamp A or B, the same way (keyless, 0x1000 + 62), a list and not a slider.
  const RX_ALL = RX_CTL.concat({ key: 'pre', item: 0x1000 + 62, name: 'Preamp', min: 0, max: 1, step: 1 });
  // mode: STATE's, none before the first one. Squelch is the row of the mode the radio is in, as on the radio's own panel.
  const FM = 5, inMode = (c, mode) => (c && c.notFm && mode !== undefined && mode !== null && mode !== FM ? Object.assign({}, c, { item: c.notFm }) : c);
  const rxCtl = (key, mode) => inMode(RX_ALL.find(c => c.key === key) || null, mode);
  const sqlMoved = (was, mode) => (was === FM) !== (mode === FM);   // another squelch: read it
  // A control's change: the SET_VALUE the page sends.
  const rxSet = (key, value, mode) => { const c = rxCtl(key, mode); return c ? { type: O.T.SET_VALUE, fields: { item: c.item, value: Math.round(value) } } : null; };
  // A SETTING (answer or push) -> what its control shows, or null when it is none of them.
  function rxShown(f, mode) {
    const c = f ? RX_ALL.find(x => inMode(x, mode).item === f.item) : null;
    if (!c || !Number.isInteger(f.value)) return null;
    const ranged = (f.flags & 1) && Number.isInteger(f.min) && Number.isInteger(f.max) && f.max > f.min;
    return { key: c.key, value: f.value, min: ranged ? f.min : c.min, max: ranged ? f.max : c.max,
      text: f.text ? String(f.text) : String(f.value) };
  }

  // preamp-row: the control to read again once s shows, or null: B keeps RF gain at 48 or less. was: the preamp last shown.
  const rxAgain = (was, s) => (s && s.key === 'pre' && was !== null && s.value !== was ? 'rfg' : null);

  // fix-78: a control the user is dragging keeps its place; a value the radio pushes meanwhile waits for the release.
  const rxHeld = (held, s) => (s && held && held[s.key] ? null : s);

  const api = { RX_CTL, RX_ALL, rxCtl, sqlMoved, rxSet, rxShown, rxAgain, rxHeld, OTHER, ROW_OF_STATE, SIDE_OF_STATE, USB_FIRST, SHEETS, GONE_ROW, isGone, goneRead, choices, pick, shown, sidebands, sideFor, sideMode, keep, modeWhy, dock, toggled, onEsc, tapCloses, labels, keyed, refresh, wire };
  if (typeof document !== 'undefined' && root.document === document) api.wired = wire(document);
  root.PmrStrip = api;
  if (typeof module !== 'undefined' && module.exports) module.exports = api;
})(typeof window !== 'undefined' ? window : globalThis);
