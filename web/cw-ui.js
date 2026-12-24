/* The CW dashboard (docs/app-dashboard.md § 4, "CW"): a radio line, two tabs (CW, and Koch practice), a state line,
 * the panes and an audio waterfall from 0 to 3000 Hz (dash-line.js). The CW tab holds the decoded text and the send
 * queue (app.js keeps the queue and its pacing) beside the presets and the keyer. The presets are the radio's eight
 * A-CALL slots (cw.js readSlots): a press reads the slot again, fills in {CALL}, {GRID}, {UTC} and {NR}, and queues
 * the text for the radio's keyer at once, as before (app.js's pmrCwQueue); Next serial moves on when {NR} went in. The keyer line sets the radio's keyer speed (TEXT_STATE's wpm, docs/protocol.md) beside the
 * page's. Page only: no decoder or protocol change. Hooks into app.js's pmrViews. */
(function () {
  'use strict';
  const O = window.Oproto, Cw = window.OprotoCw;
  const $ = id => document.getElementById(id);
  const TAB_KEY = 'pmr.cw.tab', TABS = [['cw', 'CW'], ['koch', 'Koch practice']];
  const line = window.PmrDashLine('cwd');
  let session = null, tab = 'cw', radio = null, slots = null;
  const connected = () => !!(session && session.connected);
  const say = t => { $('cw-why').textContent = t; };
  const num = id => +$(id).value || 0;
  const kids = e => Array.from((e && e.children) || []);

  // --- the keyer: the radio's speed, as TEXT_STATE says it, beside the page's own -------------------------------
  function keyerLine() {
    const wpm = num('cw-wpm'), eff = num('cw-eff');
    const page = 'The page paces the queue at ' + wpm + ' wpm' + (eff && eff < wpm ? ', spaced to ' + eff : '') + '.';
    if (!connected()) return page;
    if (!radio) return "The radio's keyer speed: not reported yet (it comes with the first text sent). " + page;
    const r = "The radio's keyer: " + radio.wpm + ' wpm. ';
    return radio.wpm === wpm ? r + 'The page paces at the same speed.' : r + page + ' Set Speed to ' + radio.wpm + ' to match.';
  }
  function stateLine() {
    if (tab === 'koch') {
      const wpm = num('cw-wpm'), eff = num('cw-eff');
      return 'Koch practice runs in this browser, no radio needed. It plays at ' + wpm + ' wpm' + (eff && eff < wpm ? ', spaced to ' + eff : '')
        + ', sidetone ' + num('cw-tone') + ' Hz: set them under Keyer on the CW tab.';
    }
    if (!connected()) return 'CW: not connected.';
    const out = ["Text from the radio's CW decoder"];
    out.push(radio ? "the radio's keyer " + radio.wpm + ' wpm, ' + (radio.queued ? radio.queued + ' characters queued on the radio' : 'nothing queued on the radio')
      : "the radio's keyer speed: not reported yet");
    out.push('signal-to-noise and the decoder\'s speed: not sent by the radio yet');
    return out.join(' · ') + '.';
  }
  function drawState() { $('cwd-state').textContent = stateLine(); $('cw-keyer').textContent = keyerLine(); }

  // --- the tabs ---------------------------------------------------------------------------------------------------
  function setTab(id, keep) {
    tab = TABS.some(t => t[0] === id) ? id : 'cw';
    $('cwd').setAttribute('data-tab', tab);
    for (const b of kids($('cwd-tabs'))) b.setAttribute('aria-selected', String(b.getAttribute('data-tab') === tab));
    if (tab === 'cw') { const r = $('cw-rx'); r.scrollTop = r.scrollHeight; }
    if (!keep) { try { window.localStorage.setItem(TAB_KEY, tab); } catch (e) { /* storage off */ } }
    drawState();
  }
  for (const [id, name] of TABS) {
    const b = document.createElement('button');
    b.textContent = name; b.setAttribute('type', 'button'); b.setAttribute('role', 'tab'); b.setAttribute('data-tab', id);
    b.onclick = () => setTab(id);
    $('cwd-tabs').append(b);
  }

  // --- the decoded text, newest at the foot -----------------------------------------------------------------------
  function text(f) {
    if (f.source !== 1) return;
    const e = $('cw-rx');
    e.textContent = (e.textContent + f.text + (f.flags & 1 ? '\n' : '')).slice(-2000);
    e.scrollTop = e.scrollHeight;
  }

  // --- the presets: a press queues the slot's text for the keyer ----------------------------------------------------
  const buttons = [];
  for (let n = 0; n < Cw.SLOTS; n++) {
    const b = document.createElement('button');
    b.type = 'button'; b.textContent = (n + 1) + ': empty'; b.disabled = true;
    b.onclick = () => fill(n);
    buttons.push(b); $('cw-presets').append(b);
  }
  // queueing transmits: as before, a press needs control and a radio that takes text
  const canSend = () => !!(session && session.connected && session.access === O.Access.CONTROL && session.has(O.Cap.TEXT_SEND));
  function drawSlots() {
    const can = canSend();
    buttons.forEach((b, n) => {
      const s = slots && slots[n];
      b.textContent = (n + 1) + (s && s.text ? ': ' + s.text : ': empty');
      b.title = s && s.text ? 'Queues for the keyer: ' + s.text : 'Empty: set it under Edit or on the radio’s A-CALL screen.';
      b.disabled = !can || !(s && s.text);
    });
  }
  async function readSlots() {
    const s = session;
    const got = s && s.connected ? await Cw.readSlots(s, O.T).catch(() => null) : null;
    if (s !== session) return;
    slots = got; drawSlots();
    if (!got && connected()) say('This radio has no A-CALL slots, so there are no presets.');
  }
  async function fill(n) {
    if (!connected()) return false;
    const s = session, stops = s.stops;
    let p;
    try { p = await Cw.readSlot(session, O.T, n); } catch (e) { say('The radio did not answer for slot ' + (n + 1) + '.'); return false; }
    if (s !== session || s.stops !== stops) { say('Cancelled before it was sent.'); return false; }   // stopped while the slot was read
    if (!p.text) { say('Slot ' + (n + 1) + ' is empty.'); readSlots(); return false; }
    const r = Cw.expand(p.text, { call: $('cw-call').value.trim().toUpperCase(), grid: $('cw-grid').value.trim(), utcMin: Cw.utcMin(new Date()), serial: num('cw-nr') || 1 });
    if (r.missing.length) { say('Set your ' + [...new Set(r.missing)].join(' and ') + ' under Keyer first: the preset puts it in.'); return false; }
    if (!window.pmrCwQueue || !window.pmrCwQueue(r.text)) return false;   // it says why in the line below the send box
    if (r.usedNr) {
      const e = $('cw-nr');
      e.value = String(Math.min(9999, (num('cw-nr') || 1) + 1));
      if (typeof Event === 'function' && e.dispatchEvent) e.dispatchEvent(new Event('change'));   // app.js keeps it
    }
    say('Queued: ' + r.text);
    return true;
  }
  // app.js calls these: after a slot is saved, and when control or the radio's abilities change
  window.pmrCwSlots = readSlots;
  window.pmrCwDraw = drawSlots;

  for (const id of ['cw-wpm', 'cw-eff', 'cw-tone']) { const e = $(id); if (e.addEventListener) e.addEventListener('change', drawState); }

  const views = window.pmrViews || {};
  window.pmrViews = Object.assign({}, views, {
    connected(s) {
      if (views.connected) views.connected(s);
      session = s; radio = null; slots = null;
      line.connected(s);
      s.on('text', f => { if (session === s) text(f); })
        .on('textstate', f => { if (session === s && f.target === 1) { radio = f; drawState(); } });
      if (s.has(O.Cap.TEXT_STATE)) s.send(O.T.TEXT_STATE_GET, { target: 1 });
      drawSlots(); drawState(); readSlots();
    },
    closed() { if (views.closed) views.closed(); session = null; radio = null; line.closed(); drawState(); },
  });
  let start = 'cw';
  try { start = window.localStorage.getItem(TAB_KEY) || start; } catch (e) { /* storage off */ }
  setTab(start, true); line.draw();
  window.pmrCw = { setTab, fill, readSlots, TABS };
})();
