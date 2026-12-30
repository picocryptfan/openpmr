/* The DSP section: NR, NB, auto notch, manual notch and TONE on or off, the NR type and strength, the notch and its width,
 * the LMS gain, the NB level and time, from NOISE_STATE (0xA9) and the settings rows; changes by SET_VALUE, which need control. */
(function () {
  const O = window.Oproto, N = window.OprotoNoise;
  const $ = id => document.getElementById(id);
  let session = null, items = {}, last = null, read = false;
  const say = t => { $('dsp-note').textContent = t; };
  const BOX = { 'dsp-nr': N.F.NR, 'dsp-auto': N.F.AUTO, 'dsp-manual': N.F.MANUAL, 'dsp-tone': N.F.TONE };
  const NUM = { 'dsp-type': 'type', 'dsp-hz': 'hz', 'dsp-width': 'width', 'dsp-strength': 'strength', 'dsp-gain': 'gain', 'dsp-level': 'level', 'dsp-tc': 'tc' };
  const ROWED = ['strength', 'gain', 'level', 'tc'];   // not in NOISE_STATE: read from their rows, and followed there
  // a control whose row this radio lacks is shut
  function shut() {
    for (const id in BOX) $(id).disabled = !items.mode;
    $('dsp-nb').disabled = !items.nb;
    for (const id in NUM) $(id).disabled = !items[NUM[id]];
  }
  const took = f => { for (const k of ROWED) if (items[k] && f && f.item === items[k].item) $('dsp-' + k).value = f.value; };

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
    try {
      const r = await N.send(session, items, key, value);
      took(r); draw();
      say(r && Number.isInteger(r.value) && r.value !== value ? 'The radio took ' + r.text + '.' : '');
    } catch (e) { say(N.refused(e, key, session && session.state)); draw(); }
  }
  for (const id in BOX) $(id).addEventListener('change', e => change('mode', N.modeWith(last ? last.flags : 0, BOX[id], e.target.checked)));
  $('dsp-nb').addEventListener('change', e => change('nb', e.target.checked ? 1 : 0));
  for (const id in NUM) $(id).addEventListener('change', e => change(NUM[id], Number(e.target.value)));

  // The front panel's NR and DSP keys (settings-ui.js): the same menu item the boxes above change
  const keys = new N.Keys(() => (last ? last.flags : 0), async mode => {
    if (!last || !read) throw new Error('the app is still reading the DSP settings');
    if (!items.mode) throw new Error(N.lacks(items));
    const r = await N.send(session, items, 'mode', mode).catch(e => { throw new Error(N.refused(e, 'mode', session && session.state)); }), now = r && Number.isInteger(r.value) ? r.value : mode;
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
      session = s; items = {}; last = null; read = false; $('dsp').hidden = false; $('dsp-ctl').disabled = true; draw();
      if (!s.has(O.Cap.NOISE)) { say("This radio doesn't send its noise state (NOISE_STATE), so the DSP section has nothing to show."); return; }
      s.on('noise', f => { last = f; draw(); }).on('setting', took);
      if (s.noise) { last = s.noise; draw(); }
      say('Reading the DSP settings...');
      try {
        const got = { items: await O.menuRead(s) };
        items = N.find(got.items);
        read = true; shut();
        for (const k of ROWED) if (items[k]) took(await s.request(O.T.SET_GET, { item: items[k].item }, [O.T.SETTING]));
        $('dsp-ctl').disabled = false;
        say(N.lacks(items));
      } catch (e) { say(e.message); }
    },
    closed() { if (views.closed) views.closed(); session = null; last = null; $('dsp').hidden = true; draw(); },
  });
})();
