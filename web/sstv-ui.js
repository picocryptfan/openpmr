/* The SSTV panel: the picture building as SSTV_ROW comes (decoder 6 on the radio), finished pictures kept in the
 * browser (pmr171-sstv) with a PNG each; a picture from this phone or laptop, fitted to the mode with black bars,
 * sent as SSTV_PUT rows in step with SSTV_TX's want (sstv.js Sender). Arm needs control; the radio sends it only while
 * the operator holds TX in USB or LSB. Stop is one click and needs no control. Without cap bit 26 the
 * section says the radio doesn't do SSTV. Hooks into app.js's pmrViews beside js8-ui.js. */
(function () {
  const O = window.Oproto, V = window.PmrSstv, T = O.T;
  const $ = id => document.getElementById(id);
  let session = null, rx = new V.Receiver(), sender = null, store = null, drawing = false;
  const control = () => session && session.connected && session.access === O.Access.CONTROL;
  const has = () => !!(session && session.connected && session.has(O.Cap.SSTV));
  const sayTx = t => { $('sstv-tx-state').textContent = t; };
  const ERR = { [O.Err.TX_REFUSED]: 'The radio refused: SSTV needs decoder 6 (SSTV) on, USB or LSB, TX allowed and Crypt off. A radio on test.15 or before also needs "TX audio from" on USB audio.',
    [O.Err.RX_ONLY]: 'This radio\'s firmware is receive only: it doesn\'t send SSTV.', [O.Err.BUSY]: 'The radio is sending a picture now.' };
  const why = e => (e && ERR[e.code]) || (e && e.message) || String(e);

  function paint(canvas, p) {
    canvas.width = p.width; canvas.height = p.rows;
    canvas.getContext('2d').putImageData(new ImageData(new Uint8ClampedArray(p.rgba), p.width, p.rows), 0, 0);
  }
  function png(p, name) {
    const c = document.createElement('canvas');
    paint(c, p);
    c.toBlob(b => { const a = document.createElement('a'); a.href = URL.createObjectURL(b); a.download = name; a.click(); setTimeout(() => URL.revokeObjectURL(a.href), 1000); }, 'image/png');
  }
  const fname = p => 'sstv-' + new Date(p.time).toISOString().replace(/[:.]/g, '-').slice(0, 19) + '-' + p.name.replace(/\s/g, '') + '.png';

  async function listSaved() {
    const ul = $('sstv-saved'); ul.textContent = '';
    const all = store ? await store.all() : [];
    if (!all.length) { const li = document.createElement('li'); li.textContent = 'None yet.'; ul.append(li); return; }
    for (const r of all.reverse()) {
      const li = document.createElement('li');
      const c = document.createElement('canvas'), cap = document.createElement('span');   // the gallery: a picture each
      paint(c, r); c.setAttribute('aria-label', r.name + ' picture');
      cap.textContent = new Date(r.time).toLocaleString() + ', ' + r.name + ', ' + r.rowsIn + ' of ' + r.rows + ' rows ';
      const s = document.createElement('button'); s.textContent = 'PNG'; s.className = 'saves'; s.onclick = () => png(r, fname(r));
      const d = document.createElement('button'); d.textContent = 'Delete'; d.onclick = async () => { await store.remove(r.id); listSaved(); };
      li.append(c, cap, s, ' ', d); ul.append(li);
    }
  }
  async function keep(p) { if (p && p.rowsIn() && store) { await store.add(p.record()); listSaved(); } }

  function onRow(m) {
    const done = rx.take(m);
    if (done) keep(done);
    if (!drawing) {   // one draw a frame, however fast the rows come
      drawing = true;
      requestAnimationFrame(() => {
        drawing = false;
        const p = rx.cur; if (!p) return;
        paint($('sstv-rx'), p);
        $('sstv-rx-state').textContent = p.name + ', ' + p.rowsIn() + ' of ' + p.rows + ' rows.';
        $('sstv-save').disabled = false;
      });
    }
  }

  function onTx(s) {
    const st = V.TX_STATES[s.state] || 'unknown';
    sayTx('SSTV send ' + st + (s.state ? ': ' + V.MODES[s.mode].name + ', row ' + s.row + ', ' + s.late + ' late.' : '.')
      + (s.state === 1 ? ' Key the radio (PTT) in USB or LSB to start.' : '') + (s.state === 3 ? ' Unkey the radio.' : ''));
    window.pmrTxStop.report('sstv', s.state === 1 || s.state === 2);
    if (!sender || !session) return;
    for (const m of sender.onTx(s)) session.send(T.SSTV_PUT, m);   // no answer: the next SSTV_TX's want says what came
  }

  // the picked file, fitted to the mode's size with black bars, in the preview and ready to send
  let picked = null;
  async function fitPicked() {
    const f = $('sstv-file').files[0], mode = +$('sstv-mode').value, m = V.MODES[mode], c = $('sstv-tx');
    if (!f) { picked = null; enable(); return; }
    const img = await createImageBitmap(f), r = V.fit(img.width, img.height, m.width, m.rows);
    c.width = m.width; c.height = m.rows;
    const g = c.getContext('2d');
    g.fillStyle = '#000'; g.fillRect(0, 0, m.width, m.rows);
    g.drawImage(img, r.x, r.y, r.w, r.h);
    picked = { mode, rgba: g.getImageData(0, 0, m.width, m.rows).data };
    enable();
  }

  function enable() {
    const on = has();
    $('sstv-none').hidden = on || !(session && session.connected);
    $('sstv-arm').disabled = !(on && control() && picked);
    $('sstv-mode').disabled = $('sstv-file').disabled = !on;
  }

  $('sstv-mode').onchange = $('sstv-file').onchange = () => { fitPicked().catch(e => sayTx('That picture doesn\'t open: ' + why(e))); };
  $('sstv-arm').onclick = async () => {
    if (!control()) { sayTx('Take control of the radio first.'); return; }
    if (!picked) return;
    const mine = sender = new V.Sender(picked.mode, picked.rgba);
    const s = session, stops = s.stops;
    try {
      const f = await s.request(T.SSTV_SEND, { action: 1, mode: picked.mode }, [T.SSTV_TX]);
      if (s.stops === stops) onTx(f);   // else a Stop since: this answer is older than it, and SSTV_TX has shown both
    }
    catch (e) { if (sender === mine) sender = null; sayTx(why(e)); }   // not the picture armed after it
  };
  window.pmrTxStop.source('sstv', () => { if (!session || session.send(T.SSTV_SEND, { action: 0, mode: 0 }) < 0) return false; sayTx('Stop sent.'); return true; });   // the one stop
  $('sstv-save').onclick = () => { const p = rx.cur; if (p) png(p.record(), fname(p)); };

  V.openStore(window.indexedDB).then(s => { store = s; listSaved(); });

  const views = window.pmrViews || {};
  window.pmrViews = Object.assign({}, views, {
    connected(s) {
      if (views.connected) views.connected(s);
      session = s; sender = null;
      $('sstv').hidden = false;
      sayTx('Not sending.');
      s.on('sstvrow', onRow).on('sstvtx', onTx).on('access', enable);
      enable();
    },
    closed() { if (views.closed) views.closed(); session = null; sender = null; window.pmrTxStop.report('sstv', false); keep(rx.finish()); enable(); sayTx('Not connected.'); },
  });
})();
