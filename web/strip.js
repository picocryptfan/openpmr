/* app-strip: the one mode list and the operating strip.
 * The mode list is the radio's own: the settings row "Mode" (O.MODE_ROW, the Mode key's modes, O.RADIO_MODES, then
 * "other"). Picking one sends SET_VALUE on that row, as the old Decoder mode list did. STATE carries the demodulator
 * (O.MODES: LSB, USB, CW, CW-R, AM, FM, DIG-L, DIG-U), so the sideband is shown beside the list from STATE, and picking
 * the other sideband sends STATE_SET's mode, as the old Mode list did: that keeps CW-R, DIG-L and DIG-U, which the
 * row has no entries for. With no row from the radio (an older radio, or no answer) the list shows the row STATE's
 * mode stands for. The strip holds the dial, mode, filter, power, meters and Hold to transmit; it docks (a top bar
 * on a laptop, a bottom bar on a phone) while control is held, and the two control notices fold into one line. */
(function (root) {
  'use strict';
  const O = root.Oproto || (typeof require === 'function' ? require('./oproto.js') : null);
  const OTHER = O.RADIO_MODES.length;                        // the row's last choice, "other": a mode not in the list
  const ROW_OF_STATE = [0, 1, 2, 2, 3, 4, 11, 11];           // STATE's mode -> the row: CW-R is CW, DIG-L and DIG-U are DIGI
  const SIDE_OF_STATE = ['LSB', 'USB', 'USB', 'LSB', '', '', 'LSB', 'USB'];   // CW is the upper side, CW-R the lower
  const PAIRS = [[0, 1], [0, 1], [3, 2], [3, 2], null, null, [6, 7], [6, 7]]; // STATE's mode -> its [lower, upper] modes

  // The row's choices for the list: the radio's names, then "other".
  const choices = () => O.RADIO_MODES.map((name, value) => ({ name, value })).concat([{ name: 'other', value: OTHER }]);
  // Picking a row: the request the page sends (the old Decoder mode list's SET_VALUE).
  const pick = row => ({ type: O.T.SET_VALUE, fields: { item: O.MODE_ROW, value: row } });
  // What the radio reports -> what the list shows: the row's value when the radio gave one, else STATE's mode's row.
  function shown(rowValue, stateMode) {
    const known = Number.isInteger(rowValue) && rowValue >= 0 && rowValue <= OTHER;
    return { row: known ? rowValue : (ROW_OF_STATE[stateMode] !== undefined ? ROW_OF_STATE[stateMode] : OTHER), fromRow: known,
      sideband: SIDE_OF_STATE[stateMode] || '' };
  }
  // The sideband choices beside the list, as STATE modes to send: none for AM and FM.
  function sidebands(stateMode) {
    const p = PAIRS[stateMode];
    return p ? [{ name: 'LSB', mode: p[0] }, { name: 'USB', mode: p[1] }] : [];
  }
  // The strip docks and the notices fold while control is held; both come back as they were when it isn't.
  function dock(rootEl, held) {
    rootEl.classList.toggle('held', !!held);
    return !!held;
  }

  const api = { OTHER, ROW_OF_STATE, SIDE_OF_STATE, choices, pick, shown, sidebands, dock };
  root.PmrStrip = api;
  if (typeof module !== 'undefined' && module.exports) module.exports = api;
})(typeof window !== 'undefined' ? window : globalThis);
