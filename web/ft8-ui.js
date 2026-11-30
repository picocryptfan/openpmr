/* The FT8 and FT4 panel: the mode (FT8_CTL), the slot clock (FT8_STATE, FT8_CLOCK) and the decodes (FT8_LIST), newest
 * slot at the top. Shown when the radio has the FT8 cap. Receive only. Hooks into app.js's pmrViews beside settings-ui.js. */
(function () {
  const O = window.Oproto, F = window.OprotoFt8;
  const $ = id => document.getElementById(id);
  const decodes = new F.Decodes();
  let session = null, ft8 = null;
  const control = () => session && session.connected && session.access === O.Access.CONTROL;
  const say = t => { $('ft8-why').textContent = t; };
  const el = (tag, cls, text) => { const e = document.createElement(tag); if (cls) e.className = cls; if (text !== undefined) e.textContent = text; return e; };

  function enable() {
    const on = !!(session && session.connected && session.has(O.Cap.FT8));
    $('ft8-mode').disabled = $('ft8-clock').disabled = !(on && control());
  }
  function showState(f) {
    ft8 = f;
    $('ft8-mode').value = String(f.mode);
    const parts = [f.mode ? 'Decoding ' + O.FT8_MODES[f.mode] + '.' : 'Not decoding.',
      'Slot clock: ' + (O.FT8_CLOCKS[f.clock] || 'source ' + f.clock) + ', ' + F.timeOfDay(f.utc_ms) + ' UTC when read.'];
    if (f.slice_cycles) parts.push('Longest decode step: ' + f.slice_cycles.toLocaleString() + ' CPU cycles.');
    $('ft8-state').textContent = parts.join(' ');
  }
  function draw() {
    const table = $('ft8-table');
    table.querySelectorAll('tbody').forEach(b => b.remove());
    for (const s of decodes.slots) {
      const body = el('tbody'), when = s.time + (s.mode === 2 ? ' FT4' : '');
      if (!s.lines.length) {
        const tr = el('tr');
        tr.append(el('td', 'utc', when), el('td', 'num'), el('td', 'num dt'), el('td', 'num'), el('td', 'msg', s.done ? 'No decodes' : '...'));
        body.append(tr);
      }
      s.lines.forEach((l, i) => {
        const [snr, dt, hz, text] = F.cells(l), tr = el('tr', l.kind === 1 ? 'cq' : '');
        tr.append(el('td', 'utc', i ? '' : when), el('td', 'num', snr), el('td', 'num dt', dt), el('td', 'num', hz), el('td', 'msg', text));
        body.append(tr);
      });
      table.append(body);
    }
  }
  async function run(what, fn) {
    if (!control()) { say('Take control of the radio first.'); return; }
    try { showState(await fn()); say(what()); } catch (e) { if (ft8) $('ft8-mode').value = String(ft8.mode); say(e.message); }
  }
  $('ft8-mode').onchange = () => {
    const mode = +$('ft8-mode').value;
    run(() => mode ? O.FT8_MODES[mode] + ' on: decodes show here at the end of each slot.' : 'Decoding off.', () => F.setMode(session, mode));
  };
  $('ft8-clock').onclick = () => run(() => "Slot clock set from this device's clock, " + F.timeOfDay(F.dayMs(Date.now())) + ' UTC. FT8 needs it within about a second.', () => F.setClock(session));
  $('ft8-clear').onclick = () => { decodes.clear(); draw(); };

  const views = window.pmrViews || {};
  window.pmrViews = Object.assign({}, views, {
    connected(s) {
      if (views.connected) views.connected(s);
      session = s; ft8 = null;
      $('ft8').hidden = !s.has(O.Cap.FT8);
      $('ft8-state').textContent = '';
      say('Pick FT8 or FT4 to start decoding; that and the clock need control.');
      s.on('ft8state', showState).on('ft8list', f => { decodes.add(f); draw(); }).on('access', enable);
      enable();
    },
    closed() { if (views.closed) views.closed(); session = null; enable(); say('Not connected. The list stays until you clear it.'); },
  });
})();
