/* The NBEMS forms section: fill an ICS-213, radiogram or plain-text form, see exactly what goes out, and send it wrapped
 * through the radio's TEXT_SEND queue in its PSK mode, only when the operator presses Send. Wrapped forms found in any
 * decoder's text stream show as the form, with their checksum's state, and save as flmsg's file on the operator's press. */
(function () {
  const O = window.Oproto, D = window.OprotoDecoders, N = window.OprotoNbems;
  const $ = id => document.getElementById(id);
  const el = (tag, cls, text) => { const e = document.createElement(tag); if (cls) e.className = cls; if (text !== undefined) e.textContent = text; return e; };
  const CALL_KEY = 'nbems-call';
  let session = null, out = '', got = [];
  const mode = new D.TextSend(), scan = new N.Scanner();
  const feed = new N.Feeder((target, text, flags) => session.request(O.T.TEXT_SEND, { target, flags, text }, [O.T.TEXT_STATE], undefined, { more: true }));
  const say = t => { $('nbems-why').textContent = t; };
  const control = () => !!(session && session.connected && session.access === O.Access.CONTROL);

  // the form's fields, drawn when the form changes
  function drawFields() {
    const box = $('nbems-fields'), f = N.FORMS[$('nbems-form').value];
    box.textContent = '';
    for (const [tag, label, multi] of f.fields) {
      const l = el('label', '', label + ' '), i = el(multi ? 'textarea' : 'input');
      i.id = 'nbems-f-' + tag; i.dataset.tag = tag; i.spellcheck = false;
      if (multi) i.rows = 4; else i.autocomplete = 'off';
      l.append(i); box.append(l);
    }
    preview();
  }
  // the exact text Send gives the radio, rebuilt on every change
  function preview() {
    const id = $('nbems-form').value, values = {};
    for (const i of $('nbems-fields').querySelectorAll('[data-tag]')) values[i.dataset.tag] = i.value;
    const call = $('nbems-call').value.trim();
    out = N.wrap(N.fileName(id, { name: $('nbems-name').value }), N.buildForm(id, values, { call }));
    $('nbems-preview').textContent = out;
    const t = m => Math.round(N.airtime(out, m)) + ' s';
    $('nbems-time').textContent = out.length + ' characters: about ' + t('psk31') + ' in PSK31, ' + t('psk63') + ' in PSK63, ' + t('psk125') + ' in PSK125.';
    show();
  }
  function why() {
    const s = session;
    if (!s || !s.connected) return 'Not connected.';
    if (!(s.has(O.Cap.TEXT_SEND) && s.has(O.Cap.TEXT_STATE))) return 'This radio takes no PSK text to send.';
    if (!control()) return 'Ask for control first: sending a form transmits.';
    return N.carries(mode.mode);
  }
  function show() {
    const w = why();
    $('nbems-send').disabled = !!w || feed.active || !$('nbems-call').value.trim();
    window.pmrTxStop.report('nbems', feed.sending);
    if (feed.active) say('Sending: ' + feed.sent + ' of ' + feed.total + ' characters given to the radio.');
    else if (w) say(w);
    else if (!$('nbems-call').value.trim()) say('Put your call in: the form carries it.');
  }
  // whatever ended the form: a piece already on its way must not start the sending again
  function clear() { return !!(session && session.connected) && session.send(O.T.TEXT_SEND, { target: feed.target || 3, flags: O.TS.CLEAR, text: '' }) >= 0; }
  function finished() {
    if (feed.error === null) say('All ' + feed.total + ' characters given to the radio; it ends the send when its queue empties.');
    else if (feed.error === 'stopped') say('Stopped: the rest was not sent.');
    else if (feed.error === 'ended') { clear(); say('Cut short: the radio ended the send (' + feed.sent + ' of ' + feed.total + ' characters went in). Send again.'); }
    else say(D.textSendError(feed.error, feed.target));
    show();
  }
  async function send() {
    if (why() || feed.active || !out) { show(); return; }   // only from the operator's press of Send
    const no = session.barred && session.barred(O.T.TEXT_SEND, { target: 3, flags: O.TS.NOW, text: out });
    if (no) { say(no); return; }
    const p = feed.start(mode.mode, out, 0);
    show();
    await p;
    if (!feed.active) finished();
  }

  // received forms, newest at the top
  function drawGot() {
    const box = $('nbems-got');
    box.textContent = '';
    for (const [k, r] of got.entries()) {
      const d = el('div', 'nbems-msg'), f = r.form;
      const state = r.state === 'good' ? 'checksum good' : r.state === 'bad' ? 'checksum bad (' + r.sum + ', it says ' + r.want + '): the text has errors' : 'cut short: no end mark';
      d.append(el('h3', '', (f ? f.title : 'Wrapped text') + ' · ' + (r.name || 'no name') + ' · ' + (D.TEXT_SOURCE[r.source] || 'source ' + r.source) + ' · ' + state));
      if (f && f.fields.length) {
        const dl = el('dl');
        if (f.from) dl.append(el('dt', '', 'From'), el('dd', '', f.from));
        for (const [, label, v] of f.fields) dl.append(el('dt', '', label), el('dd', '', v));
        d.append(dl);
      } else d.append(el('pre', '', r.text));
      const b = el('button', 'saves', 'Save file'); b.type = 'button'; b.dataset.k = k;
      d.append(b); box.append(d);
    }
    if (!got.length) box.append(el('p', '', 'No forms received yet.'));
    box.scrollTop = box.scrollHeight;   // the newest at the foot (the Text dashboard)
    const part = Object.keys(scan.buf).map(s => scan.partial(s)).filter(Boolean);
    $('nbems-partial').textContent = part.length ? 'Receiving a form (' + part[0].length + ' characters so far).' : '';
  }
  function save(r) {
    const name = (r.name || 'received.txt').replace(/[^A-Za-z0-9._-]/g, '_').replace(/^\.+/, '') || 'received.txt';
    const a = el('a'); a.href = URL.createObjectURL(new Blob([r.text], { type: 'text/plain' })); a.download = (r.state === 'good' ? '' : r.state + '-') + name;
    document.body.append(a); a.click(); a.remove(); setTimeout(() => URL.revokeObjectURL(a.href), 1000);
  }
  $('nbems-got').addEventListener('click', e => { const k = e.target.dataset && e.target.dataset.k; if (k !== undefined && got[k]) save(got[k]); });
  $('nbems-clear').onclick = () => { got = []; scan.clear(); drawGot(); };

  for (const [id, f] of Object.entries(N.FORMS)) { const o = el('option', '', f.title); o.value = id; $('nbems-form').append(o); }
  $('nbems-call').value = localStorage.getItem(CALL_KEY) || '';
  $('nbems-call').addEventListener('change', () => localStorage.setItem(CALL_KEY, $('nbems-call').value.trim().toUpperCase()));
  $('nbems-form').onchange = drawFields;
  $('nbems-fields').addEventListener('input', preview);
  for (const id of ['nbems-call', 'nbems-name']) $(id).addEventListener('input', preview);
  $('nbems-send').onclick = send;
  window.pmrTxStop.source('nbems', () => {   // the one stop: drops what isn't given yet and clears what the radio still holds
    const more = feed.stop();   // false once the radio's queue is empty: it still keys the last characters and the ending
    const sent = !!(session && session.connected) && session.send(O.T.TEXT_SEND, { target: feed.target || 3, flags: O.TS.CLEAR, text: '' }) >= 0;
    if (more) finished(); else say('Stopped at the end of the form.');
    return sent;   // false: the radio's queue was not cleared
  });
  drawFields(); drawGot();

  const views = window.pmrViews || {};
  window.pmrViews = Object.assign({}, views, {
    async connected(s) {
      if (views.connected) views.connected(s);
      session = s; mode.reset(); feed.reset(); show();
      s.on('text', f => { const r = scan.push(f.source, f.text, f.flags & 1); if (r.length) got.push(...r); drawGot(); })
        .on('textstate', f => { mode.state(f); const p = feed.state(f); if (p) p.then(() => { if (!feed.active) finished(); }); show(); })
        .on('halt', () => { if (feed.active) { feed.fail('ended'); finished(); } })   // stop-empties: a stop somewhere else
        .on('access', () => { if (!control() && feed.active && feed.stop()) finished(); else show(); });   // the rest never goes on under a later control
      return true;
    },
    closed() {
      if (views.closed) views.closed();
      for (const src of Object.keys(scan.buf)) got.push(...scan.flush(src));
      feed.stop(); session = null; drawGot(); show();
    },
  });
})();
