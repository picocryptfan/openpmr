/* The NavTex, DSC and Hell view: the decoder the radio runs (decoders.js: its Mode row, or an older radio's DECODER) and the DECODE
 * records, newest at the top: NavTex messages with their header and characters lost, DSC calls by field, Hell as a
 * line of its columns. Shown when the radio has the settings cap and one of the two. Receive only. */
(function () {
  const O = window.Oproto, D = window.OprotoDecoders;
  const $ = id => document.getElementById(id);
  const recs = new D.Records(), stations = new D.Stations(), kbd = new D.TextLog(), GRID_KEY = 'aprs-grid';
  // RTTY and PSK text from the radio's decoders, beside the CW panel's decoded CW, newest at the foot
  function drawKbd() {
    for (const [src, id] of [[2, 'kbd-rtty'], [3, 'kbd-psk']]) { const e = $(id); e.textContent = kbd.text[src]; e.scrollTop = e.scrollHeight; }
  }
  $('kbd-clear').onclick = () => { kbd.clear(); drawKbd(); };
  // the RTTY and PSK send box: off with the reason unless connected, in control and the radio in RTTY or PSK
  const tx = new D.TextSend();
  let kbdLive = false;   // nav-stop: sent with Send, not only queued
  const kbdSay = t => { $('kbd-why').textContent = t; };
  function kbdShow() {
    const s = session, why = tx.why({ connected: !!(s && s.connected), textSend: !!(s && s.has(O.Cap.TEXT_SEND) && s.has(O.Cap.TEXT_STATE)), control: control() });
    for (const id of ['kbd-text', 'kbd-send', 'kbd-queue']) $(id).disabled = !!why;
    if (!(tx.pending.length > 0 || tx.queued > 0)) kbdLive = false;
    window.pmrTxStop.report('text', kbdLive && !!tx.mode);
    $('kbd-text').placeholder = why || 'Type, then Send (' + D.TEXT_SOURCE[tx.mode] + ')';
    $('kbd-out').textContent = tx.out.slice(-200);
    $('kbd-pending').textContent = tx.pending;
    $('kbd-queued').textContent = tx.queued ? tx.queued + ' characters' : 'empty';
    if (why) kbdSay(why);
  }
  function kbdAsk() { if (session && session.connected && session.has(O.Cap.TEXT_STATE)) for (const t of [2, 3]) session.send(O.T.TEXT_STATE_GET, { target: t }); }
  async function kbdSend(now) {
    const target = tx.mode, text = $('kbd-text').value;
    if (!target || tx.why({ connected: true, textSend: true, control: control() })) { kbdShow(); return; }
    if (!text && !now) return;
    const s = session, stops = s.stops;
    try {
      const a = await s.request(O.T.TEXT_SEND, { target, flags: now ? O.TS.NOW : 0, text }, [O.T.TEXT_STATE]);
      if (s.stops !== stops) return;   // a Stop since: this answer is older than it, which cleared the text
      if (text) { tx.add(target, text); $('kbd-text').value = ''; }
      tx.state(a);
      if (now) kbdLive = true;
      kbdSay(now ? 'Sending in ' + D.TEXT_SOURCE[target] + '.' : 'Queued: press Send to start.');
    } catch (e) { kbdSay(e && e.takenBack ? e.message : D.textSendError(e && e.code, target)); }
    kbdShow();
  }
  $('kbd-form').addEventListener('submit', e => { e.preventDefault(); kbdSend(true); });
  $('kbd-queue').onclick = () => kbdSend(false);
  window.pmrTxStop.source('text', () => {   // the one stop: any link may send it, control or not
    if (!session || session.send(O.T.TEXT_SEND, { target: tx.mode || 3, flags: O.TS.CLEAR, text: '' }) < 0) return false;
    tx.clear(); kbdLive = false; kbdShow(); kbdSay('Cleared, and the radio stopped sending.');
    return true;
  });
  // Hell's send box: off with the reason unless connected, in control and the radio's decoder on Hell in USB or LSB
  const hx = new D.HellSend();
  const hellSay = t => { $('hell-why').textContent = t; };
  const hellHere = () => !!(session && session.connected && session.has2 && session.has2(O.Cap2.HELL));
  const hellWhy = () => hx.why({ connected: !!(session && session.connected), textSend: hellHere(), control: control() });
  function hellAir() {
    const n = D.hellText($('hell-text').value).length;
    $('hell-air').textContent = hx.busy() || (n ? 'About ' + Math.round(D.hellTime(n)) + ' s on air for ' + n + (n === 1 ? ' character.' : ' characters.') + ' The TX timer ends a longer send.' : '');
  }
  function hellShow() {
    const why = hellWhy();
    $('hell-text').disabled = $('hell-send').disabled = !!why;
    window.pmrTxStop.report('hell', !!hx.mode && (hx.pending.length > 0 || hx.queued > 0));
    $('hell-text').placeholder = why || 'Type, then Send';
    $('hell-out').textContent = hx.out.slice(-200);
    $('hell-pending').textContent = hx.pending;
    hellAir();
    if (why) hellSay(why);
  }
  function hellAsk() { if (hellHere() && session.has(O.Cap.TEXT_STATE)) session.send(O.T.TEXT_STATE_GET, { target: D.HELL_TARGET }); }
  async function hellSend() {
    const text = D.hellText($('hell-text').value);
    if (hellWhy()) { hellShow(); return; }
    if (hx.busy()) { hellSay(hx.busy()); return; }
    if (!text) return;
    const s = session, stops = s.stops;
    try {
      const a = await s.request(O.T.TEXT_SEND, { target: D.HELL_TARGET, flags: O.TS.NOW, text }, [O.T.TEXT_STATE]);
      if (s.stops !== stops) return;   // a Stop since: this answer is older than it, which cleared the text
      hx.add(D.HELL_TARGET, text); $('hell-text').value = '';
      hx.state(a);
      hellSay('Sending in Hell.');
    } catch (e) { hellSay(e && e.takenBack ? e.message : D.hellError(e && e.code)); }
    hellShow();
  }
  $('hell-form').addEventListener('submit', e => { e.preventDefault(); hellSend(); });
  $('hell-text').addEventListener('input', hellAir);
  window.pmrTxStop.source('hell', () => {   // the one stop: any link may send it, control or not
    if (!hellHere() || session.send(O.T.TEXT_SEND, { target: D.HELL_TARGET, flags: O.TS.CLEAR, text: '' }) < 0) return false;
    hx.clear(); hellShow(); hellSay('Stopped: the radio ends the send; the rest is not sent.');
    return true;
  });
  let session = null, value = null, lastMode = -1;
  const control = () => session && session.connected && session.access === O.Access.CONTROL;
  const say = t => { $('dec-why').textContent = t; };
  const el = (tag, cls, text) => { const e = document.createElement(tag); if (cls) e.className = cls; if (text !== undefined) e.textContent = text; return e; };

  function enable() { $('dec-mode').disabled = !(session && session.connected && value && control()); }
  function showValue(s) {
    value = s;
    const by = !!(session && session.decoderByMode), opt = n => ($('dec-mode').options || [])[n];
    if (opt(3)) { opt(0).disabled = by; opt(2).textContent = by ? 'DSC' : 'DSC HF'; opt(3).hidden = opt(3).disabled = by; }   // the mode picks it: no off, one DSC
    $('dec-mode').value = String(s.value); enable(); hellAsk();
  }

  function hell(rec) {
    const c = document.createElement('canvas'), n = rec.cols.length, rows = O.DEC_HELL_ROWS;
    c.width = Math.max(1, n); c.height = rows;
    const g = c.getContext('2d'), img = g.createImageData(c.width, rows);
    rec.cols.forEach((col, x) => col.forEach((v, r) => {
      const i = ((rows - 1 - r) * c.width + x) * 4, k = 255 - v; // bottom first; dark is signal
      img.data[i] = img.data[i + 1] = img.data[i + 2] = k; img.data[i + 3] = 255;
    }));
    g.putImageData(img, 0, 0);
    c.style.width = (n * 3) + 'px';
    const box = el('div', 'dec-hell'); box.append(c);
    return box;
  }
  function draw() {
    const list = $('dec-list');
    list.replaceChildren();
    for (const r of recs.list.slice().reverse()) {   // oldest first: the newest at the foot (the Text dashboard)
      const d = el('div', 'dec-rec');
      d.setAttribute('data-type', r.type);
      if (r.type === 'navtex') {
        const state = r.done ? (r.complete ? 'complete' : 'ended early') + ', ' + r.chars + ' characters, ' + r.lost + ' lost' : 'receiving';
        d.append(el('h3', '', 'NavTex ' + (r.header || '(no header)') + ' · ' + state), el('pre', '', r.text));
      } else if (r.type === 'dsc') {
        const dl = el('dl');
        for (const [k, v] of D.dscFields(r)) dl.append(el('dt', '', k), el('dd', '', v));
        d.append(el('h3', '', 'DSC call'), el('pre', '', r.line), dl);
      } else if (r.type === 'dsctext') d.append(el('pre', '', 'DSC: ' + r.text));
      else if (r.type === 'packet') {
        const t = new Date(r.time).toLocaleTimeString(), where = r.lat === undefined ? '' : ' · ' + r.lat.toFixed(4) + ', ' + r.lon.toFixed(4);
        d.append(el('h3', '', t + ' · ' + r.from + ' to ' + r.to + (r.path ? ' via ' + r.path : '') + where), el('pre', '', r.info));
        if (r.micE) d.append(el('p', '', micELine(r.micE)));
      } else d.append(el('h3', '', 'Hell'), hell(r));
      list.append(d);
    }
    if (!recs.list.length) list.append(el('p', '', 'Nothing decoded yet.'));
    list.scrollTop = list.scrollHeight;
  }
  // Mic-E's extras in words: message, speed and course, altitude, the radio
  function micELine(m) {
    const knots = m.speed ? m.speed + ' kn (' + Math.round(m.speed * 1.852) + ' km/h)' + (m.course ? ' at ' + m.course + '°' : '') : 'stopped';
    return 'Mic-E ' + m.msg + ' · ' + knots + (m.alt !== undefined ? ' · ' + window.PmrLists.high(m.alt) : '') + (m.radio ? ' · ' + m.radio : '') +
      (m.current ? '' : ' · old fix') + (m.ambiguity ? ' · position to ' + m.ambiguity + ' digits less' : '');
  }
  const gridNow = () => { const g = $('dec-grid').value.trim(); return D.gridLatLon(g) ? g : ''; };
  function drawStations() {
    const box = $('dec-stations'), rows = stations.list(gridNow());
    box.replaceChildren();
    if (!rows.length) { box.append(el('p', '', 'No stations heard yet.')); return; }
    const tb = el('table'), head = el('tr');
    for (const h of ['Station', 'Last heard', 'Frames', 'Position', 'Distance', 'Comment', 'Path']) head.append(el('th', '', h));
    tb.append(head);
    for (const s of rows) {
      const tr = el('tr'), pos = s.lat === undefined ? '' : s.lat.toFixed(4) + ', ' + s.lon.toFixed(4);
      const far = s.km === undefined ? '' : window.PmrLists.far(s.km) + ' at ' + Math.round(s.deg) + '°';
      for (const v of [s.call, new Date(s.last).toLocaleTimeString(), String(s.count), pos, far, s.comment || '', s.path || '']) tr.append(el('td', '', v));
      tb.append(tr);
    }
    box.append(tb);
  }
  try { $('dec-grid').value = localStorage.getItem(GRID_KEY) || ''; } catch (e) { /* storage off */ }
  $('dec-grid').oninput = () => {
    const g = $('dec-grid').value.trim().toUpperCase();
    if (!g || D.gridLatLon(g)) { try { localStorage.setItem(GRID_KEY, g); } catch (e) { /* storage off */ } }
    drawStations();
  };
  $('dec-st-clear').onclick = () => { stations.clear(); drawStations(); };
  $('dec-mode').onchange = async () => {
    if (!control()) { say('Take control of the radio first.'); if (value) $('dec-mode').value = String(value.value); return; }
    try { showValue(await D.setDecoder(session, +$('dec-mode').value)); say(value.value ? value.text + ' on: records show here as they come.' : 'Decoder off.'); }
    catch (e) { if (value) $('dec-mode').value = String(value.value); say(e.message); }
  };
  $('dec-clear').onclick = () => { recs.clear(); draw(); };

  const views = window.pmrViews || {};
  window.pmrViews = Object.assign({}, views, {
    async connected(s) {
      if (views.connected) views.connected(s);
      session = s; value = null; lastMode = -1;
      tx.reset(); kbdAsk(); kbdShow(); hx.reset(); hellAsk(); hellShow();
      $('dec').hidden = true;
      s.on('text', f => { if (kbd.add(f) > 1) drawKbd(); }).on('decode', f => { recs.add(f); draw(); }).on('packet', f => { stations.add(recs.addPacket(f)); draw(); drawStations(); }).on('access', () => { enable(); kbdShow(); hellShow(); })
        .on('textstate', f => { if (tx.state(f)) kbdShow(); if (tx.lost) { kbdSay('Not sent: the radio dropped "' + tx.lost + '".'); tx.lost = ''; } })
        .on('textstate', f => { if (hx.state(f)) hellShow(); if (hx.lost) { hellSay('Not sent: the radio dropped "' + hx.lost + '".'); hx.lost = ''; } })
        .on('state', st => { if (st.mode !== lastMode) { lastMode = st.mode; kbdAsk(); hellAsk(); } })
        .on('setting', f => { if (f.item === s.decoderItem) showValue(D.decoderOf(s, f)); });
      if (window.OprotoFt8) window.OprotoFt8.readStation(s).then(st => {   // the radio's grid; the page's field when that fails
        if (st && st.grid && session === s) { $('dec-grid').value = st.grid; drawStations(); }
      });
      if (!s.has(O.Cap.SETTINGS)) return;
      try { showValue(await D.getDecoder(s)); $('dec').hidden = false; draw(); drawStations(); say(s.decoderByMode ? 'The mode picks the decoder: another mode turns it off. The list needs no control.' : 'The decoder needs control to change; the list needs none.'); }
      catch (e) { /* neither on this radio */ }
    },
    closed() { if (views.closed) views.closed(); session = null; enable(); tx.reset(); kbdShow(); hx.reset(); hellShow(); say('Not connected. The list stays until you clear it.'); },
  });
})();
