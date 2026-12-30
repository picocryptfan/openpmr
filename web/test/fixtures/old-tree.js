'use strict';
// UHSDR's menu tree as a radio from before the settings table was all there is sent it, made up: for the tests of that
// path only (new DemoRadio({ tree })). The app's own demo has the radio's table and nothing else (app-noise).
// [id, parent, kind, flags, label, value, min or list, max, unit]; the group "UHSDR menu" 0xD00E holds it.
const U = 0xD00E, ON = 1, TXR = 3, RS = 5;
module.exports = [
  [U, 0, 0, ON, 'UHSDR menu'],
  [1, U, 0, ON, 'Receive'], [2, U, 0, ON, 'Transmit'], [3, U, 0, ON, 'CW'], [4, U, 0, ON, 'Display'], [5, U, 0, ON, 'System'],
  [10, 1, 1, ON, 'AGC', 2, ['off', 'slow', 'medium', 'fast']], [11, 1, 2, ON, 'RF gain', 50, 0, 100, '%'],
  [12, 1, 3, ON, 'Noise blanker', 0], [13, 1, 2, ON, 'Noise reduction level', 5, 0, 15],
  [14, 1, 1, ON, 'FM squelch', 2, ['open', '1', '2', '3', '4', '5']], [15, 1, 3, 0, 'AM sync detector', 0],
  [16, 1, 2, ON, 'RX IQ balance', 0, -50, 50], [272, 1, 1, ON, 'DECODER', 0, ['off', 'NavTex', 'DSC HF', 'DSC VHF', 'Hell', 'APRS', 'SSTV', 'WeFax']],
  [20, 2, 2, TXR, 'TX audio gain', -12, -20, 10, ' dB'], [21, 2, 2, TXR, 'Mic gain', 15, 0, 31],
  [22, 2, 3, TXR, 'TX lock', 0], [23, 2, 3, TXR, 'Region lock', 0], [24, 2, 2, TXR, 'Tune power', 20, 5, 100, '%'],
  [25, 2, 1, TXR, 'VOX', 0, ['off', 'low', 'high']],
  [30, 3, 2, ON, 'Keyer speed', 20, 5, 50, ' WPM'], [31, 3, 1, ON, 'Keyer mode', 1, ['iambic A', 'iambic B', 'straight key']],
  [32, 3, 2, ON, 'Sidetone pitch', 700, 300, 1000, ' Hz'], [33, 3, 2, ON, 'Sidetone volume', 8, 0, 20],
  [34, 3, 3, TXR, 'Break-in', 1],
  [40, 4, 2, ON, 'Backlight', 7, 1, 10], [41, 4, 1, ON, 'Waterfall colours', 0, ['blue', 'grey', 'heat']],
  [42, 4, 3, ON, 'S-meter in dBm', 1], [43, 4, 2, ON, 'Spectrum speed', 10, 1, 30, ' a second'],
  [50, 5, 4, ON, 'Firmware', 'demo 1.1'], [51, 5, 1, RS, 'USB mode', 0, ['serial and audio', 'serial only']],
  [52, 5, 5, ON, 'Save settings now'], [53, 5, 2, RS, 'Bluetooth name number', 1, 0, 99], [54, 5, 4, ON, 'Battery', '12.1 V'],
  [7, U, 0, ON, 'Crypt and hop'], [140, 7, 3, ON, 'Crypt', 0], [141, 7, 2, ON, 'Crypt key', 1, 1, 4], [142, 7, 3, ON, 'Hop', 0],
  [143, 7, 1, ON, 'Hop rate', 5, ['1', '2', '4', '5', '8', '10', '20', '25', '40', '50']],
  [6, U, 0, ON, 'DSP'], [120, 6, 1, ON, 'DSP Mode', 0, ['OFF', 'NR', 'NOTCH', 'NR+NOTCH', 'MAN NOTCH', 'TONE']], [121, 6, 3, ON, 'DSP NB', 0],
  [122, 6, 1, ON, 'DSP NR Type', 0, ['SPECTRAL', 'LMS']], [123, 6, 2, ON, 'DSP Notch Freq', 800, 200, 5000, ' Hz'],
  [124, 6, 2, ON, 'DSP Notch Width', 80, 10, 600, ' Hz'], [125, 6, 2, ON, 'DSP LMS Gain', 50, 1, 1000], [126, 6, 2, ON, 'DSP NB Time', 0, 0, 1000, ' ms'],
];
