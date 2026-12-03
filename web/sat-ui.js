/* The Satellites section: TLE sets pasted or from a file, sent with SAT_SET; the radio's list (SAT_LIST); a
 * satellite with its downlink and uplink tracked or stopped (SAT_CTL); SAT_STATE live. Sending, clearing and
 * tracking need control; a stop doesn't. */
(function () {
  const O = window.Oproto, S = window.OprotoSat;
  const $ = id => document.getElementById(id);
  let session = null, list = [];
  const say = t => { $('sat-note').textContent = t; };
  const ctl = () => session && session.access === O.Access.CONTROL;

  function drawList() {
    $('sat-list').textContent = ''; $('sat-pick').textContent = '';
    for (const s of list.filter(x => x.present)) {
      const li = document.createElement('li'), op = document.createElement('option');
      li.textContent = s.slot + ': ' + s.name + ' (' + s.cat + ', epoch ' + new Date(s.epoch_s * 1000).toISOString().slice(0, 10) + ')';
      op.value = s.slot; op.textContent = s.name;
      $('sat-list').appendChild(li); $('sat-pick').appendChild(op);
    }
  }
  function drawState(m) {
    const s = S.summary(m);
    $('sat-state').textContent = s.state + (s.tracking ? ' (time ' + s.time + ', position ' + s.pos + ')' : '');
    $('sat-azel').textContent = s.tracking ? s.az + ' / ' + s.el + ' deg, ' + s.rate + ' km/s' : '-';
    $('sat-corr').textContent = s.tracking ? s.rx + ' Hz / ' + s.tx + ' Hz' : '-';
    $('sat-pass').textContent = s.tracking ? s.pass : '-';
  }
  async function refresh() { list = S.listParse((await session.request(O.T.SAT_LIST, { raw: new Uint8Array(0) }, [O.T.SAT_LIST])).raw) || []; drawList(); }
  async function sendAll(text) {
    if (!ctl()) { say('Ask for control first: the sets change the radio.'); return; }
    const sets = S.split(text);
    if (!sets.length) { say('No TLE sets found: each needs line 1 and line 2, a name line before them if you like.'); return; }
    let sent = 0;
    for (const [i, t] of sets.slice(0, S.SLOTS).entries()) {
      try {
        const r = await session.request(O.T.SAT_SET, { raw: S.setPayload(i, t.name, t.l1, t.l2) }, [O.T.SAT_LIST]);
        list = S.listParse(r.raw) || list; sent++;
      } catch (e) { say(t.name + ': ' + (e.detail !== undefined ? S.reason(e.detail) : e.message)); }
    }
    drawList();
    if (sent === sets.length) say(sent + ' sets sent.' + (sets.length > S.SLOTS ? ' The radio holds 16.' : ''));
  }
  function position() {
    return new Promise(ok => {
      if (!$('sat-here').checked || !navigator.geolocation) return ok(null);
      navigator.geolocation.getCurrentPosition(p => ok(p.coords), () => ok(null), { timeout: 10000 });
    });
  }
  async function track(on) {
    if (on && !ctl()) { say('Ask for control first: tracking retunes the radio.'); return; }
    const f = { action: on ? 1 : 0, slot: Number($('sat-pick').value) || 0, down_hz: Math.round(Number($('sat-down').value) * 1e6) || 0,
      up_hz: Math.round(Number($('sat-up').value) * 1e6) || 0, pos: 0, lat_e7: 0, lon_e7: 0, alt_dm: 0 };
    if (on && !f.down_hz) { say('A downlink frequency first.'); return; }
    const c = on ? await position() : null;
    if (c) Object.assign(f, { pos: 1, lat_e7: Math.round(c.latitude * 1e7), lon_e7: Math.round(c.longitude * 1e7), alt_dm: Math.round((c.altitude || 0) * 10) });
    try { drawState(await session.request(O.T.SAT_CTL, f, [O.T.SAT_STATE])); say(''); } catch (e) { say(e.message); }
  }
  $('sat-send').addEventListener('click', () => sendAll($('sat-tle').value));
  $('sat-file').addEventListener('change', async e => { const f = e.target.files[0]; if (f) { $('sat-tle').value = await f.text(); } });
  $('sat-list-btn').addEventListener('click', () => refresh().catch(e => say(e.message)));
  $('sat-clear').addEventListener('click', async () => {
    if (!ctl()) { say('Ask for control first.'); return; }
    try { list = S.listParse((await session.request(O.T.SAT_CLEAR, { slot: S.ALL }, [O.T.SAT_LIST])).raw) || []; drawList(); } catch (e) { say(e.message); }
  });
  $('sat-start').addEventListener('click', () => track(true));
  $('sat-stop').addEventListener('click', () => track(false));

  const views = window.pmrViews || {};
  window.pmrViews = Object.assign({}, views, {
    connected(s) {
      if (views.connected) views.connected(s);
      session = s; list = []; $('sats').hidden = false; drawList();
      if (!s.has(O.Cap.SAT)) { $('sat-ctl').disabled = true; say("This radio doesn't track satellites (satellite cap bit 25)."); return; }
      $('sat-ctl').disabled = false; say('');
      s.on('sat', drawState);
      if (s.sat) drawState(s.sat);
      refresh().catch(e => say(e.message));
    },
    closed() { if (views.closed) views.closed(); session = null; $('sats').hidden = true; },
  });
})();
