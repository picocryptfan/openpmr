/* The looks: one table of named colours, Dark or Light by four colours. A new look is a new row here and nothing else; test/look.test.js checks every
 * row for the same names, for 4.5 to 1 between text and what it stands on, for a waterfall that gets steadily lighter
 * or darker (so it reads without colour), and for red and the look's own accent staying far apart.
 *   page  the page's colours, by their CSS names (--ink, --sheet ...; key is the transmit key at rest); frame: the names that differ in the dark frame
 *   fall  the spectrum and the waterfall: ground, grid, words, trace, under (below the trace), peak, pass, tune, and
 *         ramp, the waterfall's colours from nothing heard (0) to the strongest (1), mixed in OKLab by fall.js
 * Red (alarm) is for sending and for distress, in every look, and never the only sign: the words say it too.
 * Day and night are the dashboard's. Trim is the radio's own screen: firmware/mainview/mainview.h lines 46 to 48 (black
 * 0a0a09, strip 1b1a16, panel 141310, letters eeebe2, dim 97938a, faint 34322d, amber ffb43c, dark amber 6e4b14, ink on
 * amber 1a1206, red ff7b6b) and line 62 (green 5fd35f, yellow ffd83a); the waterfall and the grey under the trace are
 * mainview.c lines 10 to 14. */
(function (root) {
  'use strict';
  const LOOKS = {
    day: {
      name: 'Blue, light', scheme: 'light',
      page: { frame: '#12262D', sheet: '#F4F6F6', field: '#FFFFFF', tray: '#D9DEE0', wash: '#E6EAEB', ink: '#0E1518', ink2: '#3C484E', off: '#566167',
        rule: '#B4BDC1', edge: '#7A868C', fill: '#0E1518', 'on-fill': '#FFFFFF', key: '#0E1518', 'on-key': '#FFFFFF', 'key-edge': '#0E1518', alarm: '#C1001F', 'alarm-ink': '#C1001F', caution: '#FFB400', 'caution-ink': '#7A4B00',
        info: '#0A5A9C', live: '#00693A' },
      frame: { ink: '#EEF3F4', ink2: '#A9B8BD', off: '#83949A', rule: '#2B434B', edge: '#12262D', fill: '#F4F6F6', 'on-fill': '#0E1518' },
      fall: { ground: '#FFFFFF', grid: '#0E151817', words: '#3C484E', trace: '#0A5A9C', under: '#0A5A9C', peak: '#5E9CCB', pass: '#0A5A9C', tune: '#0E1518',
        ramp: [[0, '#FFFFFF'], [0.1, '#EAF2F7'], [0.24, '#BAD5E9'], [0.42, '#7AAFD6'], [0.6, '#3884BD'], [0.8, '#0F4F88'], [1, '#04203F']] },
    },
    night: {
      name: 'Blue, dark', scheme: 'dark',
      page: { frame: '#0A1417', sheet: '#141C1F', field: '#1E292D', tray: '#0F1A1D', wash: '#1A2428', ink: '#D3DADB', ink2: '#93A1A6', off: '#86959C',
        rule: '#2D3A3F', edge: '#64757C', fill: '#A3B0B4', 'on-fill': '#0C1214', key: '#A3B0B4', 'on-key': '#0C1214', 'key-edge': '#A3B0B4', alarm: '#CC1B2B', 'alarm-ink': '#FF7A7F', caution: '#F0AA1E', 'caution-ink': '#F0AA1E',
        info: '#6DB2E8', live: '#4CC38A' },
      frame: { ink: '#C6CFD1', ink2: '#8B999E', off: '#7A888D', rule: '#22333A', edge: '#22333A', fill: '#93A1A5', 'on-fill': '#0A1417' },
      fall: { ground: '#05090B', grid: '#D3DADB14', words: '#93A1A6', trace: '#8CC6F2', under: '#2F7DB8', peak: '#4F86AE', pass: '#6DB2E8', tune: '#E8F1F5',
        ramp: [[0, '#05090B'], [0.1, '#081521'], [0.24, '#0E2F4E'], [0.42, '#1A5B92'], [0.6, '#3E92CE'], [0.8, '#97CDF3'], [1, '#F4FAFF']] },
    },
    trim: {
      name: 'Orange, dark', scheme: 'dark',
      page: { frame: '#0A0A09', sheet: '#0A0A09', field: '#141310', tray: '#1B1A16', wash: '#141310', ink: '#EEEBE2', ink2: '#A39F95', off: '#8F8B82',
        rule: '#34322D', edge: '#6E4B14', fill: '#FFB43C', 'on-fill': '#1A1206', key: '#141310', 'on-key': '#FFB43C', 'key-edge': '#FFB43C', alarm: '#C8102E', 'alarm-ink': '#FF7B6B', caution: '#FFD83A', 'caution-ink': '#FFD83A',
        info: '#FFB43C', live: '#5FD35F' },
      frame: { ink: '#EEEBE2', ink2: '#97938A', off: '#8F8B82', rule: '#34322D', edge: '#6E4B14', fill: '#FFB43C', 'on-fill': '#1A1206' },
      fall: { ground: '#000000', grid: '#EEEBE214', words: '#97938A', trace: '#EEEBE2', under: '#EEEBE2', peak: '#97938A', pass: '#FFB43C', tune: '#FFB43C',
        ramp: [[0, '#000000'], [0.1, '#130A03'], [0.24, '#3A1E08'], [0.42, '#784310'], [0.6, '#BE701C'], [0.8, '#FFB43C'], [1, '#FFF2D2']] },
    },
  };
  // The other rows. A light colour keeps the day's alarm and caution, a dark one the night's.
  const row = (from, name, page, frame, fall) => ({ name, scheme: from.scheme, page: Object.assign({}, from.page, page), frame: Object.assign({}, from.frame, frame), fall: Object.assign({}, from.fall, fall) });
  LOOKS['day-orange'] = row(LOOKS.day, 'Orange, light',
    { frame: '#2A2118', sheet: '#F8F6F1', field: '#FFFFFF', tray: '#E6E0D6', wash: '#EEEAE1', ink: '#1A1612', ink2: '#4C443A', off: '#625A4F', rule: '#CBC2B4', edge: '#A9874F',
      fill: '#8F4C06', key: '#FFFFFF', 'on-key': '#8F4C06', 'key-edge': '#8F4C06', info: '#8F4C06' },
    { ink: '#F6F1E8', ink2: '#C2B6A5', off: '#A19684', rule: '#453A2D', edge: '#5F4A2C', fill: '#FFB43C', 'on-fill': '#1A1206' },
    { grid: '#1A161217', words: '#4C443A', trace: '#8F4C06', under: '#8F4C06', peak: '#C08A4C', pass: '#8F4C06', tune: '#1A1612',
      ramp: [[0, '#FFFFFF'], [0.1, '#FBF1E3'], [0.24, '#F3D3A4'], [0.42, '#E2A354'], [0.6, '#BE701C'], [0.8, '#784310'], [1, '#2C1604']] });
  LOOKS['day-grey'] = row(LOOKS.day, 'Grey, light',
    { frame: '#232323', sheet: '#F6F6F6', tray: '#DEDEDE', wash: '#EAEAEA', ink: '#141414', ink2: '#454545', off: '#5E5E5E', rule: '#BDBDBD', edge: '#848484', fill: '#141414', key: '#141414', 'key-edge': '#141414', info: '#333333' },
    { ink: '#F2F2F2', ink2: '#B8B8B8', off: '#949494', rule: '#414141', edge: '#232323', fill: '#F6F6F6', 'on-fill': '#141414' },
    { grid: '#14141417', words: '#454545', trace: '#333333', under: '#333333', peak: '#848484', pass: '#333333', tune: '#141414',
      ramp: [[0, '#FFFFFF'], [0.1, '#F1F1F1'], [0.24, '#D2D2D2'], [0.42, '#A6A6A6'], [0.6, '#757575'], [0.8, '#414141'], [1, '#141414']] });
  LOOKS['night-grey'] = row(LOOKS.night, 'Grey, dark',
    { frame: '#101010', sheet: '#181818', field: '#232323', tray: '#141414', wash: '#1E1E1E', ink: '#DCDCDC', ink2: '#A2A2A2', off: '#949494', rule: '#363636', edge: '#6E6E6E', fill: '#B4B4B4', 'on-fill': '#101010',
      key: '#B4B4B4', 'on-key': '#101010', 'key-edge': '#B4B4B4', info: '#CCCCCC' },
    { ink: '#CCCCCC', ink2: '#9A9A9A', off: '#868686', rule: '#2E2E2E', edge: '#2E2E2E', fill: '#A6A6A6', 'on-fill': '#101010' },
    { ground: '#060606', grid: '#DCDCDC14', words: '#A2A2A2', trace: '#DCDCDC', under: '#8A8A8A', peak: '#7E7E7E', pass: '#CCCCCC', tune: '#F2F2F2',
      ramp: [[0, '#060606'], [0.1, '#121212'], [0.24, '#303030'], [0.42, '#5C5C5C'], [0.6, '#8E8E8E'], [0.8, '#C6C6C6'], [1, '#FAFAFA']] });
  // Grey and orange: grey, with orange for what is chosen, the key and the tuning line only, as on the radio
  LOOKS['day-grey-orange'] = row(LOOKS['day-grey'], 'Grey and orange, light', { fill: '#8F4C06', key: '#FFFFFF', 'on-key': '#8F4C06', 'key-edge': '#8F4C06' }, { fill: '#FFB43C', 'on-fill': '#1A1206' }, { pass: '#8F4C06', tune: '#8F4C06' });
  LOOKS['night-grey-orange'] = row(LOOKS['night-grey'], 'Grey and orange, dark', { fill: '#FFB43C', 'on-fill': '#1A1206', key: '#181818', 'on-key': '#FFB43C', 'key-edge': '#FFB43C' }, { fill: '#FFB43C', 'on-fill': '#1A1206' }, { pass: '#FFB43C', tune: '#FFB43C' });
  // The two choices, by the radio's own names (its rows Screen and Colours). data-look on the root is day or night, the
  // words Dashboard uses for the pages it holds, so the page follows it there; data-colour is always the person's.
  const COLOURS = [['blue', 'Blue'], ['orange', 'Orange'], ['grey', 'Grey'], ['grey-orange', 'Grey and orange']];
  const idOf = (look, colour) => { const d = look === 'day' ? 'day' : 'night'; return !colour || colour === 'blue' ? d : d === 'night' && colour === 'orange' ? 'trim' : d + '-' + colour; };
  const where = id => { for (const d of ['day', 'night']) for (const [c] of COLOURS) if (idOf(d, c) === id) return [d, c]; return null; };
  const at = id => { const [d, c] = where(id); return ':root[data-look=' + d + ']' + (c === 'blue' ? '' : '[data-colour=' + c + ']'); };
  // The table as a style sheet: :root[data-look=night][data-colour=grey] { --ink: ...; }, and the frame's own names under
  // .frame. A page that holds this one may set the same names on the root itself: they win over Blue's, not over a
  // colour the person picked.
  const css = () => Object.entries(LOOKS).map(([id, l]) => {
    const own = where(id)[1] === 'blue' ? '' : ' !important', vars = o => Object.entries(o).map(([k, v]) => '--' + k + ':' + v + own).join('; ');
    return at(id) + ' { color-scheme:' + l.scheme + '; ' + vars(l.page) + '; }\n' + at(id) + (own ? '' : ':not([data-held])') + ' .frame { ' + vars(l.frame) + '; }';
  }).join('\n');

  // --- the page: which look it wears. Loaded in the head, so nothing is drawn in another look first ------------
  // A value of data-look this file didn't put there is the holding page's, and is followed from then on.
  function wear(doc, win) {
    const el = doc.documentElement, dark = win.matchMedia ? win.matchMedia('(prefers-color-scheme: dark)') : { matches: true };
    const kept = (k, all, no) => { try { const v = win.localStorage.getItem(k); return all.includes(v) ? v : no; } catch (e) { return no; } };
    const keep = (k, v) => { try { win.localStorage.setItem(k, v); } catch (e) { /* storage off */ } };
    const THEMES = ['auto', 'light', 'dark'], names = COLOURS.map(c => c[0]);
    let theme = kept('theme', THEMES, 'auto'), colour = kept('colour', names, 'blue'), mine = null, held = !!el.dataset.look, told = [];
    const isDark = () => (held ? el.dataset.look !== 'day' && el.dataset.look !== 'light' : theme === 'auto' ? dark.matches : theme === 'dark');
    function put() {
      if (held) { if (el.dataset.look === 'light') el.dataset.look = 'day'; else if (el.dataset.look !== 'day' && el.dataset.look !== 'night') el.dataset.look = 'night'; }
      else { mine = isDark() ? 'night' : 'day'; if (el.dataset.look !== mine) el.dataset.look = mine; }
      if (held) el.dataset.held = 'on';
      if (el.dataset.colour !== colour) el.dataset.colour = colour;
      for (const f of told) f();
    }
    put();
    if (win.MutationObserver) new win.MutationObserver(() => { if (!held && el.dataset.look !== mine) held = true; if (held) put(); }).observe(el, { attributes: true, attributeFilter: ['data-look'] });
    if (dark.addEventListener) dark.addEventListener('change', put);
    return {
      // inside another program a filled orange means caution: there Orange's waterfall is the grey one, its lines stay orange
      now: () => { const l = LOOKS[idOf(el.dataset.look, colour)]; return held && colour === 'orange' ? Object.assign({}, l, { fall: Object.assign({}, l.fall, { ramp: LOOKS[idOf(el.dataset.look, 'grey')].fall.ramp, under: LOOKS[idOf(el.dataset.look, 'grey')].fall.under }) }) : l; }, theme: () => theme, colour: () => colour, held: () => held, isDark,
      setTheme(t) { if (THEMES.includes(t)) { theme = t; keep('theme', t); put(); } },
      setColour(c) { if (names.includes(c)) { colour = c; keep('colour', c); put(); } },
      next() { this.setTheme(THEMES[(THEMES.indexOf(theme) + 1) % 3]); },
      flip() { this.setTheme(isDark() ? 'light' : 'dark'); },
      told: f => { told.push(f); f(); },
    };
  }
  const api = { LOOKS, COLOURS, idOf, css, wear };
  if (typeof module !== 'undefined' && module.exports) module.exports = api;
  else {
    root.PmrLook = api;
    if (typeof document !== 'undefined' && document.head && document.head.appendChild && document.documentElement) {
      const st = document.createElement('style'); st.textContent = css(); document.head.appendChild(st);
      api.page = wear(document, root); api.now = api.page.now;
    }
  }
})(typeof window !== 'undefined' ? window : globalThis);
