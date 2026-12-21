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
    const tun = on && session.has(O.Cap.TUNER);   // ctl-tune
    $('tun-row').hidden = !tun; $('tun-go').disabled = !tun; $('tun-stop').disabled = !tun;
    $('set-search').disabled = $('set-backup').disabled = !settings;
    $('set-restore').disabled = !(settings && on);
    for (const b of document.querySelectorAll('#panel button')) b.disabled = !keys;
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
    if (i.kind >= 1 && i.kind <= 3) ctl.append(btn('down', '−', 'Step down'), ' ', btn('up', '+', 'Step up'));
    if (i.kind === 2) {
      const inp = el('input', { type: 'number', min: i.value ? i.value.min : 0, max: i.value ? i.value.max : 0, className: 'num' });
      inp.dataset.act = 'value'; inp.setAttribute('aria-label', 'Value for ' + i.label);
      ctl.append(' ', inp, ' ', btn('set', 'Set', 'Set'));
    }
    if (i.kind === 5) ctl.append(btn('up', 'Run', 'Run'));
    if (i.kind === 6) {   // a text row: the radio refuses what the row can't hold (ERROR 3)
      const inp = el('input', { type: 'text', maxLength: 32, className: 'txt' });
      inp.dataset.act = 'text'; inp.setAttribute('aria-label', 'Text for ' + i.label);
      ctl.append(inp, ' ', btn('settext', 'Set', 'Set'));
    }
    tr.append(name, val, ctl);
    return tr;
  }
  function showValue(i) {   // every row of it: a radio page's and the menu's
    for (const tr of document.querySelectorAll('#set-tree tr[data-item="' + i.item + '"]')) {
      tr.querySelector('[data-k=text]').textContent = i.value ? i.value.text : '';
      const inp = tr.querySelector('[data-act=value], [data-act=text]');
      if (inp && i.value && document.activeElement !== inp) inp.value = i.kind === 6 ? i.value.text : i.value.value;
    }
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
    if (!control()) { say('Ask for control first: changing a setting needs it.'); return; }
    try {
      const v = b.dataset.act === 'set' ? Number(b.closest('tr').querySelector('[data-act=value]').value) : null;
      if (b.dataset.act === 'settext') await settings.setText(session, id, b.closest('tr').querySelector('[data-act=text]').value);
      else if (b.dataset.act === 'set') await settings.set(session, id, v);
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

  // The front panel. A click presses the key; holding the button half a second holds it until let go.
  const ORDER = ['1', '2', '3', 'MODE', 'BAND', 'MENU', '4', '5', '6', 'RF', 'BW', 'AF', '7', '8', '9', 'PA', 'UP', 'DOWN', '0', 'LEFT', 'RIGHT'];
  let holdTimer = null, held = null, wasHeld = false;
  async function key(what, name) {
    if (!control()) { pnSay('Ask for control first: the keys change the radio.'); return; }
    try {
      await (what === 'hold' ? panel.hold(name) : what === 'release' ? panel.release(name) : panel.press(name));
      pnSay({ press: 'Pressed ', hold: 'Holding ', release: 'Let go of ' }[what] + name + '.');
    } catch (e) { pnSay('The radio refused ' + name + ' (' + S.errorText(e) + ').'); }
  }
  for (const name of ORDER) {
    const b = el('button', { type: 'button', disabled: true }, name);
    b.dataset.key = name;
    b.addEventListener('pointerdown', () => { wasHeld = false; clearTimeout(holdTimer); holdTimer = setTimeout(() => { held = name; wasHeld = true; key('hold', name); }, 500); });
    const up = () => { clearTimeout(holdTimer); if (held === name) { held = null; key('release', name); } };
    b.addEventListener('pointerup', up); b.addEventListener('pointerleave', up); b.addEventListener('pointercancel', up);
    b.addEventListener('click', () => { if (!wasHeld) key('press', name); wasHeld = false; });
    $('pn-keys').append(b);
  }
  const turn = async steps => {
    if (!control()) { pnSay('Ask for control first: tuning changes the radio.'); return; }
    try { await panel.turn(steps); pnSay('Turned the tuning knob ' + (steps > 0 ? 'up' : 'down') + ' a step.'); } catch (e) { pnSay('The radio refused the turn (' + S.errorText(e) + ').'); }
  };
  $('pn-ccw').addEventListener('click', () => turn(-1));
  $('pn-cw').addEventListener('click', () => turn(1));
  window.addEventListener('blur', () => { clearTimeout(holdTimer); if (panel) panel.releaseAll(); held = null; });

  async function tune(start) {   // ctl-tune: the radio's long TUNE press, or a press that stops its tune
    if (start && !control()) { say('Ask for control first: a tune transmits.'); return; }
    try { await session.tune(start); say(start ? 'Asked the radio to tune; the tuner line shows what it did.' : 'Asked the radio to stop the tune.'); }
    catch (e) { say('The radio refused the ' + (start ? 'tune' : 'stop') + ' (' + S.errorText(e) + ').'); }
  }
  $('tun-go').addEventListener('click', () => tune(true));
  $('tun-stop').addEventListener('click', () => tune(false));

  window.pmrViews = {
    connected(s) {
      session = s; settings = null; panel = new S.Panel(s); $('set-tree').textContent = '';
      s.on('setting', f => { const i = settings && settings.apply(f); if (i) { showValue(i); say(settings.path(i) + ' changed on the radio: ' + f.text + '.'); } });
      s.on('tuner', f => { $('tun-state').textContent = S.tunerText(f); });
      $('tun-state').textContent = S.tunerText(s.tuner);
      enable();
    },
    closed() { if (panel) panel.releaseAll(); session = null; enable(); },
    withSettings(channelFile) { return settings ? S.backup(settings, session.radio, channelFile) : channelFile; },
  };
})();
