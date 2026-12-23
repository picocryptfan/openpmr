/* The radio line and the audio waterfall of a mode dashboard (docs/app-dashboard.md § 4), for the CW and Pictures
 * dashboards (cw-ui.js, pictures-ui.js). PmrDashLine(p) draws into the ids p-f, p-rmode, p-meter, p-band and p-rline:
 * frequency, mode, signal (or Power and SWR while sending) and band; and into the canvas p-wf, 0 to 3000 Hz of audio
 * cut from the radio's spectrum frame around the dial, as text-ui.js does for the Text modes. What the radio hasn't
 * sent yet shows as "-", never made up. */
(function () {
  'use strict';
  const WF_HZ = 3000;
  const mhz = hz => { const s = String(Math.round(hz)).padStart(7, '0'); return s.slice(0, -6) + '.' + s.slice(-6, -3) + '.' + s.slice(-3); };
  const css = n => getComputedStyle(document.documentElement).getPropertyValue(n).trim();
  const rgb = h => { const n = parseInt((h || '#000000').replace('#', '').slice(0, 6), 16) || 0; return [n >> 16, (n >> 8) & 255, n & 255]; };
  window.PmrDashLine = function (p) {
    const O = window.Oproto, S = window.OprotoSpots, $ = id => document.getElementById(id + '');
    const el = (tag, text) => { const e = document.createElement(tag); e.textContent = text; return e; };
    let session = null, state = null, meters = null, keyed = false, colours = null;

    function draw() {
      const st = state || (session && session.state) || null;
      $(p + '-f').textContent = st ? mhz(st.rx_hz) : '-';
      $(p + '-rmode').textContent = st ? ((O.RADIO_MODES || [])[st.mode] || 'mode ' + st.mode) : '';
      const m = $(p + '-meter');
      m.textContent = '';
      if (keyed) m.append('Power ', el('b', meters ? (meters.fwd_dw / 10).toFixed(1) + ' W' : '-'), ' SWR ', el('b', meters && meters.swr_x100 ? (meters.swr_x100 / 100).toFixed(1) : '-'));
      else m.append('Signal ', el('b', meters ? Math.round(meters.signal_dbm_x10 / 10) + ' dBm' : '-'));
      $(p + '-rline').classList.toggle('sending', keyed);
      $(p + '-band').textContent = st && S ? S.band(st.rx_hz) : '-';
    }

    function wfRow(f) {
      const cv = $(p + '-wf'), st = state || (session && session.state);
      if (!st || !cv.clientWidth || !cv.clientHeight || !f.points || !f.points.length) return;   // hidden, or nothing to cut from
      const ctx = cv.getContext('2d');
      if (cv.width !== cv.clientWidth || cv.height !== cv.clientHeight) { cv.width = cv.clientWidth; cv.height = cv.clientHeight; colours = null; }
      if (!colours) colours = [rgb(css('--paper')), rgb(css('--trace'))];
      const w = cv.width, h = cv.height, n = f.points.length, lo = f.centre_hz - f.span_hz / 2, lsb = st.mode === 0;
      const at = x => { const rf = st.rx_hz + (lsb ? -1 : 1) * x * WF_HZ / w, i = Math.floor((rf - lo) * n / f.span_hz); return i >= 0 && i < n ? f.points[i] : null; };
      const vals = []; for (let x = 0; x < w; x++) vals.push(at(x));
      const got = vals.filter(v => v !== null).sort((a, b) => a - b);
      const base = got.length ? got[Math.floor(got.length / 4)] : 0, top = got.length ? Math.max(base + 1, got[got.length - 1]) : 1;
      if (h > 1) ctx.drawImage(cv, 0, 0, w, h - 1, 0, 1, w, h - 1);
      const img = ctx.createImageData(w, 1), [a, b] = colours;
      vals.forEach((v, x) => {
        const k = v === null ? 0 : Math.max(0, Math.min(1, (v - base) / (top - base)));
        for (let c = 0; c < 3; c++) img.data[x * 4 + c] = Math.round(a[c] + (b[c] - a[c]) * k);
        img.data[x * 4 + 3] = 255;
      });
      ctx.putImageData(img, 0, 0);
    }

    return {
      draw, wfRow,
      keyed: () => keyed,
      connected(s) {
        session = s; state = s.state || null; meters = null; keyed = false;
        s.on('state', st => { if (session === s) { state = st; draw(); } })
          .on('meters', m => { if (session === s) { meters = m; draw(); } })
          .on('ptt', f => { if (session === s) { keyed = !!f.on; draw(); } })
          .on('spectrum', f => { if (session === s) wfRow(f); });
        draw();
      },
      closed() { session = null; keyed = false; draw(); },
    };
  };
})();
