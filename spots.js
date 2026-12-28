/* Spots: POTA and WWFF activators from their public feeds, read with GET and nothing sent but the request (no
 * sign-in, no cookies, no referrer). Each feed is parsed into one shape: { call, ref, hz, mode, time_ms, comment,
 * source }. Filters by band, mode, source and age; the fields a tap tunes to; tune links (#tune=<Hz>&mode=<m>).
 * Tuning goes through the page's own setState (app.js), only with control, and never keys the radio.
 * SOTA is left out: its API's terms need the owner first (docs/reports/spots.md). No outside code. */
(function (root) {
  'use strict';
  const F = root.OprotoFt8 || require('./ft8.js');   // ft8.js: the FT8 and FT4 dial list
  const FEEDS = {
    POTA: 'https://api.pota.app/spot/activator',
    WWFF: 'https://spots.wwff.co/static/spots.json',
  };
  const AUTO_MS = 60000, MIN_MS = 15000;
  // the radio's modes (oproto.js MODES): LSB 0, USB 1, CW 2, CW-R 3, AM 4, FM 5, DIG-L 6, DIG-U 7
  const RADIO = ['LSB', 'USB', 'CW', 'CW-R', 'AM', 'FM', 'DIG-L', 'DIG-U'];
  const M = { LSB: 0, USB: 1, CW: 2, AM: 4, FM: 5, DIGL: 6, DIGU: 7 };
  const BANDS = [['160 m', 1.8e6, 2.0e6], ['80 m', 3.5e6, 4.0e6], ['60 m', 5.25e6, 5.45e6], ['40 m', 7.0e6, 7.3e6],
    ['30 m', 10.1e6, 10.15e6], ['20 m', 14.0e6, 14.35e6], ['17 m', 18.068e6, 18.168e6], ['15 m', 21.0e6, 21.45e6],
    ['12 m', 24.89e6, 24.99e6], ['10 m', 28.0e6, 29.7e6], ['6 m', 50e6, 54e6], ['4 m', 70e6, 71e6], ['2 m', 144e6, 148e6],
    ['1.25 m', 222e6, 225e6], ['70 cm', 420e6, 450e6]];
  // FT8 and FT4 dial frequencies (kHz), ft8.js's one list (WSJT-X's defaults): a spot up to 3 kHz above one tunes to the dial,
  // where the decoder expects it
  const DIALS = { FT8: F.DIALS.filter(d => d[1]).map(d => d[1]), FT4: F.DIALS.filter(d => d[2]).map(d => d[2]) };
  const DATA = ['FT8', 'FT4', 'JS8', 'PSK', 'PSK31', 'PSK63', 'RTTY', 'DATA', 'DIGI', 'DIG', 'OLIVIA', 'MFSK', 'SSTV', 'FSK441', 'MSK144', 'Q65', 'JT65', 'JT9', 'FREEDV', 'VARA', 'PKT'];
  const LIMITS = { min_hz: 100000, max_hz: 999999999 };

  const str = v => (v === undefined || v === null ? '' : String(v)).trim();
  const clip = (s, n) => str(s).slice(0, n);
  function band(hz) { const b = BANDS.find(x => hz >= x[1] && hz <= x[2]); return b ? b[0] : 'other'; }
  // app-hand: a dial move that lands in a ham band the dial isn't in now; out of every band it lands in none
  function entersBand(from, to) { const b = band(to); return b !== 'other' && b !== band(from); }

  // a spot mode's class for the filter: CW, SSB, AM, FM, data or other
  function modeClass(mode) {
    const m = str(mode).toUpperCase();
    if (m === 'CW') return 'CW';
    if (m === 'SSB' || m === 'USB' || m === 'LSB' || m === 'PHONE') return 'SSB';
    if (m === 'AM') return 'AM';
    if (m === 'FM') return 'FM';
    if (DATA.includes(m) || m === 'DIG-U' || m === 'DIG-L') return 'data';
    return 'other';
  }

  // the radio's mode for a spot: SSB by band (LSB below 10 MHz but on 60 m), data as DIG-U (RTTY DIG-L),
  // nothing for a mode the list doesn't know (the radio keeps its mode, only the frequency changes)
  function radioMode(mode, hz) {
    const m = str(mode).toUpperCase().replace('-', '');
    if (m === 'CW') return M.CW;
    if (m === 'CWR') return 3;
    if (m === 'USB') return M.USB;
    if (m === 'LSB') return M.LSB;
    if (m === 'SSB' || m === 'PHONE') return hz < 10e6 && band(hz) !== '60 m' ? M.LSB : M.USB;
    if (m === 'AM') return M.AM;
    if (m === 'FM') return M.FM;
    if (m === 'DIGL' || m === 'RTTY') return M.DIGL;
    if (m === 'DIGU' || modeClass(mode) === 'data') return M.DIGU;
    return null;
  }

  function spotHz(khz) { const n = Number(khz); return Number.isFinite(n) && n > 0 ? Math.round(n * 1000) : 0; }
  function fromPota(list) {
    if (!Array.isArray(list)) return [];
    return list.filter(x => x && !x.invalid).map(x => ({
      call: clip(x.activator, 16), ref: clip(x.reference, 16), hz: spotHz(x.frequency), mode: clip(x.mode, 10).toUpperCase(),
      time_ms: Date.parse(str(x.spotTime).replace(/Z?$/, 'Z')) || 0, comment: clip(x.comments, 120), source: 'POTA',
    })).filter(s => s.call && s.hz);
  }
  function fromWwff(list) {
    if (!Array.isArray(list)) return [];
    return list.filter(x => x).map(x => ({
      call: clip(x.activator, 16), ref: clip(x.reference, 16), hz: spotHz(x.frequency_khz), mode: clip(x.mode, 10).toUpperCase(),
      time_ms: Number(x.spot_time) > 0 ? Number(x.spot_time) * 1000 : 0, comment: clip(x.remarks, 120), source: 'WWFF',
    })).filter(s => s.call && s.hz);
  }
  const PARSE = { POTA: fromPota, WWFF: fromWwff };

  // each source fetched once, GET only; a feed that fails is named and the others still show
  async function fetchAll(fetchFn, sources) {
    const out = [], errors = [];
    await Promise.all((sources || Object.keys(FEEDS)).map(async src => {
      try {
        const r = await fetchFn(FEEDS[src], { method: 'GET', credentials: 'omit', referrerPolicy: 'no-referrer', cache: 'no-store', mode: 'cors' });
        if (!r.ok) throw new Error('HTTP ' + r.status);
        out.push(...PARSE[src](await r.json()));
      } catch (e) { errors.push(src + ': ' + (e && e.message || 'no answer')); }
    }));
    return { spots: out.sort((a, b) => b.time_ms - a.time_ms), errors };
  }

  // by: { band, mode (a class), source, max_age_min }; empty means any
  function filter(spots, by, now_ms) {
    const b = by || {};
    return spots.filter(s => (!b.band || band(s.hz) === b.band) && (!b.mode || modeClass(s.mode) === b.mode)
      && (!b.source || s.source === b.source)
      && (!(b.max_age_min > 0) || (s.time_ms && now_ms - s.time_ms <= b.max_age_min * 60000)));
  }

  // the press refreshes at most every 15 s, the timer once a minute
  function due(last_ms, now_ms, auto) { return !last_ms || now_ms - last_ms >= (auto ? AUTO_MS : MIN_MS); }

  // what a tap sets: rx_hz always, mode when the radio has one for it; FT8 and FT4 near a dial go to the dial
  function tuneFields(mode, hz) {
    const m = str(mode).toUpperCase();
    let rx = hz;
    if (DIALS[m]) { const d = DIALS[m].map(k => Math.round(k * 1000)).find(d => hz >= d && hz <= d + 3000); if (d) rx = d; }
    const f = { rx_hz: rx }, r = radioMode(m, rx);
    if (r !== null) f.mode = r;
    return f;
  }
  function describe(f) { return (f.rx_hz / 1e6).toFixed(f.rx_hz % 1000 ? 4 : 3) + ' MHz' + (f.mode !== undefined ? ' ' + RADIO[f.mode] : ', mode unchanged'); }

  // ctl: { may() true with control, set(fields) the page's setState }. Never PTT.
  function tune(spot, ctl) {
    if (!ctl || !ctl.may()) return { ok: false, text: 'Ask for control first: tuning needs control. Nothing was changed.' };
    const f = tuneFields(spot.mode, spot.hz);
    ctl.set(f);
    return { ok: true, fields: f, text: 'Tuned to ' + describe(f) + ' (receive; transmit still passes the radio\'s TX check).' };
  }

  // #tune=<Hz>&mode=<m>: null with no tune key; otherwise ok with the fields, or the reason it's refused
  function parseLink(hash) {
    const h = str(hash).replace(/^#/, '');
    if (!h) return null;
    const p = {};
    for (const kv of h.split('&')) { const i = kv.indexOf('='); if (i > 0) p[kv.slice(0, i)] = kv.slice(i + 1); }
    if (!('tune' in p)) return null;
    let raw = p.tune, mode = p.mode;
    try { raw = decodeURIComponent(raw); if (mode !== undefined) mode = decodeURIComponent(mode); } catch (e) { return { ok: false, text: 'The tune link is not readable.' }; }
    const show = s => clip(s, 20).replace(/[^\x20-\x7e]/g, '?');
    if (!/^\d{1,10}$/.test(raw)) return { ok: false, text: 'The tune link\'s frequency "' + show(raw) + '" is not a whole number of Hz.' };
    const hz = Number(raw);
    if (hz < LIMITS.min_hz || hz > LIMITS.max_hz) return { ok: false, text: 'The tune link\'s frequency ' + hz + ' Hz is outside 100 kHz to 1 GHz.' };
    if (mode !== undefined && mode !== '') {
      if (!/^[A-Za-z0-9-]{1,8}$/.test(mode)) return { ok: false, text: 'The tune link\'s mode "' + show(mode) + '" is not a mode.' };
      const up = mode.toUpperCase(), r = RADIO.indexOf(up) >= 0 ? RADIO.indexOf(up) : radioMode(up, hz);
      if (r === null) return { ok: false, text: 'The tune link\'s mode "' + show(mode) + '" is not one the radio or a spot list knows.' };
      const f = { rx_hz: hz, mode: r };
      return { ok: true, fields: f, text: 'Tune link: ' + describe(f) + '.' };
    }
    const f = { rx_hz: hz };
    return { ok: true, fields: f, text: 'Tune link: ' + describe(f) + '.' };
  }
  function tuneLink(link, ctl) {
    if (!link || !link.ok) return { ok: false, text: link ? link.text : 'No tune link.' };
    if (!ctl || !ctl.may()) return { ok: false, text: 'Ask for control first: tuning needs control. Nothing was changed.' };
    ctl.set(Object.assign({}, link.fields));
    return { ok: true, fields: link.fields, text: 'Tuned to ' + describe(link.fields) + '.' };
  }

  // --- self-spot, POTA only: the request pota.app's own spot form sends (its SpotForm posts this JSON to
  // api.pota.app/spot), built here and sent only by spots-ui.js on the operator's press after the text is shown.
  // api.pota.app answers a preflight from another origin with Access-Control-Allow-Origin * and POST allowed.
  const SPOT_URL = 'https://api.pota.app/spot';
  const CALL = /^(?=.*[0-9])[A-Z0-9/]{3,15}$/, PARK = /^(?![A-Z0-9]{1,2}FF-)[A-Z0-9]{1,4}-\d{4,5}$/;   // not WWFF's KFF-1234
  // { call, park, hz, mode, comment } -> { body, text } or { why }
  function selfSpot(f) {
    const call = str(f.call).trim().toUpperCase(), park = str(f.park).trim().toUpperCase(), mode = str(f.mode).trim().toUpperCase();
    const hz = Math.round(Number(f.hz) || 0), comments = clip(str(f.comment).replace(/[\u0000-\u001f]/g, ' ').trim(), 80);
    if (!CALL.test(call)) return { why: 'Type your call.' };
    if (!PARK.test(park)) return { why: 'Type the park as POTA writes it, such as US-0001.' };
    if (!(hz >= LIMITS.min_hz && hz <= LIMITS.max_hz)) return { why: 'The frequency is missing or out of range.' };
    if (!/^[A-Z0-9-]{1,8}$/.test(mode)) return { why: 'Type the mode, such as SSB, CW or FT8.' };
    const khz = (hz / 1000).toFixed(1).replace(/\.0$/, '');
    const body = { activator: call, spotter: call, frequency: khz, reference: park, mode, source: 'Web', comments };
    return { body, text: 'Goes to api.pota.app, shown on POTA\'s public spot list: ' + call + ' at ' + park + ', ' + khz + ' kHz ' + mode
      + (comments ? ', "' + comments + '"' : '') + '. Nothing else is sent: no sign-in, no cookies.' };
  }
  // one POST; -> { ok, text }
  async function postSpot(fetchFn, body) {
    try {
      const r = await fetchFn(SPOT_URL, { method: 'POST', credentials: 'omit', referrerPolicy: 'no-referrer', cache: 'no-store',
        headers: { 'Content-Type': 'application/json' }, body: JSON.stringify(body) });
      if (r.ok) return { ok: true, text: 'Spotted ' + body.activator + ' at ' + body.reference + ', ' + body.frequency + ' kHz ' + body.mode + '.' };
      let why = ''; try { why = clip(await r.text(), 200); } catch (e) { /* no body */ }
      return { ok: false, text: 'POTA refused the spot (' + r.status + ')' + (why ? ': ' + why : '.') };
    } catch (e) { return { ok: false, text: 'Not sent: ' + (e.message || 'no network') + '.' }; }
  }

  // --- markers on the waterfall: spots inside the span -> { marks: [{ spot, x, lane }], hidden }, x as a fraction of
  // the width. A label that would overlap the one before it goes a lane down, up to `lanes`; the rest are counted in
  // hidden. Run only when the span, the width or the list changes, not per frame.
  function marks(spots, centre_hz, span_hz, width_px, lanes) {
    const out = [], ends = [], most = lanes || 3, lo = centre_hz - span_hz / 2;
    let hidden = 0;
    if (!(span_hz > 0) || !(width_px > 0)) return { marks: out, hidden };
    for (const s of spots.filter(x => x.hz >= lo && x.hz <= lo + span_hz).sort((a, b) => a.hz - b.hz)) {
      const x = (s.hz - lo) / span_hz, px = x * width_px, half = (s.call.length * 7 + 8) / 2;
      let lane = ends.findIndex(e => px - half >= e);
      if (lane < 0) lane = ends.length < most ? ends.length : -1;
      if (lane < 0) { hidden++; continue; }
      ends[lane] = px + half + 2;
      out.push({ spot: s, x, lane });
    }
    return { marks: out, hidden };
  }

  const api = { marks, SPOT_URL, selfSpot, postSpot, FEEDS, AUTO_MS, MIN_MS, BANDS, RADIO, band, entersBand, modeClass, radioMode, fromPota, fromWwff, fetchAll, filter, due,
    tuneFields, describe, tune, parseLink, tuneLink };
  root.OprotoSpots = api;
  if (typeof module !== 'undefined' && module.exports) module.exports = api;
})(typeof window !== 'undefined' ? window : globalThis);
