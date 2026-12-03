/* The Spots section and the tune link (logic in spots.js). Nothing is fetched until the operator presses Refresh;
 * "Every minute" then refreshes once a minute while the page is in view. A tap on Tune sets the frequency and mode
 * through app.js's setState (window.pmrTune), only with control; nothing here keys the radio. Feed text is shown
 * as text, never as markup. */
(function () {
  const S = window.OprotoSpots;
  const $ = id => document.getElementById(id);
  let spots = [], shown = [], last = 0, busy = false, timer = null, link = null;
  const ctl = () => window.pmrTune || { may: () => false, set() {} };
  const say = t => { $('spots-note').textContent = t; };
  const opts = (el, list) => el.replaceChildren(...list.map(([v, t]) => new Option(t, v)));

  opts($('spots-band'), [['', 'any']].concat(S.BANDS.map(b => [b[0], b[0]]), [['other', 'other']]));
  opts($('spots-mode'), [['', 'any'], ['CW', 'CW'], ['SSB', 'SSB'], ['AM', 'AM'], ['FM', 'FM'], ['data', 'data'], ['other', 'other']]);
  opts($('spots-source'), [['', 'any']].concat(Object.keys(S.FEEDS).map(k => [k, k])));
  opts($('spots-age'), [['', 'any'], ['10', '10 min'], ['30', '30 min'], ['60', '1 hour']]);
  $('spots-age').value = '30';

  const hhmm = ms => ms ? new Date(ms).toISOString().slice(11, 16) : '-';
  function draw() {
    const by = { band: $('spots-band').value, mode: $('spots-mode').value, source: $('spots-source').value, max_age_min: Number($('spots-age').value) };
    shown = S.filter(spots, by, Date.now()); markVer++; lastKey = '';
    $('spots-rows').replaceChildren(...shown.map(s => {
      const tr = document.createElement('tr');
      for (const v of [hhmm(s.time_ms), s.call, s.ref, (s.hz / 1e6).toFixed(4), s.mode, s.source, s.comment]) {
        const td = document.createElement('td'); td.textContent = v; tr.appendChild(td);
      }
      const td = document.createElement('td'), b = document.createElement('button');
      b.type = 'button'; b.textContent = 'Tune'; b.title = S.describe(S.tuneFields(s.mode, s.hz));
      b.addEventListener('click', () => say(S.tune(s, ctl()).text));
      const lg = document.createElement('button');
      lg.type = 'button'; lg.textContent = 'Log'; lg.title = 'A new QSO with ' + s.call + ', ' + s.ref;
      lg.addEventListener('click', () => { if (window.pmrLog && window.pmrLog.fromSpot) window.pmrLog.fromSpot(s); });
      td.append(b, ' ', lg); tr.appendChild(td);
      return tr;
    }));
    $('spots-count').textContent = spots.length ? shown.length + ' of ' + spots.length + ' spots, read at ' + hhmm(last) + ' UTC.' : '';
  }

  async function refresh(auto) {
    const now = Date.now();
    if (busy) return;
    if (!S.due(last, now, auto)) { if (!auto) say('Read less than 15 s ago: wait a moment.'); return; }
    busy = true; last = now;
    try {
      const r = await S.fetchAll(window.fetch.bind(window));
      spots = r.spots;
      say(r.errors.length ? 'Not read: ' + r.errors.join('; ') + '.' : '');
    } catch (e) { say(e.message); }
    busy = false;
    draw();
  }
  $('spots-refresh').addEventListener('click', () => refresh(false));
  $('spots-auto').addEventListener('change', e => {
    clearInterval(timer); timer = null;
    if (e.target.checked) timer = setInterval(() => { if (document.visibilityState === 'visible') refresh(true); }, S.AUTO_MS);
  });
  for (const id of ['spots-band', 'spots-mode', 'spots-source', 'spots-age']) $(id).addEventListener('change', draw);

  // Markers over the waterfall: the spots the list shows, inside the span. Per spectrum frame frame() builds one
  // short key (centre, span, width, list version) and compares it; the marks are rebuilt only when it changes. The
  // width is read on resize, not per frame. A tap tunes as the list's Tune does: receive only, with control, no PTT.
  let markVer = 0, lastKey = '', wfWidth = 0;
  const wfMarks = $('wf-marks');
  const wfMeasure = () => { const c = $('waterfall'); wfWidth = c ? c.clientWidth : 0; lastKey = ''; };
  window.addEventListener('resize', wfMeasure);
  function frame(f) {
    if (!wfWidth) wfMeasure();
    const key = f.centre_hz + '|' + f.span_hz + '|' + wfWidth + '|' + markVer;
    if (key === lastKey) return;
    lastKey = key;
    const m = S.marks(shown, f.centre_hz, f.span_hz, wfWidth);
    wfMarks.replaceChildren(...m.marks.map(({ spot, x, lane }) => {
      const b = document.createElement('button');
      b.type = 'button'; b.textContent = spot.call; b.style.left = (x * 100).toFixed(2) + '%'; b.style.top = (lane * 18) + 'px';
      b.title = spot.call + ' ' + spot.ref + ', ' + S.describe(S.tuneFields(spot.mode, spot.hz));
      b.addEventListener('click', () => say(S.tune(spot, ctl()).text));
      return b;
    }));
  }
  const views = window.pmrViews || {};
  window.pmrViews = Object.assign({}, views, { closed() { if (views.closed) views.closed(); wfMarks.replaceChildren(); lastKey = 'closed'; } });
  window.pmrMarks = { frame };

  // Spot me (POTA): filled from the radio and the log's call and park, shown in full, sent only on Send
  const SPOT_MODES = ['SSB', 'SSB', 'CW', 'CW', 'AM', 'FM', '', ''];
  let spotBody = null;
  const stored = k => { try { return localStorage.getItem(k) || ''; } catch (e) { return ''; } };
  $('spotme').addEventListener('toggle', () => {
    if (!$('spotme').open) return;
    let st = {}; try { st = JSON.parse(stored('pmr171-log-station') || '{}'); } catch (e) { /* none */ }
    const now = ctl().now ? ctl().now() : null;
    if (!$('spotme-call').value) $('spotme-call').value = st.call || '';
    if (!$('spotme-park').value) $('spotme-park').value = (stored('pmr171-log-activation').split(' ').find(t => /^(?![A-Z0-9]{1,2}FF-)[A-Z0-9]{1,4}-\d{4,5}$/.test(t)) || '');
    if (now) { $('spotme-mhz').value = (now.hz / 1e6).toFixed(4); if (SPOT_MODES[now.mode]) $('spotme-mode').value = SPOT_MODES[now.mode]; }
  });
  $('spotme-form').addEventListener('submit', e => {
    e.preventDefault();
    const got = S.selfSpot({ call: $('spotme-call').value, park: $('spotme-park').value, hz: parseFloat($('spotme-mhz').value) * 1e6,
      mode: $('spotme-mode').value, comment: $('spotme-comment').value });
    spotBody = got.body || null;
    $('spotme-plan').hidden = !spotBody;
    $('spotme-text').textContent = got.text || '';
    $('spotme-note').textContent = got.why || '';
  });
  $('spotme-cancel').addEventListener('click', () => { spotBody = null; $('spotme-plan').hidden = true; $('spotme-note').textContent = 'Nothing was sent.'; });
  $('spotme-go').addEventListener('click', async () => {
    const body = spotBody; spotBody = null; $('spotme-plan').hidden = true;
    if (!body) return;
    $('spotme-note').textContent = 'Sending...';
    $('spotme-note').textContent = (await S.postSpot(window.fetch.bind(window), body)).text;
  });

  // the tune link: shown, refused with its reason, or tuned on the press
  function showLink() {
    link = S.parseLink(location.hash);
    $('tune-link').hidden = !link;
    if (!link) return;
    $('tune-link-text').textContent = link.text + (link.ok ? ' Press Tune to set it; nothing changes until then, and nothing keys.' : '');
    $('tune-link-go').hidden = !link.ok;
  }
  $('tune-link-go').addEventListener('click', () => { $('tune-link-text').textContent = S.tuneLink(link, ctl()).text; });
  window.addEventListener('hashchange', showLink);
  showLink();
})();
