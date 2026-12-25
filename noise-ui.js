/* The DSP section: NR, NB, auto notch, manual notch and TONE on or off, the NR type, the notch and its width, the LMS
 * gain and the NB time, from NOISE_STATE (0xA9) and the DSP menu items; changes by SET_VALUE, which need control. */
(function () {
  const O = window.Oproto, N = window.OprotoNoise;
  const $ = id => document.getElementById(id);
  let session = null, items = {}, last = null;
  const say = t => { $('dsp-note').textContent = t; };
  const BOX = { 'dsp-nr': N.F.NR, 'dsp-auto': N.F.AUTO, 'dsp-manual': N.F.MANUAL, 'dsp-tone': N.F.TONE };
  const NUM = { 'dsp-type': 'type', 'dsp-hz': 'hz', 'dsp-width': 'width', 'dsp-gain': 'gain', 'dsp-tc': 'tc' };

  function draw() {
    const s = last ? N.summary(last) : null;
    for (const id in BOX) $(id).checked = !!(last && (last.flags & BOX[id]));
    $('dsp-nb').checked = !!(s && s.nb);
    if (window.PmrScreen) window.PmrScreen.noise(last ? { nr: !!(last.flags & N.F.NR), nb: !!(s && s.nb) } : null);   // dash-screen: NR and NB on the status line
    $('dsp-mode').textContent = s ? s.mode : '-';
    $('dsp-pulses').textContent = s ? String(s.pulses) : '-';
    if (s) { $('dsp-type').value = last.nr_type ? '1' : '0'; $('dsp-hz').value = s.hz; $('dsp-width').value = s.width; }
  }
  async function change(key, value) {
    if (!session || session.access !== O.Access.CONTROL) { say('Ask for control first: the DSP changes the radio.'); draw(); return; }
    try { const r = await N.send(session, items, key, value); if (r && r.text !== undefined && (key === 'gain' || key === 'tc')) $('dsp-' + key).value = r.value; say(''); }
    catch (e) { say(e.message); draw(); }
  }
  for (const id in BOX) $(id).addEventListener('change', e => change('mode', N.modeWith(last ? last.flags : 0, BOX[id], e.target.checked)));
  $('dsp-nb').addEventListener('change', e => change('nb', e.target.checked ? 1 : 0));
  for (const id in NUM) $(id).addEventListener('change', e => change(NUM[id], Number(e.target.value)));

  // The front panel's NR and DSP keys (settings-ui.js): the same menu item the boxes above change
  const keys = new N.Keys(() => (last ? last.flags : 0), async mode => {
    if (!last || !items.mode) throw new Error('the app is still reading the DSP menu items');
    const r = await N.send(session, items, 'mode', mode), now = r && Number.isInteger(r.value) ? r.value : mode;
    if (last) last = Object.assign({}, last, { flags: (last.flags & N.F.NB) | N.flagsOf(now) });   // NOISE_STATE follows and says the same
    draw();
    return now;
  });
  window.pmrAppKeys = Object.assign(window.pmrAppKeys || {}, {
    NR: { cap: O.Cap.NOISE, press: () => keys.nr() },
    DSP: { cap: O.Cap.NOISE, free: true, press: () => { window.pmrOpenAt('operate/receive', 'dsp'); return 'Opened the DSP panel.'; }, hold: () => keys.dspHeld() },
  });

  const views = window.pmrViews || {};
  window.pmrViews = Object.assign({}, views, {
    async connected(s) {
      if (views.connected) views.connected(s);
      session = s; items = {}; last = null; $('dsp').hidden = false; $('dsp-ctl').disabled = true; draw();
      if (!s.has(O.Cap.NOISE)) { say("This radio doesn't send its noise state (NOISE_STATE), so the DSP section has nothing to show."); return; }
      s.on('noise', f => { last = f; draw(); });
      if (s.noise) { last = s.noise; draw(); }
      say('Reading the DSP menu items...');
      try {
        const got = { items: await O.menuRead(s) };
        items = N.find(got.items);
        for (const k of ['gain', 'tc']) if (items[k]) $('dsp-' + k).value = (await s.request(O.T.SET_GET, { item: items[k].item }, [O.T.SETTING])).value;
        const missing = Object.keys(N.LABELS).filter(k => !items[k]).map(k => N.LABELS[k]);
        $('dsp-ctl').disabled = false;
        say(missing.length ? 'Not in this radio\'s menu: ' + missing.join(', ') + '.' : '');
      } catch (e) { say(e.message); }
    },
    closed() { if (views.closed) views.closed(); session = null; last = null; $('dsp').hidden = true; draw(); },
  });
})();
