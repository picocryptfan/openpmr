/* The SWR sweep view (Radio › SWR sweep): the radio's own sweep of the band it is on, drawn point by point (one key starts
 * it, the same key stops it: sweep.js Run), or one from a CSV file; its SWR or return loss curve with the lowest point and
 * the 2:1 band marked, saved sweeps drawn over it to compare antennas, and a CSV download. Made-up data only in the demo. */
(function () {
  const S = window.Sweep;
  const $ = id => document.getElementById(id);
  const st = S.store((() => { try { return window.localStorage; } catch (e) { return null; } })());
  let cur = null, run = null, session = null, seen = '', at = 0;
  const compare = new Set();
  const say = t => { $('sweep-note').textContent = t; };
  const css = name => getComputedStyle(document.documentElement).getPropertyValue(name).trim();
  const OVER = ['--ok', '--tx', '--tune', '--muted'];   // compared sweeps' colours, in turn
  const label = s => (s.madeUp ? 'Made up, not read from a radio: ' : '') + (s.name || 'Not named');
  const when = at => at ? new Date(at).toISOString().slice(0, 16).replace('T', ' ') + ' UTC' : 'time not known';

  function draw() {
    const cv = $('sweep-plot'), g = cv.getContext('2d'), W = cv.width, H = cv.height;
    const kind = $('sweep-kind').value, L = 56, R = 12, T = 12, B = 34;
    g.clearRect(0, 0, W, H);
    const shown = [];
    st.list().forEach((s, i) => { if (compare.has(s.id)) shown.push({ s, colour: css(OVER[i % OVER.length]), dash: [6, 4] }); });
    if (cur) shown.push({ s: cur, colour: css('--trace'), dash: [] });
    g.font = '12px ' + css('--sans'); g.fillStyle = css('--muted'); g.strokeStyle = css('--grid'); g.lineWidth = 1;
    if (!shown.length) { g.fillText('No sweep yet.', L, H / 2); return; }
    const lo = Math.min(...shown.map(x => x.s.span ? x.s.span[0] : x.s.points[0].hz)), hi = Math.max(...shown.map(x => x.s.span ? x.s.span[1] : x.s.points[x.s.points.length - 1].hz));
    const top = kind === 'rl' ? 40 : 10, bot = kind === 'rl' ? 0 : 1;
    const X = hz => L + (W - L - R) * (hi > lo ? (hz - lo) / (hi - lo) : 0.5);
    const Y = v => { const c = Math.max(bot, Math.min(top, v)); return kind === 'rl' ? T + (H - T - B) * (c / top) : T + (H - T - B) * (1 - Math.log10(c)); }; // SWR 1 to 10 on a log scale: 1 to 3 takes nearly half the height
    // grid and limits: SWR 1.5 and 2.0, or their return losses 14.0 and 9.5 dB
    const ticks = kind === 'rl' ? [0, 10, 20, 30, 40] : [1, 1.5, 2, 3, 5, 10];
    for (const t of ticks) { g.beginPath(); g.moveTo(L, Y(t)); g.lineTo(W - R, Y(t)); g.stroke(); g.fillText(kind === 'rl' ? t + ' dB' : String(t), 4, Y(t) + 4); }
    for (const f of [0, 0.5, 1]) { const hz = lo + (hi - lo) * f; g.fillText(S.mhz(Math.round(hz)) + ' MHz', Math.min(X(hz), W - R - 80) - (f === 0.5 ? 40 : 0), H - 12); }
    g.strokeStyle = css('--muted'); g.setLineDash([2, 3]);
    for (const s of [S.LIMIT_15_1, S.LIMIT_2_1]) { const v = kind === 'rl' ? S.returnLoss(s).db : s / 100; g.beginPath(); g.moveTo(L, Y(v)); g.lineTo(W - R, Y(v)); g.stroke(); }
    g.setLineDash([]);
    const r = cur ? S.calc(cur) : null;
    if (r && r.known && r.band21.found) { g.fillStyle = css('--pass'); g.fillRect(X(r.band21.lo.hz), T, Math.max(1, X(r.band21.hi.hz) - X(r.band21.lo.hz)), H - T - B); }
    for (const x of shown) {
      g.strokeStyle = x.colour; g.lineWidth = 2; g.setLineDash(x.dash);
      for (const run of S.runs(x.s, kind)) {
        g.beginPath(); run.forEach(([hz, v], i) => (i ? g.lineTo(X(hz), Y(v)) : g.moveTo(X(hz), Y(v)))); g.stroke();
        if (run.length === 1) { g.fillStyle = x.colour; g.fillRect(X(run[0][0]) - 2, Y(run[0][1]) - 2, 4, 4); }
      }
    }
    g.setLineDash([]);
    if (r && r.known) {
      const v = kind === 'rl' ? (r.best.rl.db === null ? 0 : r.best.rl.db) : r.best.swr === Infinity ? top : r.best.swr / 100;
      g.fillStyle = css('--ink'); g.beginPath(); g.arc(X(r.best.hz), Y(v), 4, 0, 2 * Math.PI); g.fill();
      g.fillText('Lowest ' + S.swrText(r.best.swr), Math.min(X(r.best.hz) + 6, W - R - 90), Math.max(Y(v) - 8, T + 10));
    }
  }

  function sum() {
    const r = cur ? S.calc(cur) : null, put = (id, t) => { $(id).textContent = t; };
    $('sweep-save').disabled = $('sweep-csv').disabled = !cur || cur.points.length < S.POINTS_MIN || (!!run && run.runs());
    if (!cur) { for (const id of ['sweep-what', 'sweep-low', 'sweep-rl', 'sweep-b21', 'sweep-b15', 'sweep-unread']) put(id, '-'); return; }
    put('sweep-what', label(cur) + ', ' + when(cur.at) + ', ' + cur.points.length + ' points');
    if (!r.known) { put('sweep-low', r.why); for (const id of ['sweep-rl', 'sweep-b21', 'sweep-b15']) put(id, '-'); put('sweep-unread', String(r.unread)); return; }
    put('sweep-low', S.swrText(r.best.swr) + ' at ' + S.mhz(r.best.hz) + ' MHz');
    put('sweep-rl', S.rlText(r.best.rl));
    put('sweep-b21', S.bandText(r.band21));
    put('sweep-b15', S.bandText(r.band15));
    put('sweep-unread', r.unread ? r.unread + ' (gaps in the curve: not filled in)' : 'none');
  }

  function download(s) {
    const a = document.createElement('a');
    a.href = URL.createObjectURL(new Blob([S.toCsv(s)], { type: 'text/csv' })); a.download = S.csvName(s); a.click();
    setTimeout(() => URL.revokeObjectURL(a.href), 10000);
  }

  function saved() {
    const ul = $('sweep-saved'), list = st.list();
    ul.textContent = '';
    if (!list.length) { const li = document.createElement('li'); li.className = 'hint'; li.textContent = 'No saved sweeps yet.'; ul.appendChild(li); }
    list.forEach((s, i) => {
      const li = document.createElement('li'), box = document.createElement('input'), lab = document.createElement('label');
      box.type = 'checkbox'; box.checked = compare.has(s.id);
      box.addEventListener('change', () => { if (box.checked) compare.add(s.id); else compare.delete(s.id); draw(); });
      const sw = document.createElement('span'); sw.className = 'sweep-swatch'; sw.style.borderColor = css(OVER[i % OVER.length]);
      lab.append(box, sw, ' ' + label(s) + ', ' + when(s.at));
      li.appendChild(lab);
      for (const [text, fn] of [['Show', () => { cur = s; $('sweep-name').value = s.name || ''; show(); }], ['Download CSV', () => download(s)],
        ['Delete', () => { st.remove(s.id); compare.delete(s.id); saved(); draw(); say('Deleted ' + (s.name || 'the sweep') + '.'); }]]) {
        const b = document.createElement('button'); b.type = 'button'; b.textContent = text; if (text === 'Download CSV') b.className = 'saves'; b.addEventListener('click', fn); li.appendChild(b);
      }
      ul.appendChild(li);
    });
  }
  function show() { sum(); draw(); }

  $('sweep-file').addEventListener('change', e => {
    const f = e.target.files && e.target.files[0];
    if (!f) return;
    f.text().then(text => {
      const got = S.parseCsv(text, f.name.replace(/\.[^.]*$/, ''), f.lastModified);
      if (got.error) { say(f.name + ': ' + got.error); return; }
      cur = got.sweep; $('sweep-name').value = cur.name; say(''); show();
    }, () => say('The browser could not read ' + f.name + '.'));
    e.target.value = '';
  });
  $('sweep-demo').addEventListener('click', () => { cur = S.standIn(Date.now()); $('sweep-name').value = ''; say('This stand-in sweep is made up, to show how a sweep looks.'); show(); });
  $('sweep-kind').addEventListener('change', draw);
  $('sweep-save').addEventListener('click', () => {
    if (!cur) return;
    const name = $('sweep-name').value.trim() || cur.name;
    const got = st.save(Object.assign({}, cur, { name }));
    say(got.error || 'Saved as ' + (name || 'a sweep with no name') + '. Tick it under Saved sweeps to compare it with another.');
    saved(); draw();
  });
  $('sweep-csv').addEventListener('click', () => { if (cur) download(Object.assign({}, cur, { name: $('sweep-name').value.trim() || cur.name })); });

  // the radio's own sweep
  const demo = () => !!(session && session.t && session.t.radio && session.t.radio.demo);
  function key() {
    const can = !!run && run.can(), busy = !!run && run.busy();
    $('sweep-go').textContent = busy ? 'Stop' : 'Sweep this band';
    $('sweep-go').disabled = !can && !busy;
    $('sweep-demo').hidden = !demo();
    $('sweep-how').textContent = !run ? 'Connect the radio to sweep.' : can ? ''
      : session.t && session.t.far ? 'A sweep transmits: start it at the radio or its own computer.' : 'Sweeping from here needs a newer firmware.';
  }
  // a new sweep takes the chart; one just ended stays there, and a saved or opened one until the next begins
  function news() {
    const id = run.st ? run.st.id + (run.runs() ? ' runs' : '') : '';
    if (run.st && run.st.run && (run.runs() || seen === run.st.id + ' runs' || !cur || cur.span)) {
      if (id !== seen && run.runs()) { at = Date.now(); $('sweep-name').value = ''; }
      cur = run.sweep(at, demo());
    }
    seen = id;
    key(); show();
  }
  $('sweep-go').addEventListener('keydown', e => { if (e.repeat) e.preventDefault(); });   // a held Enter presses it once
  $('sweep-go').addEventListener('click', () => { if (run) { run.press(); key(); } });
  const leave = () => { if (run) run.leave(); };
  window.addEventListener('pagehide', leave, true);   // before the page closes its session (app.js)
  document.addEventListener('visibilitychange', () => { if (document.hidden) leave(); });
  const views = window.pmrViews || {};
  window.pmrViews = Object.assign({}, views, {
    connected(s) {
      const r = views.connected && views.connected(s);
      session = s; seen = '';
      run = new S.Run(s, { hub: window.pmrTxStop, say, change: news });
      window.pmrTxStop.source('sweep', () => run !== null && run.stop());   // the one stop, and Esc
      s.on('sweep', f => { if (run && session === s) run.frame(f, s.sweepSeq); });
      s.on('error', f => { if (run && session === s) run.error(f); });
      if (s.sweep) run.frame(s.sweep, -1);   // told before this page listened
      key();
      return r;
    },
    closed() {
      if (views.closed) views.closed();
      if (run && run.busy()) say('The link was lost: the radio ends the sweep.');
      if (run) run.closed();
      run = session = null; window.pmrTxStop.report('sweep', false); key(); show();
    },
  });
  key(); saved(); show();
})();
