/* The Pictures dashboard (docs/app-dashboard.md § 4, "Pictures"): a radio line, two tabs (SSTV, Weather fax), the
 * mode's pane and an audio waterfall from 0 to 3000 Hz (dash-line.js). Each pane is today's section with its ids and
 * its script (sstv-ui.js, wefax-ui.js) in three boxes: the picture coming in, the gallery, and send. The app keeps
 * no weather fax charts and sends no fax yet: those boxes say so. Page only: no decoder or protocol change. */
(function () {
  'use strict';
  const $ = id => document.getElementById(id);
  const MODE_KEY = 'pmr.pictures.mode', MODES = [['sstv', 'SSTV'], ['wefax', 'Weather fax']];
  const line = window.PmrDashLine('pic');
  let mode = 'sstv';
  const kids = e => Array.from((e && e.children) || []);

  function setMode(id, keep) {
    mode = MODES.some(m => m[0] === id) ? id : 'sstv';
    $('pic').setAttribute('data-mode', mode);
    for (const b of kids($('pic-tabs'))) b.setAttribute('aria-selected', String(b.getAttribute('data-mode') === mode));
    if (!keep) { try { window.localStorage.setItem(MODE_KEY, mode); } catch (e) { /* storage off */ } }
  }
  for (const [id, name] of MODES) {
    const b = document.createElement('button');
    b.textContent = name; b.setAttribute('type', 'button'); b.setAttribute('role', 'tab'); b.setAttribute('data-mode', id);
    b.onclick = () => setMode(id);
    $('pic-tabs').append(b);
  }

  const views = window.pmrViews || {};
  window.pmrViews = Object.assign({}, views, {
    connected(s) { if (views.connected) views.connected(s); line.connected(s); },
    closed() { if (views.closed) views.closed(); line.closed(); },
  });
  let start = 'sstv';
  try { start = window.localStorage.getItem(MODE_KEY) || start; } catch (e) { /* storage off */ }
  setMode(start, true); line.draw();
  window.pmrPictures = { setMode, MODES };
})();
