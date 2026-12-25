/* The world's channel lists on the Channels page (world.js): where the radio is used, that area's lists and the ones used
 * everywhere, or every list by type, with ticks for an area, a type, a list or a channel. What is ticked goes into empty
 * places only, through the page's confirm step and its write (app.js's window.pmrChannels). */
(function () {
  'use strict';
  const O = window.Oproto, W = window.OprotoWorld;
  const $ = id => document.getElementById(id);
  const ch = () => window.pmrChannels;
  const n = x => x.toLocaleString('en-CA'), some = (x, one) => n(x) + ' ' + one + (x === 1 ? '' : 's');
  let session = null, area = -1, chosen = false, byType = false, picks = new Set(), open = new Set(), ticks = [];

  const el = (tag, cls, text) => { const e = document.createElement(tag); if (cls) e.className = cls; if (text) e.textContent = text; return e; };
  const button = (text, on, go) => { const b = el('button', '', text); b.type = 'button'; b.setAttribute('aria-pressed', String(on)); b.addEventListener('click', go); return b; };
  // a tick over some rows: on when all are, half when some are; a press sets them all
  function tick(rows, name) {
    const box = el('input'), label = el('label', 'w-tick');
    box.type = 'checkbox';
    box.addEventListener('change', () => { for (const r of rows) if (box.checked) picks.add(r); else picks.delete(r); count(); });
    ticks.push({ box, rows });
    label.append(box, el('span', '', name));
    return label;
  }
  function listOf(list, rows, wide, place) {
    const li = el('li', 'w-list'), head = el('div', 'w-head'), id = place + '/' + list.id, about = el('p', 'w-about');
    const unsure = rows.filter(r => r.unsure).length;
    const show = el('button', '', some(rows.length, 'channel'));
    let body = null, on = open.has(id) || rows.length < list.rows.length;   // a search opens the lists it narrows
    show.type = 'button';
    const draw = () => {
      show.setAttribute('aria-expanded', String(on));
      show.setAttribute('aria-label', (on ? 'Hide ' : 'Show ') + list.name + ', ' + some(rows.length, 'channel'));
      if (!on) { if (body) body.hidden = true; return; }
      if (!body) {
        body = el('ul', 'w-rows');
        for (const r of rows) {
          const row = el('li'), t = tick([r], r.number + '  ' + r.name);
          row.append(t, el('span', 'w-about', W.details(r)));
          body.append(row);
        }
        li.append(body);
      }
      body.hidden = false;
    };
    show.addEventListener('click', () => { on = !on; if (on) open.add(id); else open.delete(id); draw(); count(); });
    about.textContent = [list.about, wide && list.areas.map(a => W.areas[a]).join(', '), list.flag,
      unsure && (unsure === rows.length ? 'Not confirmed by a second source' : some(unsure, 'channel') + ' not confirmed by a second source')].filter(Boolean).join('. ');
    head.append(tick(rows, list.name), show);
    li.append(head, about);
    draw();
    return li;
  }
  function draw() {
    const where = $('ch-world-areas'), out = $('ch-world-lists'), q = $('ch-world-find').value;
    ticks = [];
    $('ch-world-where').hidden = byType;
    where.textContent = ''; out.textContent = '';
    W.areas.forEach((name, a) => where.append(button(name, a === area, () => choose(a))));
    $('ch-world-region').setAttribute('aria-pressed', String(!byType));
    $('ch-world-type').setAttribute('aria-pressed', String(byType));
    if (byType || area >= 0) for (const g of W.groups(byType ? -1 : area)) {
      const types = g.types.map(t => ({ name: t.name, lists: t.lists.map(l => ({ l, rows: W.found(l, q) })).filter(x => x.rows.length) })).filter(t => t.lists.length);
      const rowsOf = t => t.lists.flatMap(x => x.rows);
      if (!types.length) continue;
      if (g.name) { const h = el('h3', 'w-area'); h.append(tick(types.flatMap(rowsOf), g.name), el('small', '', some(W.different(types.flatMap(rowsOf)), 'different channel'))); out.append(h); }
      for (const t of types) {
        const h = el(g.name ? 'h4' : 'h3', 'w-type'), ul = el('ul', 'w-lists');
        h.append(tick(rowsOf(t), t.name));
        for (const x of t.lists) ul.append(listOf(x.l, x.rows, byType, g.name));
        out.append(h, ul);
      }
    }
    if (!ticks.length) out.append(el('p', '', byType || area >= 0 ? 'No channel here matches that search.' : 'Pick a place above and its lists show here.'));
    count();
  }
  // the ticks as they stand, and the places they need beside the places there are
  function count() {
    if ($('ch-world').hidden) return;
    for (const { box, rows } of ticks) { const k = rows.filter(r => picks.has(r)).length; box.checked = k === rows.length; box.indeterminate = k > 0 && k < rows.length; }
    const work = ch() ? ch().work() : [], p = W.plan(picks, work, ch() ? ch().info() : null), all = p.need + p.have + p.off.length;
    const shown = new Set(ticks.flatMap(t => t.rows)), away = W.different([...picks].filter(r => !shown.has(r)));
    $('ch-world-count').textContent = [
      some(all, 'channel') + ' ticked' + (away ? ', ' + n(away) + ' of them in lists not shown now' : ''),
      p.have && n(p.have) + ' already on the radio', p.off.length && n(p.off.length) + ' this radio can’t tune',
      work.length ? some(p.need, 'empty place') + ' needed, ' + n(p.free) + ' free' + (p.full.length ? ': ' + n(p.full.length) + ' too many' : '')
        : 'Read the channels first to see how many places are free'].filter(Boolean).join('. ') + '.';
    $('ch-world-add').disabled = !p.need;
    $('ch-world-none').disabled = !picks.size;
  }
  function choose(a) { chosen = true; area = a; picks = W.first(a); open = new Set(); draw(); }
  // the first guess is the radio's own Region setting, until the user picks a place
  async function guess() {
    if (!session || !session.has(O.Cap.SETTINGS)) return;
    try {
      const a = W.areaOf((await session.request(O.T.SET_GET, { item: W.REGION }, [O.T.SETTING])).value);
      if (a >= 0 && !chosen) { choose(a); chosen = false; }
    } catch (e) { /* no such setting: the user picks */ }
  }
  // Places filled on the radio since the table was read: the confirm step must not write over them.
  async function filled(add) {
    const at = new Set(add.map(x => x.chan.index)), low = Math.min(...at), high = Math.max(...at);
    const got = await session.request(O.T.CHAN_READ, { first: low, count: high - low + 1 }, [O.T.CHAN_END], O.T.CHAN);
    return got.items.filter(c => c.rx_hz && at.has(c.index)).map(c => c.index);
  }
  function show(again) {
    const c = ch();
    if (!c || !session) { if (c) c.say('Connect to the radio and read its channels first.'); return; }
    if (!c.work().length) { c.say('Read the channels first, so the empty places are known.'); return; }
    if (!c.info()) { c.say('This radio’s firmware takes no channels from the app.'); return; }
    const p = W.plan(picks, c.work(), c.info()), edits = c.pending();
    if (!p.add.length) { c.say(p.need ? 'The radio has no empty place left. Clear a channel first.' : 'Nothing to add: the radio has these channels already, or can’t tune them.'); return; }
    const text = some(p.add.length, 'channel') + ' to add' + (p.have ? '; ' + n(p.have) + ' already on the radio' : '') + (p.off.length ? '; ' + n(p.off.length) + ' this radio can’t tune' : '')
      + (p.full.length ? '; the empty places run out, so ' + n(p.full.length) + ' are left out, listed at the end' : '') + '. Your own channels stay as they are.'
      + (edits ? ' Your ' + (edits === 1 ? 'edit' : n(edits) + ' edits') + ' in the table not yet written will be written too.' : '') + ' Writing puts them in these empty places:';
    const lines = p.add.map(x => 'Channel ' + x.chan.index + ': ' + x.chan.name + ', ' + W.details(x.row)).concat(p.full.map(r => 'Left out: ' + r.name + ', ' + W.mhz(r)));
    c.showPlan(text, lines, async () => {
      const now = W.plan(picks, c.work(), c.info());
      if (JSON.stringify(now.add.map(x => x.chan)) !== JSON.stringify(p.add.map(x => x.chan))) { show('The table or the ticks changed since that list was made. Here it is again: check it, then write it or cancel.'); return; }
      let busy;
      try { busy = await filled(p.add); } catch (e) { c.say('Could not check the places on the radio, so nothing was written: ' + e.message); return; }
      if (busy.length) { c.say('Channel ' + busy.join(', ') + ' was filled on the radio after the channels were read. Nothing was written: read the channels again, then add these.'); return; }
      const w = c.work();
      for (const x of p.add) w[x.chan.index] = x.chan;
      await c.write();
    });
    c.say(again || 'Check the list, then write it or cancel.');
  }

  $('ch-world-open').addEventListener('click', () => {
    const on = $('ch-world').hidden;
    $('ch-world').hidden = !on;
    $('ch-world-open').setAttribute('aria-expanded', String(on));
    if (on) { draw(); guess(); }
  });
  $('ch-world-region').addEventListener('click', () => { byType = false; draw(); });
  $('ch-world-type').addEventListener('click', () => { byType = true; draw(); });
  $('ch-world-find').addEventListener('input', draw);
  $('ch-world-none').addEventListener('click', () => { picks = new Set(); count(); });
  $('ch-world-add').addEventListener('click', () => show());
  window.pmrWorld = { count };   // app.js says when the table changed

  const views = window.pmrViews || {};
  window.pmrViews = Object.assign({}, views, {
    connected(s) { if (views.connected) views.connected(s); session = s; if (!$('ch-world').hidden) guess(); },
    closed() { if (views.closed) views.closed(); session = null; },
  });
})();
