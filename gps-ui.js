/* The GPS panel: fix, satellites, grid and UTC from GPS (0x99) on stream 6, once a second. The position shows only
 * while the user has it open. Shown when the radio has the GPS cap; needs no control. */
(function () {
  const O = window.Oproto, G = window.OprotoGps;
  const $ = id => document.getElementById(id);
  const el = (tag, t) => { const e = document.createElement(tag); e.textContent = t; return e; };
  let last = null, heard = null;

  function drawPosition() {
    const dl = $('gps-pos-list');
    dl.replaceChildren();
    if (!$('gps-pos').open) return;          // nothing of the position on the page while closed
    if (!last || !last.position) { dl.append(el('dd', 'No position yet.')); return; }
    for (const [k, v] of last.position) dl.append(el('dt', k), el('dd', v));
  }
  function draw() {
    $('gps-fix').textContent = last ? last.fix : '-';
    $('gps-sats').textContent = last ? String(last.sats) : '-';
    $('gps-grid').textContent = last && last.grid ? last.grid : '-';
    $('gps-utc').textContent = last && last.utc ? last.utc : '-';
    drawPosition();
  }
  $('gps-pos').addEventListener('toggle', drawPosition);
  if (window.PmrLists) window.PmrLists.onUnits(() => { if (last) { last = G.summary(heard); draw(); } });

  const views = window.pmrViews || {};
  window.pmrViews = Object.assign({}, views, {
    async connected(s) {
      if (views.connected) views.connected(s);
      last = null; $('gps').hidden = true;
      if (!s.has(O.Cap.GPS)) return;
      s.on('gps', f => { heard = f; last = G.summary(f); draw(); });
      $('gps').hidden = false; draw();
      try { await s.subscribe(O.Stream.GPS, 1, 0); } catch (e) { $('gps-fix').textContent = e.message; }
    },
    closed() { if (views.closed) views.closed(); last = null; draw(); },
  });
})();
