/* GPS over the open protocol (GPS 0x99 on stream 6 in docs/protocol.md): one frame made into the lines the GPS panel
 * shows. The position is kept apart, for the panel to show only when the user opens it. No outside code. */
(function (root) {
  'use strict';
  const F = { POS: 0x01, ALT: 0x02, SPEED: 0x04, COURSE: 0x08, DATE: 0x10, TIME: 0x20 };
  // GGA's fix quality, by number
  const FIXES = ['No fix', 'GPS', 'DGPS', 'PPS', 'RTK', 'Float RTK', 'Estimated', 'Manual', 'Simulated'];
  const two = n => String(n).padStart(2, '0');
  const text = g => (typeof g === 'string' ? g : String.fromCharCode.apply(null, Array.from(g || []))).replace(/\0+$/, '');

  function utc(f) {
    if (!(f.flags & F.TIME)) return '';
    const s = Math.floor(f.utc_ms / 1000);
    const t = two(Math.floor(s / 3600)) + ':' + two(Math.floor(s / 60) % 60) + ':' + two(s % 60);
    return ((f.flags & F.DATE) ? f.year + '-' + two(f.month) + '-' + two(f.day) + ' ' : '') + t + ' UTC';
  }
  function deg(v, pos, neg) { return (Math.abs(v) / 1e7).toFixed(5) + '° ' + (v < 0 ? neg : pos); }

  // the panel's lines from one GPS frame (as decodePayload gives it)
  function summary(f) {
    const fixed = f.fix > 0, U = root.PmrLists || { high: m => m + ' m', fast: v => v.toFixed(1) + ' km/h' };   // the units of the page
    const out = {
      fix: fixed ? (FIXES[f.fix] || 'Fix ' + f.fix) : 'No fix',
      sats: f.sats,
      grid: fixed && (f.flags & F.POS) ? text(f.grid) : '',
      utc: utc(f),
      position: null,
    };
    if (fixed && (f.flags & F.POS)) {
      out.position = [['Latitude', deg(f.lat_e7, 'N', 'S')], ['Longitude', deg(f.lon_e7, 'E', 'W')]];
      if (f.flags & F.ALT) out.position.push(['Altitude', U.high((f.alt_dm / 10).toFixed(1))]);
      if (f.flags & F.SPEED) out.position.push(['Speed', U.fast(f.speed_dkmh / 10)]);
      if (f.flags & F.COURSE) out.position.push(['Course', (f.course_dd / 10).toFixed(1) + '°']);
    }
    return out;
  }

  const api = { F, FIXES, summary };
  if (typeof module !== 'undefined' && module.exports) module.exports = api;
  else root.OprotoGps = api;
})(typeof window !== 'undefined' ? window : globalThis);
