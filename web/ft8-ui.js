/* The FT8 and FT4 panel: the mode (FT8_CTL), the slot clock (FT8_STATE, FT8_CLOCK) and the decodes (FT8_LIST), newest
 * slot at the top. Shown when the radio has the FT8 cap. With cap bit 14 the send panel: the station (FT8_STATION), the
 * slots and offset, Call CQ, Answer on a decode, Send once and Stop (FT8_SEND), and the run (FT8_TX). Each send is one
 * tap; nothing here sends on its own. Hooks into app.js's pmrViews beside settings-ui.js. */
(function () {
  const O = window.Oproto, F = window.OprotoFt8;
  const $ = id => document.getElementById(id);
  const decodes = new F.Decodes();
  let session = null, ft8 = null, tx = null;
  const canSend = () => !!(session && session.connected && session.has(O.Cap.FT8_TX));
  const control = () => session && session.connected && session.access === O.Access.CONTROL;
  const say = t => { $('ft8-why').textContent = t; };
  const el = (tag, cls, text) => { const e = document.createElement(tag); if (cls) e.className = cls; if (text !== undefined) e.textContent = text; return e; };

  function enable() {
    const on = !!(session && session.connected && session.has(O.Cap.FT8));
    $('ft8-mode').disabled = $('ft8-clock').disabled = !(on && control());
    const send = canSend() && control();
    ['ft8-station-set', 'ft8-cq', 'ft8-once'].forEach(id => { $(id).disabled = !send; });
    $('ft8-stop').disabled = !canSend(); // always there: a refusal says why
    $('ft8-table').classList.toggle('can-send', send);
    draw();
  }
  // Sending: one FT8_SEND a tap; FT8_TX answers and is pushed as the run goes
  const sayTx = t => { $('ft8-tx').textContent = t; };
  function showTx(f) { tx = f; sayTx(F.txLine(f)); $('ft8-stop').classList.toggle('on', f.run !== 0); }
  const parity = () => +$('ft8-parity').value, hz = () => +$('ft8-hz').value;
  async function sendNow(what, action, text, odd) {
    if (!control()) { sayTx('Take control of the radio first.'); return; }
    try { showTx(await F.send(session, action, odd === undefined ? parity() : odd, hz(), text)); say(what); } catch (e) { sayTx(e.message); }
  }
  // an answer goes in the slot opposite the decode's, not the even/odd pick (as the panel)
  function answer(l, slot) { sendNow('Answering ' + (F.caller(l.text) || l.text) + '.', O.Ft8Send.ANSWER, l.text, F.answerParity(slot)); }
  function showState(f) {
    ft8 = f;
    $('ft8-mode').value = String(f.mode);
    const parts = [f.mode ? 'Decoding ' + F.modeName(f.mode) + '.' : 'Not decoding.',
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
        tr.append(el('td', 'utc', when), el('td', 'num'), el('td', 'num dt'), el('td', 'num'), el('td', 'msg', s.done ? 'No decodes' : '...'), el('td', 'ans'));
        body.append(tr);
      }
      s.lines.forEach((l, i) => {
        const [snr, dt, hz, text] = F.cells(l), tr = el('tr', l.kind === 1 ? 'cq' : '');
        const ans = el('td', 'ans');
        if (l.kind === 1 || l.kind === 2) { const b = el('button', '', 'Answer'); b.onclick = () => answer(l, s.slot); b.title = 'Answer ' + text; ans.append(b); }
        tr.append(el('td', 'utc', i ? '' : when), el('td', 'num', snr), el('td', 'num dt', dt), el('td', 'num', hz), el('td', 'msg', text), ans);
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
    run(() => mode ? F.modeName(mode) + ' on: decodes show here at the end of each slot.' : 'Decoding off.', () => F.setMode(session, mode));
  };
  $('ft8-clock').onclick = () => run(() => "Slot clock set from this device's clock, " + F.timeOfDay(F.dayMs(Date.now())) + ' UTC. FT8 needs it within about a second.', () => F.setClock(session));
  $('ft8-clear').onclick = () => { decodes.clear(); draw(); };
  $('ft8-station-set').onclick = async () => {
    if (!control()) { sayTx('Take control of the radio first.'); return; }
    try { const st = await F.setStation(session, $('ft8-call').value, $('ft8-grid').value); showStation(st); }
    catch (e) { $('ft8-station').textContent = e.message; }
  };
  function showStation(st) {
    $('ft8-call').value = st.call; $('ft8-grid').value = st.grid;
    $('ft8-station').textContent = st.call ? 'The radio has ' + st.call + ' in ' + st.grid + '.' : 'No station on the radio: nothing sends.';
  }
  $('ft8-cq').onclick = () => sendNow('Calling CQ from the next ' + (parity() ? 'odd' : 'even') + ' slot.', O.Ft8Send.CQ, '');
  $('ft8-once').onclick = () => sendNow('Sending once in the next ' + (parity() ? 'odd' : 'even') + ' slot.', O.Ft8Send.TEXT, $('ft8-text').value);
  $('ft8-stop').onclick = async () => {
    try { showTx(await F.stop(session, parity(), hz())); } catch (e) { sayTx(e.message); }
  };

  const views = window.pmrViews || {};
  window.pmrViews = Object.assign({}, views, {
    connected(s) {
      if (views.connected) views.connected(s);
      session = s; ft8 = null;
      $('ft8').hidden = !s.has(O.Cap.FT8);
      $('ft8-send').hidden = !s.has(O.Cap.FT8_TX); tx = null;
      sayTx('Not sending. Set the station, then each send is one tap.');
      $('ft8-station').textContent = 'Station not read yet: saving it reads it back.';
      $('ft8-state').textContent = '';
      say('Pick FT8 or FT4 to start decoding; that and the clock need control.');
      s.on('ft8state', showState).on('ft8list', f => { decodes.add(f); draw(); }).on('access', enable).on('ft8tx', showTx)
        .on('ft8station', f => showStation(F.parseStation(f.station)));
      enable();
      F.readStation(s).then(st => { if (st && session === s) showStation(st); });   // the page's fields stay when it fails
    },
    closed() { if (views.closed) views.closed(); session = null; enable(); say('Not connected. The list stays until you clear it.'); },
  });
})();
