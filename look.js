/* The looks: one table of named colours. A new look is a new row here and nothing else; test/look.test.js checks every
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
      name: 'Day', scheme: 'light',
      page: { frame: '#12262D', sheet: '#F4F6F6', field: '#FFFFFF', tray: '#D9DEE0', wash: '#E6EAEB', ink: '#0E1518', ink2: '#3C484E', off: '#566167',
        rule: '#B4BDC1', edge: '#7A868C', fill: '#0E1518', 'on-fill': '#FFFFFF', key: '#0E1518', 'on-key': '#FFFFFF', 'key-edge': '#0E1518', alarm: '#C1001F', 'alarm-ink': '#C1001F', caution: '#FFB400', 'caution-ink': '#7A4B00',
        info: '#0A5A9C', live: '#00693A' },
      frame: { ink: '#EEF3F4', ink2: '#A9B8BD', off: '#83949A', rule: '#2B434B', edge: '#12262D', fill: '#F4F6F6', 'on-fill': '#0E1518' },
      fall: { ground: '#FFFFFF', grid: '#0E151817', words: '#3C484E', trace: '#0A5A9C', under: '#0A5A9C', peak: '#5E9CCB', pass: '#0A5A9C', tune: '#0E1518',
        ramp: [[0, '#FFFFFF'], [0.1, '#EAF2F7'], [0.24, '#BAD5E9'], [0.42, '#7AAFD6'], [0.6, '#3884BD'], [0.8, '#0F4F88'], [1, '#04203F']] },
    },
    night: {
      name: 'Night', scheme: 'dark',
      page: { frame: '#0A1417', sheet: '#141C1F', field: '#1E292D', tray: '#0F1A1D', wash: '#1A2428', ink: '#D3DADB', ink2: '#93A1A6', off: '#86959C',
        rule: '#2D3A3F', edge: '#64757C', fill: '#A3B0B4', 'on-fill': '#0C1214', key: '#A3B0B4', 'on-key': '#0C1214', 'key-edge': '#A3B0B4', alarm: '#CC1B2B', 'alarm-ink': '#FF7A7F', caution: '#F0AA1E', 'caution-ink': '#F0AA1E',
        info: '#6DB2E8', live: '#4CC38A' },
      frame: { ink: '#C6CFD1', ink2: '#8B999E', off: '#7A888D', rule: '#22333A', edge: '#22333A', fill: '#93A1A5', 'on-fill': '#0A1417' },
      fall: { ground: '#05090B', grid: '#D3DADB14', words: '#93A1A6', trace: '#8CC6F2', under: '#2F7DB8', peak: '#4F86AE', pass: '#6DB2E8', tune: '#E8F1F5',
        ramp: [[0, '#05090B'], [0.1, '#081521'], [0.24, '#0E2F4E'], [0.42, '#1A5B92'], [0.6, '#3E92CE'], [0.8, '#97CDF3'], [1, '#F4FAFF']] },
    },
    trim: {
      name: 'Orange trim', scheme: 'dark',
      page: { frame: '#0A0A09', sheet: '#0A0A09', field: '#141310', tray: '#1B1A16', wash: '#141310', ink: '#EEEBE2', ink2: '#A39F95', off: '#8F8B82',
        rule: '#34322D', edge: '#6E4B14', fill: '#FFB43C', 'on-fill': '#1A1206', key: '#141310', 'on-key': '#FFB43C', 'key-edge': '#FFB43C', alarm: '#C8102E', 'alarm-ink': '#FF7B6B', caution: '#FFD83A', 'caution-ink': '#FFD83A',
        info: '#FFB43C', live: '#5FD35F' },
      frame: { ink: '#EEEBE2', ink2: '#97938A', off: '#8F8B82', rule: '#34322D', edge: '#6E4B14', fill: '#FFB43C', 'on-fill': '#1A1206' },
      fall: { ground: '#000000', grid: '#EEEBE214', words: '#97938A', trace: '#EEEBE2', under: '#EEEBE2', peak: '#97938A', pass: '#FFB43C', tune: '#FFB43C',
        ramp: [[0, '#000000'], [0.1, '#130A03'], [0.24, '#3A1E08'], [0.42, '#784310'], [0.6, '#BE701C'], [0.8, '#FFB43C'], [1, '#FFF2D2']] },
    },
  };
  // the table as a style sheet: :root[data-look=night] { --ink: ...; }, and the frame's own names under .frame
  const vars = o => Object.entries(o).map(([k, v]) => '--' + k + ':' + v).join('; ');
  const css = () => Object.entries(LOOKS).map(([id, l]) => ':root[data-look=' + id + '] { color-scheme:' + l.scheme + '; ' + vars(l.page) + '; }\n'
    + ':root[data-look=' + id + '] .frame { ' + vars(l.frame) + '; }').join('\n');
  const api = { LOOKS, css };
  if (typeof module !== 'undefined' && module.exports) module.exports = api;
  else root.PmrLook = api;
})(typeof window !== 'undefined' ? window : globalThis);
