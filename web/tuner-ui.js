/* The tuner section: the T live (off, on, tuning, matched, failed), the band, the last SWR and readings, the last
 * tune's end and the accept limit, from TUNER_STATE (0xA8) and the tuner's menu items; on/off by SET_VALUE, which
 * needs control. A tune starts only on the radio: the link has no tune request, so the app has no TUNE button. */
(function () {
  const O = window.Oproto, U = window.OprotoTuner;
  const $ = id => document.getElementById(id);
  let session = null, items = {}, track = new U.Tracker();
  const say = t => { $('tun-note').textContent = t; };

  function draw() {
    const s = track.summary();
    const t = $('tun-t');
    t.textContent = s.text; t.dataset.t = s.t;
    $('tun-on').checked = track.on === true;
    $('tun-on').disabled = !session || !items.on || s.t === 'tuning';
    $('tun-state').textContent = s.state; $('tun-band').textContent = s.band; $('tun-swr').textContent = s.swr;
    $('tun-reads').textContent = s.readings ? String(s.readings) : '-'; $('tun-end').textContent = s.end;
  }
  $('tun-on').addEventListener('change', async e => {
    const want = e.target.checked;
    if (!session || session.access !== O.Access.CONTROL) { say('Ask for control first: this switches the radio\'s tuner.'); draw(); return; }
    try { const r = await U.setOn(session, items, want); track.setOn(r && r.value !== undefined ? r.value : want); say(''); }
    catch (err) { say('The radio kept the tuner ' + (track.on ? 'on' : 'off') + ': ' + err.message); }
    draw();
  });

  const views = window.pmrViews || {};
  window.pmrViews = Object.assign({}, views, {
    async connected(s) {
      if (views.connected) views.connected(s);
      session = s; items = {}; track = new U.Tracker(); $('tuner').hidden = false; $('tun-accept').textContent = '-'; draw();
      if (!s.has(O.Cap.TUNER)) { say("This radio doesn't send its tuner state (TUNER_STATE), so the tuner section has nothing to show."); return; }
      s.on('tuner', f => { track.state(f); draw(); });
      s.on('setting', f => {
        if (items.on && f.item === items.on.item) { track.setOn(f.value); draw(); }
        if (items.accept && f.item === items.accept.item) $('tun-accept').textContent = f.text;
      });
      if (s.tuner) { track.state(s.tuner); draw(); }
      say('Reading the tuner\'s menu items...');
      try {
        const got = { items: await O.menuRead(s) };
        items = U.find(got.items);
        if (items.on) track.setOn((await s.request(O.T.SET_GET, { item: items.on.item }, [O.T.SETTING])).value);
        if (items.accept) $('tun-accept').textContent = (await s.request(O.T.SET_GET, { item: items.accept.item }, [O.T.SETTING])).text;
        const missing = Object.keys(U.LABELS).filter(k => !items[k]).map(k => U.LABELS[k]);
        say(missing.length ? 'Not in this radio\'s menu: ' + missing.join(', ') + '.' : '');
      } catch (e) { say(e.message); }
      draw();
    },
    closed() { if (views.closed) views.closed(); session = null; items = {}; track = new U.Tracker(); $('tuner').hidden = true; draw(); },
  });
})();
