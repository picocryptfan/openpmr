/* SPDX-License-Identifier: GPL-3.0-or-later
 * PMR-171 open firmware web app: the Settings and Front panel views on the page (logic in settings.js).
 * app.js calls pmrViews.connected(session) once connected and pmrViews.closed() when the link ends. */
(function () {
  const O = window.Oproto, S = window.OprotoSettings;
  const $ = id => document.getElementById(id);
  let session = null, settings = null, panel = null, plan = null;
  const control = () => session && session.connected && session.access === O.Access.CONTROL;
  const say = t => { $('set-why').textContent = t; };
  const pnSay = t => { $('pn-why').textContent = t; };
  const el = (tag, attrs, text) => { const e = document.createElement(tag); Object.assign(e, attrs || {}); if (text !== undefined) e.textContent = text; return e; };

  function enable() {
    const on = !!(session && session.connected), keys = on && session.has(O.Cap.KEYS);
    $('set-read').disabled = !(on && session.has(O.Cap.SETTINGS));
    $('set-search').disabled = $('set-backup').disabled = !settings;
    $('set-restore').disabled = !(settings && on);
    for (const b of document.querySelectorAll('#panel button:not([data-none])')) b.disabled = !keys;
  }
  function row(i, label) {   // label: the radio page's name for it, the menu's shown on hover
    const tr = el('tr', { className: i.on ? '' : 'dim', title: i.on ? '' : 'Not in use in this mode or band' });
    tr.dataset.item = i.item;
    const name = el('td', label ? { title: 'In the menu: ' + settings.path(i) } : {}, label || i.label);
    if (i.tx) name.append(' ', el('span', { className: 'tx-mark', title: 'TX-related: set only while not transmitting' }, 'TX'));
    if (i.restart) name.append(' ', el('span', { className: 'note' }, '(after a restart)'));
    const val = el('td'), ctl = el('td');
    val.append(el('span', {}, ''));
    val.firstChild.dataset.k = 'text';
    const btn = (act, label, aria) => { const b = el('button', { type: 'button', title: aria }, label); b.dataset.act = act; b.setAttribute('aria-label', aria + ': ' + i.label); return b; };
    const c = settings.controlOf(i);   // A-9: which control, in settings.js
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
      if (inp && i.value && (force || document.activeElement !== inp)) inp.value = i.kind === 6 ? i.value.text : String(i.kind === 2 ? settings.shownValue(i, i.value.value) : i.value.value);
    }
  }
  const field = tr => tr.querySelector('[data-act=value], [data-act=choice]');
  // A select or typed value: sent on change, a TX row's by its Set button; a refusal puts the radio's value back.
  async function commit(i, raw, how) {
    if (!control()) { showValue(i, true); say('Ask for control first: changing a setting needs it.'); return; }
    const r = await settings.change(session, i.item, raw, how);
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
    tree.append(el('h3', {}, 'UHSDR menu'));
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
    const n = st.items.filter(i => i.kind !== 0).length;
    say('Read ' + n + ' settings in ' + st.groups().length + ' groups. Changes need control; TX ones also need the radio not to be transmitting.');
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
  $('set-tree').addEventListener('click', async ev => {
    const b = ev.target.closest('button[data-act]');
    if (!b || !settings) return;
    const id = Number(b.closest('tr').dataset.item), i = settings.byId.get(id);
    if (b.dataset.act === 'set') { await commit(i, field(b.closest('tr')).value, 'set'); return; }
    if (!control()) { say('Ask for control first: changing a setting needs it.'); return; }
    try {
      if (b.dataset.act === 'settext') await settings.setText(session, id, b.closest('tr').querySelector('[data-act=text]').value);
      else if (i.kind === 5) {   // the radio may ask first: Import channels replaces every channel stored
        if (!(await settings.run(session, id, t => window.confirm(i.label + ': ' + t + '. Go ahead?')))) { showValue(i); say(i.label + ': not run.'); return; }
      } else await settings.step(session, id, b.dataset.act === 'up' ? 1 : -1);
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
  $('set-backup').addEventListener('click', () => { save('settings-backup.json', S.backup(settings, session.radio)); say('Saved a backup of ' + settings.backup().length + ' settings.'); });
  $('set-restore').addEventListener('change', async () => {
    const file = $('set-restore').files[0];
    $('set-restore').value = '';
    if (!file) return;
    try { plan = settings.plan(S.readBackup(await file.text(), session.radio)); } catch (e) { say(e.message); return; }
    const list = $('set-plan-list');
    list.textContent = '';
    for (const c of plan.changes) list.append(el('li', {}, c.label + ': ' + c.before + ' to ' + c.after + (c.tx ? ' (TX)' : '') + (c.restart ? ' (after a restart)' : '')));
    $('set-plan-text').textContent = plan.changes.length ? plan.changes.length + ' setting' + (plan.changes.length === 1 ? '' : 's') + ' will change' +
      (plan.missing.length ? '; left out, as this radio does not take them: ' + plan.missing.map(m => String(m.label).split(' / ').pop()).join(', ') + '.' : '.') : 'The radio already holds every setting in the file.';
    $('set-plan-go').disabled = !plan.changes.length;
    $('set-plan').hidden = false;
  });
  $('set-plan-cancel').addEventListener('click', () => { $('set-plan').hidden = true; plan = null; say('Nothing was changed.'); });
  $('set-plan-go').addEventListener('click', async () => {
    if (!control()) { say('Ask for control first: a restore changes settings.'); return; }
    const r = await settings.restore(session, plan, $('set-plan-tx').checked);
    $('set-plan').hidden = true; draw(); filter();
    say('Set ' + r.done + (r.skipped ? '; left ' + r.skipped + ' TX settings as they were' : '') +
      (r.errors.length ? '; refused: ' + r.errors.map(x => x.label + ' (' + x.error + ')').join(', ') : '') + '.');
  });

  // The front panel. A click presses the key; holding the button half a second holds it until let go. Each button
  // keeps its own timer and hold, so with two fingers on the panel each key's release is sent. A key whose long press
  // can transmit or change TX (settings.js pressOnly) is never held: a click presses it.
  const holds = new Map();   // key name -> its button's timer while pressed down
  async function key(what, name) {
    if (!control()) { pnSay('Ask for control first: the keys change the radio.'); return; }
    const shown = S.keyLabel(name);
    try {
      await (what === 'hold' ? panel.hold(name) : what === 'release' ? panel.release(name) : panel.press(name));
      pnSay({ press: 'Pressed ', hold: 'Holding ', release: 'Let go of ' }[what] + shown + '.');
    } catch (e) { pnSay('The radio refused ' + shown + ' (' + S.errorText(e) + ').'); }
  }
  function keyButton(name, radio) {
    if (!S.keyLinked(name)) {   // drawn as on the radio, but the link has no id for it: does nothing
      const b = el('button', { type: 'button', className: 'pn-none', title: S.keyNote(name) }, S.keyLabel(name));
      b.dataset.key = name; b.dataset.none = '1'; b.setAttribute('aria-disabled', 'true');
      b.addEventListener('click', () => pnSay(S.keyNote(name)));
      return b;
    }
    const b = el('button', { type: 'button', disabled: true }, S.keyLabel(name));
    b.dataset.key = name;
    const canHold = S.keyHolds(radio, name), note = S.holdNote(radio, name);
    if (note) b.title = note;
    let wasHeld = false, isHeld = false;
    b.addEventListener('pointerdown', () => {
      wasHeld = false; clearTimeout(holds.get(name));
      if (!canHold) return;
      holds.set(name, setTimeout(() => { isHeld = wasHeld = true; key('hold', name); }, 500));
    });
    const up = () => { clearTimeout(holds.get(name)); holds.delete(name); if (isHeld) { isHeld = false; key('release', name); } };
    b.addEventListener('pointerup', up); b.addEventListener('pointerleave', up); b.addEventListener('pointercancel', up);
    b.addEventListener('click', () => { if (!wasHeld) key('press', name); wasHeld = false; });
    return b;
  }
  // The keys for this radio's model and variant (settings.js PANELS), each block as on the radio; none, with a line
  // saying so, for one with no table
  function drawPanel(radio) {
    const box = $('pn-keys'), p = S.panelFor(radio);
    box.textContent = '';
    $('pn-turn').hidden = !p;
    if (!p) {
      box.append(el('p', {}, radio ? 'The app has no front panel for this radio (model ' + radio.model + ', board ' + radio.variant + '), so it shows no keys.' : 'Connect to a radio to see its keys.'));
      return;
    }
    for (const g of p.blocks) {
      const div = el('div', { className: 'pn-group' + (g.knob ? ' pn-knob' : '') });
      div.setAttribute('role', 'group'); div.setAttribute('aria-label', g.label);
      for (const r of g.rows) { const row = el('div', { className: 'pn-row' }); for (const name of r) row.append(keyButton(name, radio)); div.append(row); }
      box.append(div);
    }
  }
  drawPanel(null);
  const turn = async steps => {
    if (!control()) { pnSay('Ask for control first: tuning changes the radio.'); return; }
    try { await panel.turn(steps); pnSay('Turned the tuning knob ' + (steps > 0 ? 'up' : 'down') + ' a step.'); } catch (e) { pnSay('The radio refused the turn (' + S.errorText(e) + ').'); }
  };
  $('pn-ccw').addEventListener('click', () => turn(-1));
  $('pn-cw').addEventListener('click', () => turn(1));
  window.addEventListener('blur', () => { for (const t of holds.values()) clearTimeout(t); holds.clear(); if (panel) panel.releaseAll(); });

  window.pmrViews = {
    connected(s) {
      session = s; settings = null; panel = new S.Panel(s); $('set-tree').textContent = ''; drawPanel(s.radio);
      s.on('setting', f => { const i = settings && settings.apply(f); if (i) { showValue(i); say(settings.path(i) + ' changed on the radio: ' + f.text + '.'); } });
      enable();
    },
    closed() { if (panel) panel.releaseAll(); session = null; enable(); },
    withSettings(channelFile) { return settings ? S.backup(settings, session.radio, channelFile) : channelFile; },
  };
})();
