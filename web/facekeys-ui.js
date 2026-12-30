/* SPDX-License-Identifier: GPL-3.0-or-later
 * The Radio page's face: the keys right of the picture, the one sheet that opens over it, the number pad, the head's
 * values, and the settings' list (facekeys.js has the table and the pad's rule). The keys set the thing itself, through
 * the page's own controls, which stay where the phone's page has them and are borrowed by a sheet while it is open.
 * On a phone the keys come in the sheet too, from Keys under the frequency. Nothing here keys the transmitter: Hold to transmit is app.js's, Tune is tuner-ui.js's. */
(function () {
  'use strict';
  const K = window.PmrFaceKeys, O = window.Oproto, N = () => window.PmrNav, $ = id => document.getElementById(id);
  const box = $('fk'), sheet = $('fk-sheet'), body = $('fk-body'), beside = $('fk-beside'), wide = window.matchMedia('(min-width: 40.0625rem)');
  if (!K || !box || !sheet) return;
  const el = (tag, props, ...kids) => { const e = Object.assign(document.createElement(tag), props); e.append(...kids); return e; };
  const put = (e, t) => { if (e.textContent !== t) e.textContent = t; }, set = (e, a, v) => { if (e.getAttribute(a) !== v) e.setAttribute(a, v); };
  const session = () => { const s = window.pmrApp && window.pmrApp.session(); return s && s.connected ? s : null; };
  const st = () => { const s = session(); return s && s.state; }, V = window.OprotoVfo;
  const text = id => { const o = $(id) && $(id).selectedOptions[0]; return o ? o.textContent : ''; };
  const fire = (e, value) => { e.value = value; e.dispatchEvent(new Event('change', { bubbles: true })); };
  const keyed = () => $('ptt').getAttribute('aria-pressed') === 'true';
  const now = () => { const s = session(); return { connected: !!s, away: !!(s && (s.t.far || (window.pmrApp.inDash() && !s.t.whole))), control: !!s && s.access === O.Access.CONTROL, keyed: keyed(), has: c => !!s && s.has(c) }; };

  // --- the radio's own rows a key shows or sets (settings-table.js), read once and followed ---------------------------
  const ROW = { agc: 16759, txtone: 16686, rxtone: 16691, hold: 17397, txmeter: 16540, meter: 17054 }, rows = {};
  let from = null;
  const rowText = k => (rows[k] ? rows[k].text : '');
  function readRows() {
    const s = session(); if (s === from) return;
    from = s; for (const k in rows) delete rows[k];
    if (!s || !s.has(O.Cap.SETTINGS) || now().away) return;
    s.on('setting', f => { for (const k in ROW) if (ROW[k] === f.item) { rows[k] = f; draw(); } });
    (async () => { for (const k in ROW) await s.request(O.T.SET_GET, { item: ROW[k] }, [O.T.SETTING]).then(f => { if (from === s) rows[k] = f; }, () => {}); draw(); })();
  }
  const setRow = async (k, value) => { try { rows[k] = await session().request(O.T.SET_VALUE, { item: ROW[k], value }, [O.T.SETTING]); draw(); } catch (e) { tell('The radio said no: ' + (e.message || e)); } };
  function choices(k) { const t = window.OprotoSettingsTable, all = t && Object.values(t).flatMap(v => (Array.isArray(v) ? v : [])); const r = all && all.find(x => Array.isArray(x) && x[0] === ROW[k]); return r ? r.find(x => Array.isArray(x)) || [] : []; }

  // --- a few words over the picture ---------------------------------------------------------------------------------
  let told = 0;
  function tell(t) { put($('fk-say'), t); $('fk-say').hidden = !t; clearTimeout(told); if (t) told = setTimeout(() => { $('fk-say').hidden = true; }, 5000); }

  // --- the keys -----------------------------------------------------------------------------------------------------
  let shown = '';
  const cells = new Map(), heads = new Map(), headBox = $('fk-head'), ways = k => [cells.get(k), heads.get(k)].filter(Boolean);
  const VALUE = {
    band: () => { const s = st(), b = s && K.bandAt(s.rx_hz); return b ? b.name : s ? 'None' : '-'; },
    mode: () => { const m = text('mode'), s = $('sideband').options.length > 1 ? text('sideband') : ''; return st() ? (/^SSB$|sideband/i.test(m) && s ? s : m) : '-'; },
    filter: () => text('filter') || '-', step: () => text('step'),
    channel: () => 'List', vfo: () => V.view(st()).vfo, split: () => (V.view(st()).split ? 'On' : 'Off'),
    down: () => scanning('down'), up: () => scanning('up'), tone: () => (rowText('txtone') ? cap(rowText('txtone')) : '-'),
    rfgain: () => $('rx-rfg-v').textContent, squelch: () => { const v = $('rx-sql-v').textContent; return v === '0' ? 'Off' : cap(v); }, agc: () => cap(rowText('agc')) || '-',
    rit: () => V.view(st()).rit + ' Hz', xit: () => V.view(st()).xit + ' Hz',
    nr: () => onOff('dsp-nr'), nb: () => onOff('dsp-nb'), notch: () => ($('dsp-auto').checked ? ($('dsp-manual').checked ? 'Both' : 'Auto') : $('dsp-manual').checked ? 'Manual' : 'Off'),
    power: () => ($('power').value ? (/step/i.test($('power-label').textContent) ? 'Step ' + $('power').value : +$('power').value + ' W') : '-'),
    tuner: () => ($('tun-t').dataset.t === 'tuning' ? 'Tuning' : onOff('tun-on')), outside: () => 'Tune', lock: () => '-',
  };
  const cap = t => t.charAt(0).toUpperCase() + t.slice(1), onOff = id => ($(id).checked ? 'On' : 'Off');
  const scanning = way => { const s = session(), f = s && s.scan; return f && f.state ? (way === 'up' ? 'Stop' : 'Skip') : ''; };
  const ON = { split: v => v === 'On', nr: v => v === 'On', nb: v => v === 'On', notch: v => v !== 'Off', tuner: v => v !== 'Off', tone: v => !/^(Off|-)$/.test(v), rit: v => v !== '0 Hz', xit: v => v !== '0 Hz', down: v => !!v, up: v => !!v };
  const scan = async down => {
    const s = session(), S = window.OprotoScan, run = s.scan && s.scan.state;
    try { await S.send(s, true, s.scan, run ? (down ? S.ACT.SKIP : S.ACT.STOP) : S.ACT.START, Number($('scan-kind').value), run ? $('scan-dir').value === '1' : down); if (!run) $('scan-dir').value = down ? '1' : '0'; } catch (e) { tell(S.why(e, run ? S.ACT.STOP : S.ACT.START)); }
  };
  const flip = id => { if ($(id).disabled) tell('Still reading that from the radio.'); else $(id).click(); };
  const TAP = {
    vfo: () => $('vfo-swap').click(), copy: () => { $('vfo-copy').click(); tell('This VFO copied to the other.'); }, split: () => $('vfo-split').click(),
    down: () => scan(true), up: () => scan(false), nr: () => flip('dsp-nr'), nb: () => flip('dsp-nb'), tuner: () => flip('tun-on'),
    // the radio tunes onto the carrier it hears; the link has no message for it, only its 7 key held
    zero: async () => { const s = session(), p = new window.OprotoSettings.Panel(s); try { await p.hold('7'); await p.release('7'); } catch (e) { tell('The radio said no: ' + (e.message || e)); } },
  };
  function act(id) {
    const no = K.why(id, now());
    if (no) { tell(no); return; }
    if (K.KEYS[id].does === 'sheet') open(shown === id ? '' : id);
    else { tell(''); Promise.resolve(TAP[id]()).then(draw, e => tell(e.message)); }
  }
  function cell(k) {
    const v = el('b'), b = el('button', { type: 'button' }, el('span', { textContent: K.KEYS[k].name }), v);
    b.dataset.k = k; if (K.KEYS[k].does === 'sheet') { b.setAttribute('aria-haspopup', 'dialog'); b.setAttribute('aria-controls', 'fk-sheet'); }
    b.addEventListener('click', () => act(k));
    return { b, v };
  }
  for (const k of K.HEAD) { const c = cell(k); heads.set(k, c); headBox.append(c.b); }   // the four that stay in reach on the other pages
  const all = el('button', { type: 'button', id: 'fk-all', className: 'one' }, el('span', { textContent: 'Keys' })); all.setAttribute('aria-haspopup', 'dialog'); all.setAttribute('aria-controls', 'fk-sheet');
  all.addEventListener('click', () => open(shown === 'keys' ? '' : 'keys')); headBox.append(all);
  let drawnFor = null;
  function keys() {   // the cells, once for each radio
    const s = session(), r = s && s.radio, id = r ? r.model + '/' + r.variant + '/' + s.has(O.Cap.VFO) + now().away : '';
    if (id === drawnFor) return;
    drawnFor = id; open('');
    const lock = $('tx-lock'), list = r ? K.keysFor(r, c => s.has(c)) : K.ORDER;
    for (const c of [...box.children]) if (c !== lock) c.remove();
    cells.clear();
    for (const k of list) {
      if (k === 'lock' && !now().away) continue;   // app.js's own key stands here; from away it is hidden, and a key that says why takes its place
      const c = cell(k); cells.set(k, c); box.append(c.b);
    }
    if (lock.parentElement === box) box.append(lock);
  }
  function draw() {
    readRows(); keys();
    const c = now(), up = !!st();
    for (const [k, { b, v }] of radioPage() ? cells : shown === 'keys' ? [...cells, ...heads] : heads) {
      const t = VALUE[k] && (up || k === 'step') ? VALUE[k]() : '';
      put(v, t); b.classList.toggle('one', !t); b.classList.toggle('on', !!(ON[k] && up && ON[k](t)));
      set(b, 'aria-disabled', String(!!K.why(k, c)));
      if (K.KEYS[k].does === 'sheet') set(b, 'aria-expanded', String(shown === k));
    }
    head();
  }

  // --- the sheet: one, over the picture; Close, its own key, Escape or a touch beside it shut it -------------------------
  const back = [];   // what a sheet borrowed: [node, where it stood]
  const borrow = node => { const at = document.createComment(''); node.before(at); back.push([node, at]); node.dataset.lent = '1'; return node; };
  const NAMES = { keys: 'Keys', pad: 'Frequency', sound: 'Volume and sound', picture: 'Spectrum' };
  function open(id) {
    if (shown === id) return;
    for (const [node, at] of back.splice(0)) { at.replaceWith(node); delete node.dataset.lent; }
    body.textContent = ''; body.className = 'view'; shown = id; sheet.hidden = beside.hidden = !id;
    if (id) { put($('fk-title'), NAMES[id] || K.KEYS[id].name); body.append(...FILL[id]()); body.scrollTop = 0; tell(''); foot(); if (id === 'keys') draw(); }
    for (const [k, { b }] of [...cells, ...heads]) if (K.KEYS[k].does === 'sheet') set(b, 'aria-expanded', String(k === id));
  }
  // On a phone the sheet ends where Hold to transmit begins
  const foot = () => { if (!wide.matches) document.documentElement.style.setProperty('--fk-foot', Math.max(0, window.innerHeight - $('ptt').parentElement.getBoundingClientRect().top) + 'px'); };
  const close = () => { const was = shown, had = sheet.contains(document.activeElement); open(''); if (had) for (const { b } of ways(was)) if (b.offsetParent) { b.focus(); break; } };
  const grid = (list, n = 3) => { const g = el('div', { className: 'fk-grid' }); g.style.setProperty('--n', n); g.append(...list); return g; };
  const pick = (name, small, on, go) => { const b = el('button', { type: 'button' }, el('b', { textContent: name }), ...(small ? [el('small', { textContent: small })] : [])); b.setAttribute('aria-pressed', String(!!on)); b.addEventListener('click', () => { go(); close(); }); return b; };
  const fromSelect = (id, n) => grid([...$(id).options].filter(o => !o.hidden && !o.disabled).map(o => pick(o.textContent, '', o.selected, () => fire($(id), o.value))), n);
  const fromRow = (k, n = 3) => grid(choices(k).map((t, i) => pick(cap(t), '', rows[k] && rows[k].value === i, () => setRow(k, i))), n);
  const h = t => el('h3', { textContent: t }), p = t => el('p', { className: 'hint', textContent: t });
  const goto = (t, addr) => { const b = el('button', { type: 'button', textContent: t }); b.addEventListener('click', () => { open(''); location.hash = '#' + addr; }); return b; };
  const steps = (id, list) => grid(list.map(([t, f]) => { const b = el('button', { type: 'button' }, el('b', { textContent: t })); b.addEventListener('click', () => { const i = $(id); fire(i, String(Math.max(+i.min, Math.min(+i.max, f(+i.value || 0))))); }); return b; }), list.length);
  const KEPT = 'openpmr-bands', kept = () => { try { return JSON.parse(localStorage.getItem(KEPT) || '{}') || {}; } catch (e) { return {}; } };
  function keep() { const s = st(), b = s && K.bandAt(s.rx_hz); if (!b) return; const k = kept(); if (k[b.name] !== s.rx_hz) { k[b.name] = s.rx_hz; try { localStorage.setItem(KEPT, JSON.stringify(k)); } catch (e) { /* storage off */ } } }
  const FILL = {
    keys: () => [borrow(box)],
    band() { keep(); const at = K.bandAt((st() || {}).rx_hz || 0), k = kept(); return [grid(K.BANDS.map(b => { const hz = k[b.name] >= b.lo && k[b.name] <= b.hi ? k[b.name] : b.hz; return pick(b.name, K.mhz(hz), b === at, () => window.pmrTune.set({ rx_hz: hz })); }))]; },
    mode() {
      if (now().away) return [grid([...$('sideband').options].filter(o => o.value !== '').map(o => pick(o.textContent, '', o.selected, () => fire($('sideband'), o.value)))), p('From away the sideband can be changed here, the mode on the radio.')];
      const side = $('sideband').options.length > 1 ? [h('Sideband'), fromSelect('sideband')] : [];
      return [fromSelect('mode'), ...side, goto('The mode’s own settings', 'settings/radio')];
    },
    filter: () => [fromSelect('filter')], step: () => [fromSelect('step')],
    channel() {
      const list = window.pmrChannels ? window.pmrChannels.work().filter(c => c && c.rx_hz) : [];
      return [...(list.length ? [grid(list.slice(0, 60).map(c => pick(c.name || K.mhz(c.rx_hz), c.name ? K.mhz(c.rx_hz) : '', false, () => window.pmrTune.set({ rx_hz: c.rx_hz }))), 2)] : [p('The channels aren’t read yet: the Channels page reads them.')]), goto('All channels', 'channels/channels'), ...($('scan').hidden ? [] : [borrow($('scan'))])];
    },
    tone: () => [h('Sent with FM'), fromRow('txtone', 4), h('Waits for this one on receive'), fromRow('rxtone', 4)],
    rfgain: () => [borrow($('rx-rfg').closest('label')), steps('rx-rfg', [['−10', v => v - 10], ['+10', v => v + 10], ['Full', () => 100]]), borrow($('rx-pre-lab')), goto('IF gain and the rest', 'settings/radio')],
    squelch: () => [borrow($('rx-sql').closest('label')), steps('rx-sql', [['−1', v => v - 1], ['+1', v => v + 1], ['Off', () => 0]])],
    agc: () => [fromRow('agc', 2)],
    rit: () => offset('vfo-rit', 'RIT moves receive only. Setting it turns XIT off.'), xit: () => offset('vfo-xit', 'XIT moves transmit only. Setting it turns RIT off.'),
    notch: () => [borrow($('dsp'))],
    power: () => [borrow($('power').closest('label')), steps('power', [['−1', v => v - 1], ['+1', v => v + 1], ['Lowest', () => 0]]), borrow($('power-note')), borrow($('power-low'))],
    outside: () => [borrow($('tuner')), h('What Tune does'), fromRow('hold', 2)],
    sound: () => [borrow($('rxa')), goto('USB audio and the rest', 'settings/radio')],
    picture: () => [grid([['Closer', '+'], ['Wider', '-'], ['As it was', '0']].map(([t, k]) => { const b = el('button', { type: 'button' }, el('b', { textContent: t })); b.addEventListener('click', () => window.pmrZoom && window.pmrZoom(k)); return b; })), goto('The spectrum’s settings', 'settings/radio')],
    pad() {
      let t = '';
      const out = el('p', { className: 'fk-typed' }), go = el('button', { type: 'button', className: 'fk-go' }), pad = grid([...'789456123', '.', '0', 'Delete'].map(k => { const b = el('button', { type: 'button' }, el('b', { textContent: k })); b.addEventListener('click', () => type(k)); return b; }));
      const show = () => { const r = K.typed(t); put(out, t || ' '); put(go, r.hz ? 'Tune ' + K.mhz(r.hz) : t ? r.why : 'Tune'); set(go, 'aria-disabled', String(!r.hz)); if (r.hz) go.append(el('small', { textContent: ' MHz' + (r.unit === 'MHz' ? '' : ', typed in ' + r.unit) })); };
      const type = k => { if (k === 'Enter') { const r = K.typed(t); if (r.hz) { window.pmrTune.set({ rx_hz: r.hz }); close(); } return true; } const n = K.press(t, k); if (n === null) return false; t = n; show(); return true; };
      go.addEventListener('click', () => type('Enter')); padType = type; pad.classList.add('fk-pad'); out.setAttribute('role', 'status'); show();
      return [out, pad, go];
    },
  };
  let padType = () => false;
  const offset = (id, hint) => [borrow($(id).closest('label')), steps(id, [['−100', v => v - 100], ['−20', v => v - 20], ['0', () => 0], ['+20', v => v + 20], ['+100', v => v + 100]]), p(hint)];
  const pad = first => { const c = now(), no = !c.connected ? 'Connect a radio first.' : !c.control ? 'Ask for control first: this changes the radio.' : c.keyed ? 'Not while it transmits.' : ''; if (no) { tell(no); return; } open('pad'); if (first) padType(first); };

  $('fk-close').addEventListener('click', close);
  // A touch beside it shuts it and does nothing else: the press, the drag and the click all end here
  for (const ev of ['pointerdown', 'pointermove', 'pointerup', 'mousedown', 'touchstart', 'wheel', 'click']) beside.addEventListener(ev, e => { e.stopPropagation(); if (e.cancelable) e.preventDefault(); if (ev === 'click' || (ev === 'pointerup' && e.pointerType !== 'mouse')) setTimeout(close); }, { passive: false });   // a finger's press makes no click here: its touch was taken
  // Nor does a scroll in it that runs out go on to the picture
  sheet.addEventListener('wheel', e => e.stopPropagation(), { passive: true });
  const radioPage = () => wide.matches && document.body.dataset.view === 'operate/receive';
  $('strip').addEventListener('click', e => { if (e.target.closest('.dial')) { if (shown === 'pad') close(); else pad(); } });
  // The keyboard's map (facekeys.js, keyAction), before the page's own keys see it
  window.addEventListener('keydown', e => {
    if (e.defaultPrevented || e.ctrlKey || e.metaKey || e.altKey || !wide.matches) return;
    const t = e.target || {}, field = (/^(SELECT|TEXTAREA)$/.test(t.tagName) || !!t.isContentEditable || (t.tagName === 'INPUT' && !/^(checkbox|radio|range)$/.test(t.type)));
    const a = K.keyAction(e.key, { field, shown, keyed: keyed(), home: document.body.dataset.view === N().HOME });
    if (!a || (a.act === 'pad' && shown === 'pad' && !padType(e.key))) return;
    e.preventDefault(); e.stopImmediatePropagation();
    if (a.act === 'close') close();
    else if (a.act === 'key') act(a.arg);
    else if (a.act === 'pad') { if (shown !== 'pad') pad(e.key); }
    else if (a.act === 'settings') location.hash = '#' + N().kept([{ addr: 'settings/radio' }])[0].addr;
    else if (a.act === 'home') location.hash = '#' + N().HOME;
    else location.hash = '#' + K.barStep(N().kept(N().BAR).map(b => b.addr), document.body.dataset.view, a.arg);
  }, true);
  // A character for the pad, which opens for it: the front panel's point, the dial's keys, G. False when it can't be typed now
  const typeOn = ch => { if (shown !== 'pad') pad(ch); else if (ch) padType(ch); return shown === 'pad'; };

  // --- the head: receiving or on the air, the time, what the radio says of itself; a value it doesn't send is left out --
  const line = (id, t) => { put($(id), t); const r = $(id).parentElement; if (r.hidden !== !t) r.hidden = !t; };
  function head() {
    const s = session(), on = keyed() || $('strip').classList.contains('tx');
    put($('fk-air'), on ? 'On the air' : s ? 'Receiving' : 'No radio'); $('fk-air').classList.toggle('tx', on);
    put($('fk-utc'), new Date().toISOString().slice(11, 16) + ' UTC');
    if (!s) { line('fk-bat', ''); line('fk-pa', ''); }
  }
  function meters(m) { line('fk-bat', m.battery_mv > 0 ? (m.battery_mv / 1000).toFixed(1) + ' V' : ''); line('fk-pa', Number.isFinite(m.pa_temp_x10) && m.pa_temp_x10 > -400 && m.pa_temp_x10 !== 0 ? Math.round(m.pa_temp_x10 / 10) + ' °C' : ''); }
  // A tap on the S-meter: the next thing the radio's own meter shows, as its POWER key (receiving: S units, dBm, supply; sending: SWR, audio, ALC)
  $('smeter').addEventListener('click', () => { if (!radioPage()) return; const k = keyed() ? 'txmeter' : 'meter', c = now(); if (c.away) return; if (!c.control) tell('Ask for control first: this changes the radio.'); else if (rows[k]) setRow(k, (rows[k].value + 1) % 3).then(() => tell('Meter: ' + rowText(k) + '.')); else tell('This radio’s meter can’t be changed from the app.'); });

  // --- where the shared parts stand: the TX lock's key among the keys on the Radio page, in the bar on the others ---------
  const barCtl = $('dash-ctl'), foot2 = barCtl.parentElement, row = $('ptt').parentElement, volume = $('rx-vol').closest('label'), volumeHome = volume.parentElement;
  const ALL = [['Radio settings', 'settings/radio'], ['This app', 'settings/app'], ['Connection', 'radio/connection'], ['Update', 'radio/update'], ['SWR sweep', 'radio/sweep'], ['Spots', 'operate/spots'], ['Satellites', 'operate/satellites'], ['WSPR', 'digital/wspr'], ['GPS', 'radio/gps'], ['Front panel', 'operate/panel'], ['Encryption keys', 'radio/keys']].map(([name, addr]) => ({ name, addr }));
  let viewWas = '';
  function place() {
    const v = document.body.dataset.view, listed = wide.matches ? ALL : ALL.filter(t => /^(settings|radio)\//.test(t.addr)), onSet = v === 'settings/list' || listed.some(t => t.addr === v), radio = radioPage(), lock = $('tx-lock');
    if (v === 'settings/list' && wide.matches) { location.replace('#' + N().kept([{ addr: 'settings/radio' }])[0].addr); return; }
    document.body.dataset.set = onSet ? 'on' : 'off';
    if (v !== viewWas) { viewWas = v; open(''); }
    if (radio) { box.append(lock); $('fk-vol').append(volume); } else { if (wide.matches) foot2.append(lock); else if (lock.parentElement !== row) row.append(lock); if (!wide.matches && volume.parentElement !== volumeHome) volumeHome.querySelector('h2').after(volume); }
    put($('set-name'), wide.matches || v === 'settings/list' ? 'Settings' : (ALL.find(t => t.addr === v) || { name: 'Settings' }).name);
    (wide.matches ? foot2 : row).append(barCtl);   // a phone has no bar like that: beside the transmit key
    const list = $('set-list'); list.textContent = '';
    if (onSet) for (const t of listed.filter(x => !N().away(x.addr))) { const a = el('a', { href: '#' + t.addr, textContent: t.name }); if (t.addr === v) a.setAttribute('aria-current', 'page'); list.append(a); }
    for (const a of $('dash-tabs').children) if (onSet && a.textContent === 'Settings') a.setAttribute('aria-current', 'page');
    draw();
  }
  $('fk-sound').addEventListener('click', () => open(shown === 'sound' ? '' : 'sound'));
  $('fk-picture').addEventListener('click', () => open(shown === 'picture' ? '' : 'picture'));
  $('set-back').addEventListener('click', () => { location.hash = '#settings/list'; });
  $('set-close').addEventListener('click', () => { location.hash = '#' + N().HOME; });
  const control = () => { const s = session(); if (!s || s.access !== O.Access.CONTROL) put(barCtl, s ? 'Ask for control' : 'Not connected'); };   // with control app.js says which
  // The controls the keys mirror say when they change: one drawing a frame, however many did
  let due = false;
  const later = () => { if (!due) { due = true; setTimeout(() => { due = false; keep(); control(); draw(); }, 16); } };
  const watch = new MutationObserver(later);
  for (const id of ['tun-t', 'rx-rfg-v', 'rx-sql-v', 'mode', 'filter', 'sideband', 'dash-ctl', 'dsp-mode', 'power-label']) if ($(id)) watch.observe($(id), { childList: true, characterData: true, subtree: true, attributes: true, attributeFilter: ['data-t'] });
  new MutationObserver(later).observe($('ptt'), { attributes: true, attributeFilter: ['aria-pressed', 'disabled'] });
  document.addEventListener('change', later);
  new MutationObserver(() => { const l = $('tx-lock'), t = l.textContent; l.classList.toggle('asks', /^Tap/.test(t)); }).observe($('tx-lock'), { childList: true, characterData: true, subtree: true });
  const idle = () => { const w = $('ptt-why'), on = /^You have control\.?$/.test(w.textContent.trim()); if (w.classList.contains('idle') !== on) w.classList.toggle('idle', on); };   // the bar says that
  new MutationObserver(idle).observe($('ptt-why'), { childList: true, characterData: true, subtree: true }); idle();
  new MutationObserver(place).observe(document.body, { attributes: true, attributeFilter: ['data-view', 'data-side'] });
  wide.addEventListener('change', place);
  setInterval(() => { if (!document.hidden) later(); }, 1000);
  window.pmrKeys = { draw: later, meters, open, act, type: typeOn, shown: () => shown, tell };
  place(); control();
})();
