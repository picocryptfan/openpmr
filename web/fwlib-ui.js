/* The firmware to write, chosen in the update's first step: built into this app, testing or stable from our GitHub
 * repository (public: no token needed), a kept backup, or another file; and the "GitHub access" setting. The logic and
 * the checks are in fwlib.js; update-ui.js keeps the chosen image (window.pmrFirmware) and its steps after the choice. */
(function () {
  const L = window.PmrFwLib, I = window.PmrImage;
  const $ = id => document.getElementById(id);
  const tokens = L.tokenStore((() => { try { return window.localStorage; } catch (e) { return null; } })());
  const fx = L.pickFetch(window);
  let gh = null, got = {}, picked = null, userPicked = false, busy = false, asked = false;
  const fwSay = (t, link) => {
    const p = $('fw-say');
    p.replaceChildren(t || '');
    if (link) { const a = document.createElement('a'); a.href = link; a.target = '_blank'; a.rel = 'noopener'; a.textContent = 'the release on GitHub'; p.append(' (', a, ')'); }
  };
  const host = () => window.pmrFirmware;

  function list() {
    const h = host();
    return L.choices({ builtIn: h && h.builtIn(), builtInWhy: h && h.builtInWhy(), gh, got, kept: h ? h.kept() : [] })
      .filter(c => !window.radioPage || !(c.kind === 'github' || (c.kind === 'file' && window.radioPage.files !== true)));   // no internet inside Dashboard, and files only in a new one
  }
  function draw() {
    const items = list();
    if (!userPicked) picked = L.defaultChoice(items) || picked;
    const rows = items.map(c => {
      const l = document.createElement('label'), r = document.createElement('input');
      r.type = 'radio'; r.name = 'fw-pick'; r.value = c.key; r.checked = c.key === picked; r.disabled = busy;
      r.addEventListener('change', () => choose(c));
      l.append(r, ' ' + c.label);
      if (c.why && c.kind !== 'file') { const s = document.createElement('small'); s.textContent = ' ' + c.why; l.append(s); }
      const d = document.createElement('div'); d.append(l); return d;
    });
    $('fw-list').replaceChildren(...rows);
    if (!userPicked) use(items.find(c => c.key === picked));
  }
  // hand the chosen image to the flow; a choice that isn't ready gives the flow its reason instead
  function use(c) {
    const h = host();
    if (!h || !c) return;
    if (c.kind === 'builtin') h.use(c.ready ? h.builtIn() : null, c.why);
    else if (c.kind === 'github') h.use(c.ready ? got[c.channel] : null, c.why);
    else if (c.kind === 'kept') {
      const rec = h.kept().find(r => r.id === c.id), k = rec ? I.checkImage(rec.bytes) : null;
      h.use(k && k.ok ? { ok: true, label: rec.name, img: k.padded } : null, k ? rec.name + ' can\'t be written: ' + k.errs.join(' ') : 'That backup is gone.');
    }
  }
  async function choose(c) {
    if (c.kind === 'file') { $('dfu-file').click(); draw(); return; }   // chosen once a file is picked (update-ui.js)
    userPicked = true; picked = c.key; fwSay('');
    if (c.kind === 'github' && !c.ready) await fetchChannel(c.channel);
    const now = list().find(x => x.key === c.key);
    use(now); draw();
    if (now && !now.ready && now.why) fwSay(now.why);
  }
  async function fetchChannel(channel) {
    const rel = gh && gh[channel];
    if (!rel) return;
    busy = true; draw(); fwSay('Downloading the ' + channel + ' firmware ' + rel.tag + ' from GitHub and checking it...');
    try { got[channel] = await L.download(fx, tokens.get(), rel, I, I.sha256); fwSay(got[channel].ok ? got[channel].label + ' is downloaded and checked.' : ''); }
    catch (e) { got[channel] = { ok: false, errs: [e.message] }; fwSay(e.message, e.link); }
    busy = false; draw();
  }
  // the list from GitHub, then the newest stable downloaded and checked, so it can be the default
  async function look() {
    if (window.radioPage) return;
    try { gh = await L.listReleases(fx, tokens.get()); got = {}; }
    catch (e) { gh = null; fwSay(e.message, e.link); draw(); return; }
    draw();
    if (gh.stable) await fetchChannel('stable');
  }
  window.pmrFwChoice = {
    refresh: draw,
    picked() { userPicked = true; picked = 'file'; draw(); },
  };
  for (const id of ['dfu-start', 'upd-start']) {
    const b = $(id);
    if (b) b.addEventListener('click', () => { if (!asked) { asked = true; look(); } });
  }
  $('fw-github').addEventListener('click', () => { asked = true; look(); });

  // Settings, GitHub access: paste, check (one call that lists releases), forget
  const ghSay = t => { $('gh-say').textContent = t; };
  function drawToken() {
    const m = tokens.masked();
    $('gh-token').value = ''; $('gh-token').placeholder = m ? 'Token kept: ' + m : 'Paste the token';
    $('gh-forget').disabled = !m;
  }
  $('gh-check').addEventListener('click', async () => {
    const t = $('gh-token').value.trim() || tokens.get();
    $('gh-token').value = '';
    if (!t) { ghSay(L.HOW); return; }
    $('gh-check').disabled = true; ghSay('Asking GitHub...');
    try {
      const ch = await L.listReleases(fx, t);
      tokens.set(t);
      ghSay('The token works and is kept on this computer only (' + tokens.masked() + '). On GitHub: ' +
        (ch.stable ? 'stable ' + ch.stable.tag : 'no stable release') + ', ' + (ch.testing ? 'testing ' + ch.testing.tag : 'no testing release') + '.');
      gh = ch; got = {}; draw();
    } catch (e) { ghSay((e.message || 'The check didn\'t go.') + (tokens.get() ? '' : ' Nothing was kept.')); }
    $('gh-check').disabled = false; drawToken();
  });
  $('gh-forget').addEventListener('click', () => {
    tokens.forget(); gh = null; got = {}; if (picked === 'testing' || picked === 'stable') userPicked = false;
    ghSay('The token is forgotten on this computer. To stop it working everywhere, delete it on GitHub too.');
    drawToken(); draw();
  });
  $('gh-how').textContent = L.HOW;
  drawToken(); draw();
})();
