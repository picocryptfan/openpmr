/* The Olivia section: the receiver on or off, the pair and centre from the menu items, the text as it comes. */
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
    try { await V.run(session, on); say(on ? 'Listening: USB, the digital audio.' : 'Off.'); } catch (e) { say(e.message); }
  }
  $('olivia-pair').addEventListener('change', e => change('pair', Number(e.target.value)));
  $('olivia-centre').addEventListener('change', e => change('centre', Number(e.target.value)));
  $('olivia-on').addEventListener('click', () => onOff(true));
  $('olivia-off').addEventListener('click', () => onOff(false));
  $('olivia-clear').addEventListener('click', () => { rx.text = ''; $('olivia-rx').textContent = ''; });
  const views = window.pmrViews || {};
  window.pmrViews = Object.assign({}, views, {
    async connected(s) {
      if (views.connected) views.connected(s);
      session = s; items = {}; $('olivia').hidden = false; $('olivia-ctl').disabled = true;
      s.on('text', f => {
        const k = rx.add(f);
        if (k === 'text') { const el = $('olivia-rx'); el.textContent = rx.text; el.scrollTop = el.scrollHeight; }
        else if (k === 'notice') say('Not running: ' + rx.notice.toLowerCase() + '.');
      });
      try {
        const got = await s.request(O.T.MENU_READ, { first: 0, count: 0xFFFF }, [O.T.MENU_END], O.T.MENU_ITEM);
        items = V.find(got.items);
        if (!items.pair || !items.centre) { say("This radio's firmware has no Olivia receiver."); return; }
        $('olivia-pair').value = (await s.request(O.T.SET_GET, { item: items.pair.item }, [O.T.SETTING])).value;
        $('olivia-centre').value = (await s.request(O.T.SET_GET, { item: items.centre.item }, [O.T.SETTING])).value;
        $('olivia-ctl').disabled = false;
        say('');
      } catch (e) { say(e.message); }
    },
    closed() { if (views.closed) views.closed(); session = null; $('olivia').hidden = true; },
  });
})();
