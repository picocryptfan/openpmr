/* The radio line and the audio waterfall of a mode dashboard (docs/app-dashboard.md § 4), for the CW and Pictures
 * dashboards (cw-ui.js, pictures-ui.js). PmrDashLine(p) draws into the ids p-f, p-rmode, p-meter, p-band and p-rline:
 * frequency, mode, signal (or Power and SWR while sending) and band; and into the canvas p-wf, 0 to 3000 Hz of audio
 * drawn by fall.js, as in the Text modes. What the radio hasn't
 * sent yet shows as "-", never made up. */
(function () {
  'use strict';
  const mhz = hz => { const s = String(Math.round(hz)).padStart(7, '0'); return s.slice(0, -6) + '.' + s.slice(-6, -3) + '.' + s.slice(-3); };
  window.PmrDashLine = function (p) {
    const O = window.Oproto, S = window.OprotoSpots, $ = id => document.getElementById(id + '');
    const el = (tag, text) => { const e = document.createElement(tag); e.textContent = text; return e; };
    let session = null, state = null, meters = null, keyed = false;

    const wf = window.PmrFall ? window.PmrFall.audio(p + '-wf', p === 'cwd' ? { size: 1024, speed: 20, fft: 4096 } : {}) : null;   // CW: shorter looks and faster, so the dits show

    const draw = window.PmrLists && window.PmrLists.whenSeen ? window.PmrLists.whenSeen($(p + '-meter'), lineNow) : lineNow;
    function lineNow() {
      const st = state || (session && session.state) || null;
      $(p + '-f').textContent = st ? mhz(st.rx_hz) : '-';
      $(p + '-rmode').textContent = st ? (O.MODES[st.mode] || 'mode ' + st.mode) : '';
      const m = $(p + '-meter');
      m.textContent = '';
      if (keyed) m.append('Power ', el('b', meters ? (meters.fwd_dw / 10).toFixed(1) + ' W' : '-'), ' SWR ', el('b', meters && meters.swr_x100 ? (meters.swr_x100 / 100).toFixed(1) : '-'));
      else m.append('Signal ', el('b', meters ? Math.round(meters.signal_dbm_x10 / 10) + ' dBm' : '-'));
      $(p + '-rline').classList.toggle('sending', keyed);
      $(p + '-band').textContent = st && S ? S.band(st.rx_hz) : '-';
    }

    return {
      draw,
      keyed: () => keyed,
      connected(s) {
        session = s; state = s.state || null; meters = null; keyed = false;
        s.on('state', st => { if (session === s) { state = st; draw(); } })
          .on('meters', m => { if (session === s) { meters = m; draw(); } })
          .on('ptt', f => { if (session === s) { keyed = !!f.on; draw(); } });
        if (wf) wf.connected(s, () => state);
        draw();
      },
      closed() { session = null; keyed = false; draw(); },
    };
  };
})();
