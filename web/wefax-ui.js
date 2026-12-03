/* The weather fax panel: the chart building as WEFAX_LINE comes (decoder 7 on the radio), the state from
 * WEFAX_STATE, save as PNG with the station and time; lines a minute and IOC set through the menu items labelled
 * WEFAX LPM and WEFAX IOC; the operator's schedule kept in this browser, with a tune button and, while this page is
 * open, the radio tuned at each entry's time (STATE_SET, needs control). Without cap bit 27 the section says so. */
(function () {
  const O = window.Oproto, W = window.PmrWefax, T = O.T;
  const $ = id => document.getElementById(id);
  let session = null, rx = new W.Receiver(), items = null, station = '';
  const sched = new W.Schedule(window.localStorage || W.memoryStorage());
  const control = () => session && session.connected && session.access === O.Access.CONTROL;
  const has = () => !!(session && session.connected && session.has(W.CAP_WEFAX));
  const say = t => { $('wefax-state').textContent = t; };

  function drawLine(c, line) {
    const cv = $('wefax-rx');
    if (cv.width !== c.width) { cv.width = c.width; cv.height = 1350; }
    if (line >= cv.height) return;
    cv.getContext('2d').putImageData(new ImageData(c.rgba(line, line + 1), c.width, 1), 0, line);
  }
  function onLine(f) {
    rx.onLine(f);
    const c = rx.cur;
    if (f.x0 + 2 * f.px.length >= f.width) drawLine(c, f.line);   // the line's last part: draw it
    $('wefax-save').disabled = false;
  }
  function onState(s) {
    say((W.STATES[s.state] || 'Unknown state') + ', ' + s.lpm + ' lpm, IOC ' + s.ioc + ', offset ' + (s.offset_dhz / 10).toFixed(1)
      + ' Hz, ' + s.lines + ' lines.');
  }
  function save() {
    const c = rx.cur;
    if (!c || !c.rows) return;
    const cv = document.createElement('canvas');
    cv.width = c.width; cv.height = c.rows;
    cv.getContext('2d').putImageData(new ImageData(c.rgba(), c.width, c.rows), 0, 0);
    cv.toBlob(b => { const a = document.createElement('a'); a.href = URL.createObjectURL(b); a.download = W.fileName(station, c.time); a.click(); setTimeout(() => URL.revokeObjectURL(a.href), 1000); }, 'image/png');
  }
  // the menu's WEFAX LPM and WEFAX IOC items, by label, read once a connection
  async function setMenu(lpm, ioc) {
    if (!control()) throw new Error('Take control of the radio first.');
    if (!items) items = (await session.request(T.MENU_READ, { first: 0, count: 0xFFFF }, [T.MENU_END], T.MENU_ITEM)).items;
    const find = l => items.find(i => String(i.label).toUpperCase() === l);
    const a = find('WEFAX LPM'), b = find('WEFAX IOC');
    if (!a || !b) throw new Error('This radio\'s menu has no WEFAX LPM or WEFAX IOC.');
    await session.request(T.SET_VALUE, { item: a.item, value: W.LPM.indexOf(lpm) }, [T.SETTING]);
    await session.request(T.SET_VALUE, { item: b.item, value: W.IOC.indexOf(ioc) }, [T.SETTING]);
  }
  async function tune(e) {
    if (!control()) { say('Take control of the radio first.'); return; }
    try { await session.setState({ rx_hz: e.hz }); await setMenu(e.lpm, e.ioc); station = e.station; $('wefax-lpm').value = e.lpm; $('wefax-ioc').value = e.ioc;
      say('Tuned to ' + e.station + ', ' + (e.hz / 1000).toFixed(1) + ' kHz.'); }
    catch (err) { say('Not tuned: ' + (err.message || err)); }
  }
  function list() {
    const ul = $('wefax-list'); ul.textContent = '';
    if (!sched.list.length) { const li = document.createElement('li'); li.textContent = 'No entries.'; ul.append(li); return; }
    sched.list.forEach((e, i) => {
      const li = document.createElement('li');
      li.textContent = e.utc + ' UTC, ' + e.station + ', ' + (e.hz / 1000).toFixed(1) + ' kHz, ' + e.lpm + ' lpm, IOC ' + e.ioc + ' ';
      const t = document.createElement('button'); t.textContent = 'Tune'; t.onclick = () => tune(e); t.disabled = !has();
      const d = document.createElement('button'); d.textContent = 'Delete'; d.onclick = () => { sched.remove(i); list(); };
      li.append(t, ' ', d); ul.append(li);
    });
  }
  function enable() {
    const on = has();
    $('wefax-none').hidden = on || !(session && session.connected);
    $('wefax-lpm').disabled = $('wefax-ioc').disabled = !on;
    list();
  }

  $('wefax-add').onclick = () => {
    const bad = sched.add({ station: $('wefax-st').value, hz: Math.round(parseFloat($('wefax-khz').value) * 1000), utc: $('wefax-utc').value,
      lpm: +$('wefax-slpm').value, ioc: +$('wefax-sioc').value });
    $('wefax-msg').textContent = bad;
    list();
  };
  $('wefax-lpm').onchange = $('wefax-ioc').onchange = () => setMenu(+$('wefax-lpm').value, +$('wefax-ioc').value).catch(e => say(e.message || String(e)));
  $('wefax-save').onclick = save;
  setInterval(() => { if (has() && control()) for (const e of sched.due()) tune(e); }, 15000);
  list();

  const views = window.pmrViews || {};
  window.pmrViews = Object.assign({}, views, {
    connected(s) {
      if (views.connected) views.connected(s);
      session = s; items = null;
      $('wefax').hidden = false;
      s.on('wefaxline', onLine).on('wefaxstate', onState).on('access', enable);
      enable();
    },
    closed() { if (views.closed) views.closed(); session = null; enable(); say('Not connected.'); },
  });
})();
