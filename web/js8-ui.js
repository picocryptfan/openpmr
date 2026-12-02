/* The JS8 panel, receive only: the submode and the slot clock's offset (JS8_CTL), the messages to our callsign, the
 * joined messages (JS8_MSG), the activity, heartbeat and inbox tables (JS8_TABLE) and the frames each slot (JS8_LIST);
 * sending (JS8_SEND, JS8_TX) when the radio has cap bit 18: Stop is one click, sent at once, never waiting on anything.
 * Shown when the radio has the JS8 cap. Asking for a table needs no control and starts the pushes, so a listen-only
 * link sees the decodes too. Hooks into app.js's pmrViews beside ft8-ui.js. */
(function () {
  const O = window.Oproto, J = window.OprotoJs8, F = window.OprotoFt8;
  const $ = id => document.getElementById(id);
  const frames = new J.Frames(), msgs = new J.Messages(), tables = new J.Tables();
  let session = null, table = O.Js8Table.ACTIVITY, myCall = '';
  const control = () => session && session.connected && session.access === O.Access.CONTROL;
  const say = t => { $('js8-why').textContent = t; };
  const canSend = () => !!(session && session.connected && session.has(O.Cap.JS8_TX));
  const sayTx = t => { $('js8-tx').textContent = t; };
  function showTx(f) { sayTx(J.txLine(f)); $('js8-stop').classList.toggle('on', f.run !== 0); }
  const el = (tag, cls, text) => { const e = document.createElement(tag); if (cls) e.className = cls; if (text !== undefined) e.textContent = text; return e; };
  const row = cells => { const tr = el('tr'); for (const [cls, t] of cells) tr.append(el('td', cls, t)); return tr; };
  function body(id, rows, empty, cols) {
    const t = $(id); t.querySelectorAll('tbody').forEach(b => b.remove());
    const b = el('tbody');
    if (!rows.length) { const tr = el('tr'), td = el('td', 'msg', empty); td.colSpan = cols; tr.append(td); b.append(tr); }
    rows.forEach(r => b.append(r));
    t.append(b);
  }

  function enable() {
    const on = !!(session && session.connected && session.has(O.Cap.JS8));
    $('js8-mode').disabled = $('js8-offset').disabled = $('js8-set').disabled = !(on && control());
    $('js8-ask').disabled = !on;
    const tx = canSend();
    $('js8-sendbox').hidden = !tx;
    for (const id of ['js8-text', 'js8-hz', 'js8-send', 'js8-hb', 'js8-cq', 'js8-auto']) $(id).disabled = !(tx && control());
    $('js8-stop').disabled = !tx;   // no control needed: a refusal never blocks a stop
    draw();
  }
  function showCtl(f) {
    $('js8-mode').value = String(f.mode); $('js8-offset').value = String(f.offset_ms);
    $('js8-state').textContent = (f.mode ? 'Decoding JS8 ' + O.JS8_MODES[f.mode] + '.' : 'JS8 off.') + ' Slot clock offset: ' + f.offset_ms + ' ms.';
  }
  const msgRow = m => { const tr = row([['utc', m.time], ['num', J.cells({ snr: m.snr, dt_cs: 0, hz: m.hz, text: '' })[0]], ['num', String(m.hz)], ['msg', J.msgText(m)]]);
    if (m.flags & O.Js8Flag.CQ) tr.className = 'cq'; return tr; };
  function draw() {
    const mine = msgs.mine(myCall);
    $('js8-mine-head').textContent = myCall ? 'Messages to ' + myCall : 'Messages to you';
    body('js8-mine', mine.map(msgRow), myCall ? 'None yet.' : 'Your callsign shows once it is saved on the radio (FT8 STATION).', 4);
    body('js8-msgs', msgs.list.map(msgRow), 'No messages yet.', 4);
    const label = table === O.Js8Table.INBOX ? 'Message' : 'Grid';
    $('js8-rows-last').textContent = label;
    body('js8-rows', tables.rows(table).map(r => row([['msg', r.call], ['num', (r.snr > 0 ? '+' : '') + r.snr], ['num', String(r.hz)],
      ['num', J.age(r.age_s)], ['msg', r.text + (r.flags & O.JS8_ROW_LOST ? ' (a frame lost)' : '')]])), 'Nothing in this table yet.', 5);
    const fr = [];
    for (const s of frames.slots) {
      const when = s.time + ' ' + O.JS8_SUBS[s.sub];
      if (!s.lines.length) fr.push(row([['utc', when], ['num', ''], ['num dt', ''], ['num', ''], ['msg', s.done ? 'No frames' : '...']]));
      s.lines.forEach((l, i) => { const [snr, dt, hz, text] = J.cells(l); fr.push(row([['utc', i ? '' : when], ['num', snr], ['num dt', dt], ['num', hz], ['msg', text]])); });
    }
    body('js8-frames', fr, 'No frames yet.', 5);
  }
  function ask() { if (session && session.connected) J.askTable(session, table); }
  $('js8-set').onclick = async () => {
    if (!control()) { say('Take control of the radio first.'); return; }
    const mode = +$('js8-mode').value;
    try { showCtl(await J.setMode(session, mode, $('js8-offset').value)); say(mode ? 'JS8 ' + O.JS8_MODES[mode] + ' on: frames and messages show here as slots end.' : 'JS8 off.'); }
    catch (e) { say(e.message); }
  };
  async function start(action) {
    if (!control()) { sayTx('Take control of the radio first.'); return; }
    try { showTx(await J.send(session, action, $('js8-hz').value, $('js8-text').value)); } catch (e) { sayTx(e.message); }
  }
  $('js8-send').onclick = () => start(J.Js8Send.MSG);
  $('js8-hb').onclick = () => start(J.Js8Send.HB);
  $('js8-cq').onclick = () => start(J.Js8Send.CQ);
  $('js8-stop').onclick = () => { if (session && J.stop(session) >= 0) sayTx('Stop sent.'); };   // one click, waits on nothing
  $('js8-auto').onchange = async () => {
    const on = $('js8-auto').checked;
    try { showTx(await J.setAuto(session, on)); say(on ? 'Automatic replies on until the radio restarts.' : 'Automatic replies off.'); }
    catch (e) { $('js8-auto').checked = !on; sayTx(e.message); }
  };
  $('js8-table').onchange = () => { table = +$('js8-table').value; draw(); ask(); };
  $('js8-ask').onclick = ask;
  $('js8-clear').onclick = () => { frames.clear(); msgs.clear(); draw(); };

  const views = window.pmrViews || {};
  window.pmrViews = Object.assign({}, views, {
    connected(s) {
      if (views.connected) views.connected(s);
      session = s;
      $('js8').hidden = !s.has(O.Cap.JS8);
      $('js8-state').textContent = '';
      $('js8-auto').checked = false; sayTx('Not sending.');
      say('Pick a submode and Set to start decoding; that needs control. The lists fill as the radio decodes.');
      s.on('js8list', f => { frames.add(f); draw(); }).on('js8msg', f => { msgs.add(f); draw(); }).on('js8ctl', showCtl).on('js8tx', showTx)
        .on('js8table', f => { if (tables.add(f) && f.table === table) draw(); }).on('access', enable)
        .on('ft8station', f => { myCall = F.parseStation(f.station).call; draw(); });
      enable();
      if (s.has(O.Cap.JS8)) ask();   // listen-only too: it starts the decodes coming
      F.readStation(s).then(st => { if (st && session === s) { myCall = st.call; draw(); } });
    },
    closed() { if (views.closed) views.closed(); session = null; enable(); say('Not connected. The lists stay until you clear them.'); },
  });
})();
