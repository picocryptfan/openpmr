/* The Satellites section: TLE sets pasted, from a file, or fetched from CelesTrak's amateur group and ticked, sent with SAT_SET; the radio's list (SAT_LIST); a
 * satellite with its downlink and uplink tracked or stopped (SAT_CTL); SAT_STATE live. Sending, clearing and
 * tracking need control; a stop doesn't. */
(function () {
  const O = window.Oproto, S = window.OprotoSat;
  const $ = id => document.getElementById(id);
  let session = null, list = [], fetched = [], shown = null;
  const FETCH_KEY = 'sat-fetched-ms';
  // the radio's sets' epochs (SAT_LIST, read from line 1 there); none listed, the sets in the box
  const epochs = () => { const r = list.filter(x => x.present).map(x => x.epoch_s * 1000);
    return r.length ? r : S.split($('sat-tle').value).map(t => S.epochMs(t.l1)); };
  const drawAge = () => { $('sat-age').textContent = S.age(epochs(), Date.now()).text; };
  const say = t => { $('sat-note').textContent = t; };
  const ctl = () => session && session.access === O.Access.CONTROL;

  function drawList() {
    drawAge();
    $('sat-list').textContent = ''; $('sat-pick').textContent = '';
    for (const s of list.filter(x => x.present)) {
      const li = document.createElement('li'), op = document.createElement('option');
      li.textContent = s.slot + ': ' + s.name + ' (' + s.cat + ', epoch ' + new Date(s.epoch_s * 1000).toISOString().slice(0, 10) + ')';
      op.value = s.slot; op.textContent = s.name;
      $('sat-list').appendChild(li); $('sat-pick').appendChild(op);
    }
  }
  function drawState(m) {
    const s = S.summary(m); shown = m;
    $('sat-state').textContent = s.state + (s.tracking ? ' (time ' + s.time + ', position ' + s.pos + ')' : '');
    $('sat-azel').textContent = s.tracking ? s.az + ' / ' + s.el + ' deg, ' + (window.PmrLists ? window.PmrLists.kms(m.rate_mms / 1e6) : s.rate + ' km/s') : '-';
    $('sat-corr').textContent = s.tracking ? s.rx + ' Hz / ' + s.tx + ' Hz' : '-';
    $('sat-pass').textContent = s.tracking ? s.pass : '-';
  }
  if (window.PmrLists) window.PmrLists.onUnits(() => { if (shown) drawState(shown); });
  async function refresh() { list = S.listParse((await session.request(O.T.SAT_LIST, { raw: new Uint8Array(0) }, [O.T.SAT_LIST])).raw) || []; drawList(); }
  function drawFetched() {
    $('sat-fetched').textContent = '';
    fetched.forEach((t, i) => {
      const li = document.createElement('li'), lab = document.createElement('label'), cb = document.createElement('input');
      cb.type = 'checkbox'; cb.dataset.i = i; cb.disabled = t.deep;
      lab.append(cb, ' ' + t.name + ' (' + t.cat + ', ' + Math.round(t.period_min) + ' min' + (t.deep ? ', deep space: not tracked yet' : '') + ')');
      li.appendChild(lab); $('sat-fetched').appendChild(li);
    });
    $('sat-send-ticked').hidden = !fetched.length;
  }
  // the one outside request: no cookies, no referrer, nothing about the operator
  async function fetchGroup() {
    say('Fetching the amateur group from CelesTrak...');
    try {
      const r = await fetch(S.FETCH_URL, { credentials: 'omit', referrerPolicy: 'no-referrer', cache: 'no-store', mode: 'cors' });
      if (!r.ok) throw new Error('CelesTrak answered ' + r.status);
      const sets = S.group(await r.text());
      if (!sets.length) throw new Error('no TLE sets in the answer');
      fetched = sets;
      try { localStorage.setItem(FETCH_KEY, String(Date.now())); } catch (e) { /* storage off */ }
      drawFetched(); drawAge();
      say(sets.length + ' sets fetched: tick the ones to send (the radio holds 16).');
    } catch (e) { say('Fetch failed (' + e.message + '): paste the sets or open a file instead.'); }
  }
  function sendAll(text) {
    const sets = S.split(text);
    if (!sets.length) { say('No TLE sets found: each needs line 1 and line 2, a name line before them if you like.'); return; }
    return sendSets(sets);
  }
  async function sendSets(sets) {
    if (!ctl()) { say('Ask for control first: the sets change the radio.'); return; }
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
  let asked = null;   // the last Track: it waits up to 10 s for the position, and a Stop or a later Track pressed meanwhile replaces it
  async function stop() {
    if (!session) return;
    asked = null;
    try { drawState(await S.stop(session)); say(''); } catch (e) { say(e.message); }
  }
  async function track() {
    if (!ctl()) { say('Ask for control first: tracking retunes the radio.'); return; }
    const f = { slot: Number($('sat-pick').value) || 0, down_hz: Math.round(Number($('sat-down').value) * 1e6) || 0,
      up_hz: Math.round(Number($('sat-up').value) * 1e6) || 0, pos: 0, lat_e7: 0, lon_e7: 0, alt_dm: 0 };
    if (!f.down_hz) { say('A downlink frequency first.'); return; }
    const tag = asked = {}, s = session, c = await position();
    if (tag !== asked || s !== session) return;
    if (c) Object.assign(f, { pos: 1, lat_e7: Math.round(c.latitude * 1e7), lon_e7: Math.round(c.longitude * 1e7), alt_dm: Math.round((c.altitude || 0) * 10) });
    try { drawState(await S.track(session, f, tag)); say(''); } catch (e) { if (!tag.cancelled) say(e.message); }
  }
  $('sat-send').addEventListener('click', () => sendAll($('sat-tle').value));
  $('sat-fetch').addEventListener('click', fetchGroup);
  $('sat-send-ticked').addEventListener('click', () => {
    const sets = [...$('sat-fetched').querySelectorAll('input:checked')].map(cb => fetched[Number(cb.dataset.i)]);
    if (!sets.length) { say('Tick a set first.'); return; }
    sendSets(sets);
  });
  $('sat-file').addEventListener('change', async e => { const f = e.target.files[0]; if (f) { $('sat-tle').value = await f.text(); drawAge(); } });
  $('sat-list-btn').addEventListener('click', () => refresh().catch(e => say(e.message)));
  $('sat-clear').addEventListener('click', async () => {
    if (!ctl()) { say('Ask for control first.'); return; }
    try { list = S.listParse((await session.request(O.T.SAT_CLEAR, { slot: S.ALL }, [O.T.SAT_LIST])).raw) || []; drawList(); } catch (e) { say(e.message); }
  });
  $('sat-start').addEventListener('click', track);
  $('sat-stop').addEventListener('click', stop);

  const views = window.pmrViews || {};
  window.pmrViews = Object.assign({}, views, {
    connected(s) {
      if (views.connected) views.connected(s);
      session = s; list = []; $('sats').hidden = false; drawList(); drawAge();
      if (!s.has(O.Cap.SAT)) { $('sat-ctl').disabled = true; say("This radio doesn't track satellites (satellite cap bit 25)."); return; }
      $('sat-ctl').disabled = false; say('');
      s.on('sat', drawState);
      if (s.sat) drawState(s.sat);
      refresh().catch(e => say(e.message));
    },
    closed() { if (views.closed) views.closed(); session = null; $('sats').hidden = true; },
  });
})();
