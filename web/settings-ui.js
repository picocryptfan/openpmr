/* SPDX-License-Identifier: GPL-3.0-or-later
 * PMR-171 open firmware web app: the Settings and Front panel views on the page (logic in settings.js).
 * app.js calls pmrViews.connected(session) once connected and pmrViews.closed() when the link ends. */
(function () {
  const O = window.Oproto, S = window.OprotoSettings;
  const $ = id => document.getElementById(id);
  let session = null, settings = null, panel = null, plan = null;
  const control = () => session && session.connected && session.access === O.Access.CONTROL;
  const say = t => { $('set-why').textContent = t; };
  const F = window.PmrFace;
  const whole = () => !!(window.pmrApp && window.pmrApp.wholeDash && window.pmrApp.wholeDash());
  // Off a phone the keys are drawn around the screen (#face), on a phone in the Front panel view (#pn-keys)
  const wide = window.matchMedia ? window.matchMedia('(min-width: 40.0625rem)') : { matches: false, addEventListener() {} };
  const pnSay = t => { $('pn-why').textContent = t; const f = $('face-why'); if (f) f.textContent = t; };
  const panelKeys = () => ['pn-keys', 'pn-turn', 'face-l', 'face-r'].flatMap(id => Array.from($(id).querySelectorAll('button')));
  const el = (tag, attrs, text) => { const e = document.createElement(tag); Object.assign(e, attrs || {}); if (text !== undefined) e.textContent = text; return e; };

  function enable() {
    const on = !!(session && session.connected), keys = on && session.has(O.Cap.KEYS);
    if (on && whole()) $('pn-why').textContent = 'The radio’s front panel. Pale keys are pressed at the radio itself; the others work here too.';
    $('set-read').disabled = !(on && session.has(O.Cap.SETTINGS));
    $('set-search').disabled = $('set-backup').disabled = !settings;
    $('set-restore').disabled = !(settings && on);
    for (const b of panelKeys()) if (!b.dataset.none && !b.dataset.ptt) b.disabled = b.dataset.vfo || b.dataset.app ? !on : !keys;   // PTT follows #ptt
  }
  function row(i, label) {   // label: the radio page's name for it, the menu's shown on hover
    const tr = el('tr', { className: i.on ? '' : 'dim', title: i.on ? '' : 'Not in use in this mode or band' });
    tr.dataset.item = i.item;
    if (label) tr.dataset.label = label;
    const name = el('td', label ? { title: 'In the menu: ' + settings.path(i) } : {}, label || i.label);
    if (i.tx) name.append(' ', el('span', { className: 'tx-mark', title: 'TX-related: set only while not transmitting' }, 'TX'));
    if (i.restart) name.append(' ', el('span', { className: 'note' }, '(after a restart)'));
    if (S.storedOnly(i.item)) name.append(' ', el('span', { className: 'note' }, '(does nothing yet)'));
    const val = el('td'), ctl = el('td');
    val.append(el('span', {}, ''));
    val.firstChild.dataset.k = 'text';
    const btn = (act, label, aria) => { const b = el('button', { type: 'button', title: aria }, label); b.dataset.act = act; b.setAttribute('aria-label', aria + ': ' + i.label); return b; };
    let c = settings.controlOf(i);   // A-9: which control, in settings.js
    if (c.kind === 'view' && window.PmrNav.away(c.addr)) c = { note: 'in the OpenPMR app' };
    if (c.kind === 'select') {
      const sel = el('select', { className: 'choice' });
      sel.dataset.act = 'choice'; sel.setAttribute('aria-label', 'Choice for ' + i.label);
      for (const o of c.options) sel.append(el('option', { value: String(o.value) }, o.text));
      ctl.append(sel);
    }
    if (c.kind === 'steps' || c.kind === 'number') ctl.append(btn('down', '−', 'Step down'), ' ', btn('up', '+', 'Step up'));
    if (c.kind === 'number') {
      const inp = el('input', { type: 'number', min: c.min, max: c.max, step: c.step, className: 'num' });   // as shown
      inp.dataset.act = 'value'; inp.setAttribute('aria-label', 'Value for ' + i.label);
      ctl.append(' ', inp);
    }
    if ((c.kind === 'select' || c.kind === 'number') && c.needsSet) ctl.append(' ', btn('set', 'Set', 'Set'));
    if (c.kind === 'run') ctl.append(btn('up', 'Run', 'Run'));
    if (c.kind === 'view') { const a = el('a', { href: '#' + c.addr }, c.text); if (c.at) a.dataset.at = c.at; ctl.append(a); }
    if (c.note) ctl.append(el('span', { className: 'note' }, c.note));
    if (c.kind === 'text') {   // a text row: the radio refuses what the row can't hold (ERROR 3)
      const inp = el('input', { type: 'text', maxLength: 32, className: 'txt' });
      inp.dataset.act = 'text'; inp.setAttribute('aria-label', 'Text for ' + i.label);
      ctl.append(inp, ' ', btn('settext', 'Set', 'Set'));
    }
    tr.append(name, val, ctl);
    return tr;
  }
  function showValue(i, force) {   // every row of it: a radio page's and the menu's; force: even the field with focus
    for (const tr of document.querySelectorAll('#set-tree tr[data-item="' + i.item + '"]')) {
      tr.querySelector('[data-k=text]').textContent = i.value ? i.value.text : '';
      const inp = tr.querySelector('[data-act=value], [data-act=text], [data-act=choice]');
      if (inp && i.value && (force || document.activeElement !== inp)) inp.value = settings.fieldValue(i);
    }
  }
  // fix-344-4: the rows whose live range moved with the mode, drawn again from the range and choices read again
  function redraw(list) {
    for (const i of list || []) {
      for (const tr of document.querySelectorAll('#set-tree tr[data-item="' + i.item + '"]')) {
        const n = row(i, tr.dataset.label); n.title = tr.title; n.hidden = tr.hidden; tr.replaceWith(n);
      }
      showValue(i, true);
    }
  }
  const field = tr => tr.querySelector('[data-act=value], [data-act=choice]');
  // ask.js's question about row i; a yes counts only while the link, control and what the row holds are as when it was asked
  async function sure(i, words, yes) {
    const about = () => [session, control(), settings, i.value && i.value.text], was = about();
    return await window.pmrAsk(words, yes, i.label + '?') && window.pmrAsk.same(was, about());
  }
  // A select or typed value: sent on change, a TX row's by its Set button; a refusal puts the radio's value back.
  async function commit(i, raw, how) {
    if (!control()) { showValue(i, true); say('Ask for control first: changing a setting needs it.'); return; }
    const r = await settings.change(session, i.item, raw, how, t => sure(i, settings.path(i) + ': ' + raw + ' is not one of its steps. Send the nearest, ' + t + '?', 'Send ' + t));
    if (r.wait) { say(settings.path(i) + ': press Set to send it (a TX setting).'); return; }
    showValue(i, true);   // the radio's answer, also a clamped value
    const now = i.value ? i.value.text : 'what it had';
    if (r.ok) say(settings.path(i) + ': ' + now + (i.restart ? '. This one takes effect after a restart.' : '.'));
    else if (!r.sent) say(settings.path(i) + ': ' + (r.error === 'not a whole number' ? 'type a whole number' : r.error) + '; it holds ' + now + '.');
    else say(settings.path(i) + ': the radio refused it (' + r.error + '); it holds ' + now + '.');
  }
  function draw() {
    const tree = $('set-tree');
    tree.textContent = '';
    tree.append(el('h3', {}, 'As the radio\'s Settings app groups them'));
    for (const p of settings.pages()) {   // the radio's Settings groups, from its own table
      const d = el('details', { open: true }), tb = el('tbody');
      d.append(el('summary', {}, p.title));
      for (const r of p.rows) {
        if (r.item) { const tr = row(r.item, r.label); if (r.help) tr.title = r.help; tb.append(tr); continue; }
        const tr = el('tr', { className: 'dim page-note' });
        tr.append(el('td', {}, r.label), el('td', {}, r.note), el('td'));
        tb.append(tr);
      }
      if (!p.rows.length) { const tr = el('tr', { className: 'dim page-note' }); tr.append(el('td', { colSpan: 3 }, 'No settings of its own yet.')); tb.append(tr); }
      const t = el('table'); t.append(tb); d.append(t); tree.append(d);
    }
    if (settings.groups().length) tree.append(el('h3', {}, 'UHSDR menu'));   // an older radio's
    for (const g of settings.groups()) {
      const d = el('details', { open: true }), tb = el('tbody');
      d.append(el('summary', {}, g.label));
      for (const i of settings.children(g.item)) tb.append(row(i));
      const t = el('table'); t.append(tb); d.append(t); tree.append(d);
    }
    for (const i of settings.items) showValue(i);
  }
  function filter() {
    const q = $('set-search').value.trim(), hits = new Set(settings.search(q).map(i => i.item));
    for (const tr of document.querySelectorAll('#set-tree tr[data-item]')) tr.hidden = !!q && !hits.has(Number(tr.dataset.item));
    for (const tr of document.querySelectorAll('#set-tree tr.page-note')) tr.hidden = !!q;
    for (const d of document.querySelectorAll('#set-tree details')) d.hidden = !!q && !d.querySelector('tr[data-item]:not([hidden])');
  }

  $('set-read').addEventListener('click', async () => {
    const st = new S.Settings();
    say('Reading the radio\'s menu...');
    try { await st.read(session); } catch (e) { say('Could not read the menu: ' + S.errorText(e) + '.'); return; }
    settings = st; draw(); enable();
    st.rebound(session, session.state).then(redraw, () => {});   // fix-344-4: a mode changed while it read
    const n = st.items.filter(i => i.kind !== 0).length;
    say('Read ' + n + ' settings in ' + (st.pages().length + st.groups().length) + ' groups. Changes need control; TX ones also need the radio not to be transmitting.');
  });
  $('set-search').addEventListener('input', filter);
  $('cw-radio-set').addEventListener('click', () => {   // the radio's CW keyer settings, as its CW keyer panel has them
    $('settings').scrollIntoView();
    if (settings) { $('set-search').value = 'CW'; filter(); } else say('Read settings, then look under CW Mode Settings for the keyer.');
  });
  document.querySelectorAll('button[data-set-search]').forEach(b => b.addEventListener('click', () => {   // a mode's settings, as its Modes list panel has them
    $('settings').scrollIntoView();
    if (settings) { $('set-search').value = b.dataset.setSearch; filter(); } else say('Read settings, then search for ' + b.dataset.setSearch + '.');
  }));
  // A view opened at one of its sections, once the view shows; the section the radio doesn't have stays hidden
  window.pmrOpenAt = (addr, id) => {
    const at = () => { const s = $(id); if (s && !s.hidden) s.scrollIntoView(); };
    if (window.location.hash === '#' + addr) { at(); return; }
    window.addEventListener('hashchange', () => setTimeout(at, 0), { once: true });
    window.location.hash = '#' + addr;
  };
  $('set-tree').addEventListener('click', async ev => {
    const a = ev.target.closest('a[data-at]');
    if (a) {
      ev.preventDefault();
      if ($(a.dataset.at).hidden) say('This radio doesn\'t send that to the app: it is on the radio only.');
      else window.pmrOpenAt(a.getAttribute('href').slice(1), a.dataset.at);
      return;
    }
    const b = ev.target.closest('button[data-act]');
    if (!b || !settings) return;
    const id = Number(b.closest('tr').dataset.item), i = settings.byId.get(id);
    if (b.dataset.act === 'set') { await commit(i, field(b.closest('tr')).value, 'set'); return; }
    if (!control()) { say('Ask for control first: changing a setting needs it.'); return; }
    try {
      if (b.dataset.act === 'off') await settings.set(session, id, 0);
      else if (b.dataset.act === 'settext') await settings.setText(session, id, b.closest('tr').querySelector('[data-act=text]').value);
      else if (i.kind === 5) {   // the radio may ask first: Import channels replaces every channel stored
        if (!(await settings.run(session, id, t => sure(i, i.label + ': ' + t + '. Go ahead?', 'Go ahead: ' + i.label)))) { showValue(i); say(i.label + ': not run.'); return; }
      } else {   // a TX row's step waits for Set, or asks first when it has no field (#77 round 4)
        const f = field(b.closest('tr'));
        const r = await settings.stepButton(session, id, b.dataset.act === 'up' ? 1 : -1, f ? f.value : '', t => sure(i, settings.path(i) + ' is ' + t + ', a TX setting. Change it?', 'Change ' + i.label));
        if (r.wait) { f.value = String(r.shown); say(settings.path(i) + ': press Set to send it (a TX setting).'); return; }
        if (r.declined) { say(settings.path(i) + ': not changed; it holds ' + i.value.text + '.'); return; }
      }
      showValue(i);
      say(settings.path(i) + ': ' + i.value.text + (i.restart ? '. This one takes effect after a restart.' : '.'));
    } catch (e) {   // show what the radio holds now, read again
      await settings.refresh(session, id).catch(() => null);
      showValue(i); say(settings.path(i) + ': the radio refused it (' + S.errorText(e) + '); it holds ' + (i.value ? i.value.text : 'what it had') + '.');
    }
  });
  $('set-tree').addEventListener('change', ev => {
    const f = ev.target.closest('[data-act=value], [data-act=choice]');
    if (f && settings) commit(settings.byId.get(Number(f.closest('tr').dataset.item)), f.value, 'change');
  });
  $('set-tree').addEventListener('wheel', ev => S.wheelGuard(ev, document.activeElement), { passive: false });
  function save(name, text) {
    const a = el('a', { href: URL.createObjectURL(new Blob([text], { type: 'application/json' })), download: name });
    a.click(); setTimeout(() => URL.revokeObjectURL(a.href), 1000);
  }
  $('set-backup').addEventListener('click', async () => {
    const c = await settings.copy(session, control());
    save('settings-backup.json', S.backup(settings, session.radio, null, c.list)); say('Saved a backup of ' + c.list.length + ' settings.' + c.note);
  });
  $('set-restore').addEventListener('change', async () => {
    const file = $('set-restore').files[0];
    $('set-restore').value = '';
    if (!file) return;
    try { plan = settings.plan(S.readBackup(await file.text(), session.radio)); } catch (e) { say(e.message); return; }
    const kept = '';
    const list = $('set-plan-list');
    list.textContent = '';
    $('set-plan-tx').checked = false;   // ticked for the last file, not for this one
    const others = plan.changes.some(c => c.tx && !c.own);
    $('set-plan-tx').parentNode.hidden = !others;
    for (const c of plan.changes) {   // sec-fixes-3: a TX row has its own box, empty until ticked
      const text = c.label + ': ' + (c.vfo ? '' : c.before + ' to ') + c.after + (c.vfo ? ' (the VFO\'s: Channel levels is on)' : '') + (c.clamped !== null && c.clamped !== undefined ? ' (moved into the radio\'s range)' : '') +
        (c.auto ? ' (TX: can transmit by itself, or when a program asks)' : c.crypt ? (c.value ? ' (another key for Crypt and Hop)' : ' (you will send in the clear)') : c.tx ? ' (TX)' : '') + (c.restart ? ' (after a restart)' : '');
      const li = el('li', {}, c.tx ? undefined : text);
      if (c.tx) {
        const box = el('input', { type: 'checkbox' }), lab = el('label', {}, undefined);
        box.addEventListener('change', () => { c.ticked = box.checked; });
        c.box = box; lab.append(box, ' ' + text); li.append(lab);
      }
      list.append(li);
    }
    $('set-plan-text').textContent = plan.changes.length ? plan.changes.length + ' setting' + (plan.changes.length === 1 ? '' : 's') + ' will change' +
      (plan.missing.length ? '; left out, as this radio does not take them: ' + plan.missing.map(m => String(m.label).split(' / ').pop()).join(', ') + '.' : '.') : plan.refused.length || plan.moved.length || plan.older.length || kept ? 'Nothing in this file will be set.' : 'The radio already holds every setting in the file.';
    $('set-plan-text').textContent += S.leftOut(plan) + kept;
    const held = (plan.clamped || []).filter(c => !c.change);   // fix-214-lo-2: clamped to what the radio already holds
    if (held.length) $('set-plan-text').textContent += ' Already at the radio\'s nearest value: ' + held.map(c => String(c.label).split(' / ').pop() + ' ' + c.saved + ', clamped to ' + c.to).join('; ') + '.';
    $('set-plan-go').disabled = !plan.changes.length;
    $('set-plan').hidden = false;
  });
  // every other TX row at once; one that can transmit by itself, or turns Crypt off or changes its key, is ticked by its own box only
  $('set-plan-tx').addEventListener('change', () => { for (const c of plan ? plan.changes : []) if (c.tx && !c.own) { c.ticked = c.box.checked = $('set-plan-tx').checked; } });
  $('set-plan-cancel').addEventListener('click', () => { $('set-plan').hidden = true; plan = null; say('Nothing was changed.'); });
  $('set-plan-go').addEventListener('click', async () => {
    if (!control()) { say('Ask for control first: a restore changes settings.'); return; }
    const r = await settings.restore(session, plan, c => !!c.ticked);
    $('set-plan').hidden = true; draw(); filter();
    say(S.restored(r));
  });

  // The front panel. A click presses the key; holding the button half a second holds it until let go. Each button
  // keeps its own timer and hold, so with two fingers on the panel each key's release is sent. A key whose long press
  // can transmit or change TX (settings.js pressOnly) is never held: a click presses it.
  const buttons = new S.PanelButtons((what, name) => what === 'releaseAll' ? letGo() : key(what, name));
  // every key let go at once: the panel's PTT key (app.js), the knob's turns not yet sent, and the held KEYs
  let turnQ = 0, turning = false;
  function letGo() { letGoPtt(); turnQ = 0; return panel && panel.releaseAll(); }
  function letGoPtt() { if (window.pmrPtt && window.pmrPtt.release) window.pmrPtt.release(); }
  // R/X, NR, DSP and the point: no KEY id, so the app's own control does what the key does (settings.js APP_KEYS)
  function appKey(name) {
    const a = S.APP_KEYS[name] && window.pmrAppKeys && window.pmrAppKeys[name];
    return a && session && (!a.cap || session.has(a.cap)) ? a : null;
  }
  async function key(what, name) {
    const app = appKey(name);
    if (app) {
      if (what === 'release') return;   // a hold acts once, as it starts
      if (!control() && !(app.free && what === 'press')) { pnSay('Ask for control first: the keys change the radio.'); return; }
      try { pnSay(await app[what]()); } catch (e) { pnSay('The radio refused ' + S.keyLabel(name) + ' (' + S.errorText(e) + ').'); }
      return;
    }
    if (!control()) { pnSay('Ask for control first: the keys change the radio.'); return; }
    const shown = S.keyLabel(name);
    try {
      await (what === 'hold' ? panel.hold(name) : what === 'release' ? panel.release(name) : panel.press(name));
      const p = S.panelFor(session && session.radio), look = what === 'press' && p && p.onScreen.includes(name);
      pnSay({ press: 'Pressed ', hold: 'Holding ', release: 'Let go of ' }[what] + shown + (look ? '. Look at the radio\'s screen.' : '.'));
    } catch (e) { pnSay('The radio refused ' + shown + ' (' + S.errorText(e) + ').'); }
  }
  // #ptt's state on the panel's PTT keys: enabled, pressed and on as it is
  function mirrorPtt(b) {
    const p = $('ptt');
    b.disabled = p.disabled; b.setAttribute('aria-pressed', p.getAttribute('aria-pressed') || 'false'); b.classList.toggle('on', p.classList.contains('on'));
  }
  if (window.MutationObserver) new MutationObserver(() => panelKeys().filter(b => b.dataset.ptt).forEach(mirrorPtt)).observe($('ptt'), { attributes: true, attributeFilter: ['disabled', 'aria-pressed', 'class'] });
  // The keys' captions (settings.js PANELS captions, face.js caption) from the status line's values (screen.js)
  let caps = [], capV = null, capHz = 0;
  function captions() { const p = S.panelFor(session && session.radio); for (const c of caps) c.node.textContent = F.caption(p, c.name, capV, capHz); }
  window.pmrCaptions = (v, hz) => { capV = v; capHz = hz; captions(); };
  function withCaption(b, name, radio) {
    const p = S.panelFor(radio);
    if (/^\d$/.test(name)) b.classList.add('pn-digit');
    if (p && p.captions && p.captions[name]) { const node = el('small', { className: 'pn-cap' }); b.append(node); caps.push({ name, node }); }
    return b;
  }
  function keyButton(name, radio) {
    if (name === 'PTT' && window.pmrPtt) {   // PTT on #ptt's own path (app.js): its refusals, its stop, its release
      const b = el('button', { type: 'button', className: 'pn-ptt', title: 'PTT: hold to transmit, as Hold to transmit in the bar.' }, S.keyLabel(name));
      b.dataset.key = name; b.dataset.ptt = '1';
      window.pmrPtt.bind(b); mirrorPtt(b);
      return b;
    }
    if (S.VFO_KEYS[name] && window.pmrVfo && session && session.has(O.Cap.VFO)) {   // no KEY id: VFO_CTL does what the key does
      const b = el('button', { type: 'button', disabled: true, title: S.VFO_KEYS[name] }, S.keyLabel(name));
      b.dataset.key = name; b.dataset.vfo = '1';
      b.addEventListener('click', async () => {
        if (!control()) { pnSay('Ask for control first: the keys change the radio.'); return; }
        pnSay(await window.pmrVfo(name) ? 'Pressed ' + S.keyLabel(name) + '.' : 'The radio refused ' + S.keyLabel(name) + '.');
      });
      return withCaption(b, name, radio);
    }
    if (appKey(name)) {
      const b = el('button', { type: 'button', disabled: true, title: S.APP_KEYS[name] }, S.keyLabel(name));
      b.dataset.key = name; b.dataset.app = '1';
      if (name === '.') b.addEventListener('mousedown', e => e.preventDefault());   // the cursor stays in the frequency box
      buttons.bind(b, name, !!appKey(name).hold);
      return withCaption(b, name, radio);
    }
    if (!S.keyLinked(name)) {   // drawn as on the radio, but the link has no id for it: does nothing
      const b = el('button', { type: 'button', className: 'pn-none', title: S.keyNote(name) }, S.keyLabel(name));
      b.dataset.key = name; b.dataset.none = '1'; b.setAttribute('aria-disabled', 'true');
      b.addEventListener('click', () => pnSay(S.keyNote(name)));
      return withCaption(b, name, radio);
    }
    const b = el('button', { type: 'button', disabled: true }, S.keyLabel(name));
    b.dataset.key = name;
    const note = S.holdNote(radio, name);
    if (note) b.title = note;
    buttons.bind(b, name, S.keyHolds(radio, name));   // settings.js PanelButtons: press, hold and let go
    return withCaption(b, name, radio);
  }
  // Off a phone, the knob block: a ring to turn (face.js Knob: drag, wheel, keys), its first key as the cap to press
  function knobBlock(g, radio) {
    const name = g.rows[0] && g.rows[0][0], cap = name ? keyButton(name, radio) : null;
    const ring = el('div', { className: 'pn-ring', tabIndex: 0, title: 'Tuning knob: drag around its ring, or up and down over its cap, or use the wheel or the arrow keys, to turn it; tap its cap to press it.' });
    ring.setAttribute('role', 'spinbutton'); ring.setAttribute('aria-label', 'Tuning knob'); ring.setAttribute('aria-valuetext', 'turns the radio\'s tuning knob');
    if (cap) ring.append(cap);
    const knob = new F.Knob((what, n) => (what === 'turn' ? turn(n) : what === 'drag' ? name && buttons.cancel(name) : name && S.keyLinked(name) ? key('press', name) : null), deg => ring.style.setProperty('--turn', deg + 'deg'));
    knob.bind(ring, cap);
    const why = el('p', { id: 'face-why' }); why.setAttribute('role', 'status'); why.setAttribute('aria-live', 'polite');
    return [ring, el('p', { className: 'pn-knobcap' }, g.label), why];
  }
  // The keys for this radio's model and variant (settings.js PANELS), each block as on the radio; none, with a line
  // saying so, for one with no table
  // Off a phone around the screen (face.js sides), on a phone in the Front panel view.
  function drawPanel(radio) {
    letGoPtt();   // a held PTT key is let go before its button goes (app.js): its own release would never come
    const box = $('pn-keys'), p = S.panelFor(radio), face = wide.matches && !(window.pmrApp && window.pmrApp.inDash && window.pmrApp.inDash());   // inside Dashboard a picture on its own page
    if (document.body && document.body.dataset) document.body.dataset.face = p ? 'on' : 'off';   // off: the columns beside the screen take no room
    for (const id of ['pn-keys', 'face-l', 'face-r']) $(id).textContent = '';
    caps = [];
    $('pn-turn').hidden = !p;
    $('pn-screen').textContent = p ? S.screenLine(p) : '';
    if (!p) {
      const none = radio ? 'The app has no front panel for this radio (model ' + radio.model + ', board ' + radio.variant + '), so it shows no keys.' : 'Connect to a radio to see its keys.';
      box.append(el('p', {}, none));
      return;
    }
    const block = g => {
      const div = el('div', { className: 'pn-group' + (g.knob ? ' pn-knob' : '') });
      div.setAttribute('role', 'group'); div.setAttribute('aria-label', g.label);
      if (g.knob && face) { div.append(...knobBlock(g, radio)); return div; }
      div.style.setProperty('--cols', String(Math.max(...g.rows.map(r => r.length))));
      for (const r of g.rows) { const row = el('div', { className: 'pn-row' }); for (const name of r) row.append(keyButton(name, radio)); div.append(row); }
      return div;
    };
    if (!face) for (const g of p.blocks) box.append(block(g));
    else { const s = F.sides(p); for (const g of s.left) $('face-l').append(block(g)); for (const g of s.right) $('face-r').append(block(g)); }
    captions();
  }
  drawPanel(null);
  // Turns made while one is on its way are added up and go as one once it is answered (at most 127 steps a KEY: its
  // steps are a signed byte), so on a slow link no backlog keeps tuning after the input stops. A refusal drops the rest.
  const turn = async steps => {
    if (!control()) { pnSay('Ask for control first: tuning changes the radio.'); return; }
    turnQ += steps;
    if (turning) return;
    turning = true;
    try {
      while (turnQ) {
        const n = Math.max(-127, Math.min(127, turnQ)), a = Math.abs(n);
        turnQ -= n;
        try { await panel.turn(n); pnSay('Turned the tuning knob ' + (n > 0 ? 'up' : 'down') + (a === 1 ? ' a step.' : ' ' + a + ' steps.')); } catch (e) { turnQ = 0; pnSay('The radio refused the turn (' + S.errorText(e) + ').'); }
      }
    } finally { turning = false; }
  };
  $('pn-ccw').addEventListener('click', () => turn(-1));
  $('pn-cw').addEventListener('click', () => turn(1));
  buttons.watch(window, document);
  // Across 40rem the keys move between the screen's sides and the Front panel view: every key let go first
  wide.addEventListener('change', () => { buttons.letGoAll(); drawPanel(session && session.radio); enable(); });

  window.pmrViews = {
    connected(s) {
      buttons.letGoAll();   // before the old panel goes and the keys are drawn again: no timer or hold left behind
      session = s; settings = null; plan = null; $('set-plan').hidden = true; panel = new S.Panel(s); buttons.follow(s); $('set-tree').textContent = ''; drawPanel(s.radio);
      s.on('state', f => { if (settings) settings.rebound(s, f).then(redraw, () => {}); });   // fix-344-4
      s.on('setting', f => { const i = settings && settings.apply(f); if (i) { showValue(i); if (f.flags & O.SF.PUSHED) say(settings.path(i) + ' changed on the radio: ' + f.text + '.'); } });
      enable();
    },
    closed() { buttons.letGoAll(); session = null; enable(); },   // every timer stopped, every held key let go
    async withSettings(channelFile) {   // { file, note }
      if (!settings) return { file: channelFile, note: '' };
      const c = await settings.copy(session, control());
      return { file: S.backup(settings, session.radio, channelFile, c.list), note: c.note };
    },
  };
})();
