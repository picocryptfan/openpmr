// What tools/layout-check.js (and pictures of the pages) runs in the page to fill FT8's and JS8's lists: hold before the demo
// radio starts, stations once it is held. The demo radio's own way of telling the page is used, with made-up calls.
'use strict';
exports.hold = `(() => { const P = OprotoDemo.DemoRadio.prototype, push = P.push; P.push = function (...a) { window.demoRadio = this; return push.apply(this, a); }; })()`;
exports.stations = `(() => {
  const r = window.demoRadio, O = Oproto, T = O.T, $ = id => document.getElementById(id);
  if (!r) return 'no demo radio';
  $('ft8-call').value = 'NOCALL'; $('ft8-grid').value = 'CN78';
  const line = (snr, hz, text) => ({ snr, dt_cs: 20, hz, kind: 0, text }), now = Math.floor(Date.now() % 86400000 / 15000);
  const heard = [line(-3, 455, 'CQ VE0XXX BO90'), line(-11, 860, 'CQ Q2DEF DN40'), line(-18, 1010, 'Q3GHI Q4JKL EM12'), line(2, 1620, 'CQ POTA VE0ZZZ FN84'), line(-15, 2210, 'Q5MNO Q6PQR -12')];
  for (let i = 4; i > 0; i--) r.push(T.FT8_LIST, { slot: (now - i + 5760) % 5760, mode: 1, flags: O.FT8_LAST, lines: heard.concat(i < 3 ? [line(-6 - i, 1204, i === 2 ? 'NOCALL VE0YYY CN67' : 'NOCALL VE0YYY R-07')] : []) });
  for (let i = 9; i > 0; i--) r.push(T.JS8_MSG, r.js8Msg(0, now - i));
  return 'fed';
})()`;
