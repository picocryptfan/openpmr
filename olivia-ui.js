/* The Olivia section: the receiver on or off, the pair and centre from the menu items, the text as it comes, and the
 * send box (TEXT_SEND target 4, the RTTY and PSK box's rules: the echo is what the radio says went out). */
(function () {
  'use strict';
  const O = window.Oproto, V = window.OprotoOlivia;
  const $ = id => document.getElementById(id);
  let session = null, items = {};
  const rx = new V.Rx();
  const say = t => { $('olivia-msg').textContent = t; };
  for (let v = 0; v < 16; v++) $('olivia-pair').add(new Option(V.pairName(v), v));
  async function change(key, value) {
    if (!session || session.access !== O.Access.CONTROL) { say('Ask for control first: the settings change the radio.'); return; }
    try { await V.send(session, items, key, value); say(''); } catch (e) { say(e.message); }
  }
  async function onOff(on) {
    if (!session || session.access !== O.Access.CONTROL) { say('Ask for control first.'); return; }
    try { await V.run(session, on); say(on ? 'Listening: USB, the digital audio.' : 'Off.'); txAsk(); } catch (e) { say(e.message); }
  }
  $('olivia-pair').addEventListener('change', e => change('pair', Number(e.target.value)));
  $('olivia-centre').addEventListener('change', e => change('centre', Number(e.target.value)));
  $('olivia-on').addEventListener('click', () => onOff(true));
  $('olivia-off').addEventListener('click', () => onOff(false));
  $('olivia-clear').addEventListener('click', () => { rx.text = ''; $('olivia-rx').textContent = ''; });
  // the send box: off with the reason unless connected, in control and Olivia on in USB with the digital TX source
  const tx = new V.Send();
  let tot = 0, totItem = -1;
  const txSay = t => { $('olivia-why').textContent = t; };
  const control = () => !!(session && session.connected && session.access === O.Access.CONTROL);
  const txWhy = () => tx.why({ connected: !!(session && session.connected), textSend: !!(session && session.has(O.Cap.TEXT_SEND) && session.has(O.Cap.TEXT_STATE)), control: control() });
  // beside the box: why more text is refused while a burst is on air, else the air time of what's typed
  const air = () => { $('olivia-air').textContent = tx.busy() || V.airLine(Number($('olivia-pair').value), $('olivia-text').value.length, tot); };
  function txShow() {
    const why = txWhy();
    $('olivia-text').disabled = $('olivia-send').disabled = !!why;
    window.pmrTxStop.report('olivia', !!tx.mode && (tx.pending.length > 0 || tx.queued > 0));
    $('olivia-text').placeholder = why || 'Type, then Send';
    $('olivia-out').textContent = tx.out.slice(-200);
    $('olivia-pending').textContent = tx.pending;
    air();
    if (why) txSay(why);
  }
  function txAsk() { if (session && session.connected && session.has(O.Cap.TEXT_STATE)) session.send(O.T.TEXT_STATE_GET, { target: V.TARGET }); }
  async function txSend() {
    const text = $('olivia-text').value;
    if (txWhy()) { txShow(); return; }
    if (tx.busy()) { txSay(tx.busy()); return; }
    if (!text) return;
    const s = session, stops = s.stops;
    try {
      const a = await s.request(O.T.TEXT_SEND, { target: V.TARGET, flags: O.TS.NOW, text }, [O.T.TEXT_STATE]);
      if (s.stops !== stops) return;   // a Stop since: this answer is older than it, which cleared the text
      tx.add(V.TARGET, text); $('olivia-text').value = '';
      tx.state(a);
      txSay('Sending in ' + V.pairName(Number($('olivia-pair').value)) + '.');
    } catch (e) { txSay(e && e.takenBack ? e.message : V.sendError(e && e.code)); }
    txShow();
  }
  $('olivia-form').addEventListener('submit', e => { e.preventDefault(); txSend(); });
  $('olivia-text').addEventListener('input', air);
  $('olivia-pair').addEventListener('change', air);
  window.pmrTxStop.source('olivia', () => {   // the one stop: any link may send it, control or not, whatever the page knows of the radio's mode
    if (!session || session.send(O.T.TEXT_SEND, { target: V.TARGET, flags: O.TS.CLEAR, text: '' }) < 0) return false;
    tx.clear(); txShow(); txSay('Stopped: the radio ends the burst; the rest is not sent.');
    return true;
  });
  const views = window.pmrViews || {};
  window.pmrViews = Object.assign({}, views, {
    async connected(s) {
      if (views.connected) views.connected(s);
      session = s; items = {}; tot = 0; totItem = -1; $('olivia').hidden = false; $('olivia-ctl').disabled = true;
      tx.reset(); txAsk(); txShow();
      let lastMode = -1;
      s.on('textstate', f => { if (tx.state(f)) txShow(); if (tx.lost) { txSay('Not sent: the radio dropped "' + tx.lost + '".'); tx.lost = ''; } })
        .on('access', txShow)
        .on('state', st => { if (st.mode !== lastMode) { lastMode = st.mode; txAsk(); } })
        .on('setting', f => { if (f.item === totItem) { tot = V.totSeconds(f.value); air(); } });
      s.on('text', f => {
        const k = rx.add(f);
        if (k === 'text') { const el = $('olivia-rx'); el.textContent = rx.text; el.scrollTop = el.scrollHeight; }
        else if (k === 'notice') say('Not running: ' + rx.notice.toLowerCase() + '.');
      });
      try {
        const got = { items: await O.menuRead(s) };
        items = V.find(got.items);
        if (!items.pair || !items.centre) { say("This radio's firmware has no Olivia receiver."); return; }
        $('olivia-pair').value = (await s.request(O.T.SET_GET, { item: items.pair.item }, [O.T.SETTING])).value;
        $('olivia-centre').value = (await s.request(O.T.SET_GET, { item: items.centre.item }, [O.T.SETTING])).value;
        $('olivia-ctl').disabled = false;
        const t = V.findTot(got.items);   // the TX timer, for the air time's warning
        if (t) { totItem = t.item; tot = V.totSeconds((await s.request(O.T.SET_GET, { item: t.item }, [O.T.SETTING])).value); air(); }
        say('');
      } catch (e) { say(e.message); }
    },
    closed() { if (views.closed) views.closed(); session = null; tx.reset(); txShow(); $('olivia').hidden = true; },
  });
})();
