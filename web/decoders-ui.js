/* The NavTex, DSC and Hell view: the DECODER setting (config id 540, through SET_GET and SET_VALUE) and the DECODE
 * records, newest at the top: NavTex messages with their header and characters lost, DSC calls by field, Hell as a
 * line of its columns. Shown when the radio has the settings cap and the DECODER item. Receive only. */
(function () {
  const O = window.Oproto, D = window.OprotoDecoders;
  const $ = id => document.getElementById(id);
  const recs = new D.Records();
  let session = null, value = null;
  const control = () => session && session.connected && session.access === O.Access.CONTROL;
  const say = t => { $('dec-why').textContent = t; };
  const el = (tag, cls, text) => { const e = document.createElement(tag); if (cls) e.className = cls; if (text !== undefined) e.textContent = text; return e; };

  function enable() { $('dec-mode').disabled = !(session && session.connected && value && control()); }
  function showValue(s) { value = s; $('dec-mode').value = String(s.value); enable(); }

  function hell(rec) {
    const c = document.createElement('canvas'), n = rec.cols.length, rows = O.DEC_HELL_ROWS;
    c.width = Math.max(1, n); c.height = rows;
    const g = c.getContext('2d'), img = g.createImageData(c.width, rows);
    rec.cols.forEach((col, x) => col.forEach((v, r) => {
      const i = ((rows - 1 - r) * c.width + x) * 4, k = 255 - v; // bottom first; dark is signal
      img.data[i] = img.data[i + 1] = img.data[i + 2] = k; img.data[i + 3] = 255;
    }));
    g.putImageData(img, 0, 0);
    c.style.width = (n * 3) + 'px';
    const box = el('div', 'dec-hell'); box.append(c);
    return box;
  }
  function draw() {
    const list = $('dec-list');
    list.replaceChildren();
    for (const r of recs.list) {
      const d = el('div', 'dec-rec');
      if (r.type === 'navtex') {
        const state = r.done ? (r.complete ? 'complete' : 'ended early') + ', ' + r.chars + ' characters, ' + r.lost + ' lost' : 'receiving';
        d.append(el('h3', '', 'NavTex ' + (r.header || '(no header)') + ' · ' + state), el('pre', '', r.text));
      } else if (r.type === 'dsc') {
        const dl = el('dl');
        for (const [k, v] of D.dscFields(r)) dl.append(el('dt', '', k), el('dd', '', v));
        d.append(el('h3', '', 'DSC call'), el('pre', '', r.line), dl);
      } else if (r.type === 'dsctext') d.append(el('pre', '', 'DSC: ' + r.text));
      else if (r.type === 'packet') {
        const t = new Date(r.time).toLocaleTimeString(), where = r.lat === undefined ? '' : ' · ' + r.lat.toFixed(4) + ', ' + r.lon.toFixed(4);
        d.append(el('h3', '', t + ' · ' + r.from + ' to ' + r.to + (r.path ? ' via ' + r.path : '') + where), el('pre', '', r.info));
      } else d.append(el('h3', '', 'Hell'), hell(r));
      list.append(d);
    }
    if (!recs.list.length) list.append(el('p', '', 'Nothing decoded yet.'));
  }
  $('dec-mode').onchange = async () => {
    if (!control()) { say('Take control of the radio first.'); if (value) $('dec-mode').value = String(value.value); return; }
    try { showValue(await D.setDecoder(session, +$('dec-mode').value)); say(value.value ? value.text + ' on: records show here as they come.' : 'Decoder off.'); }
    catch (e) { if (value) $('dec-mode').value = String(value.value); say(e.message); }
  };
  $('dec-clear').onclick = () => { recs.clear(); draw(); };

  const views = window.pmrViews || {};
  window.pmrViews = Object.assign({}, views, {
    async connected(s) {
      if (views.connected) views.connected(s);
      session = s; value = null;
      $('dec').hidden = true;
      s.on('decode', f => { recs.add(f); draw(); }).on('packet', f => { recs.addPacket(f); draw(); }).on('access', enable)
        .on('setting', f => { if (f.item === D.DECODER_ITEM) showValue(f); });
      if (!s.has(O.Cap.SETTINGS)) return;
      try { showValue(await D.getDecoder(s)); $('dec').hidden = false; draw(); say('The decoder needs control to change; the list needs none.'); }
      catch (e) { /* no DECODER on this radio */ }
    },
    closed() { if (views.closed) views.closed(); session = null; enable(); say('Not connected. The list stays until you clear it.'); },
  });
})();
