/* The repeater list import on the Channels page (repeaters.js): a file the operator downloaded, filtered by distance
 * from a point (typed, or the radio's GPS fix) and by band, shown in the page's confirm step, then put in the free
 * channel slots and written over the link as the table's other changes are (app.js's window.pmrChannels). Fetches
 * nothing. */
(function () {
  'use strict';
  const O = window.Oproto, R = window.OprotoRepeaters, M = window.OprotoMem;
  const $ = id => document.getElementById(id);
  let reps = null, fileName = '', fix = null;
  const ch = () => window.pmrChannels;
  const say = t => { if (ch()) ch().say(t); };
  // "Within", in the unit of the program that holds the page. A number you typed stays the same distance when the unit
  // changes; the 50 it starts with stays 50.
  const L = window.PmrLists, within = $('ch-rep-km');
  let typed = null;   // in km
  within.addEventListener('input', () => { const v = within.value.trim(); typed = v === '' ? 0 : L.toKm(Number(v)); });
  const withinKm = () => (typed === null ? L.toKm(Number(within.value)) : typed) || 0;
  function drawUnit() { $('ch-rep-unit').textContent = L.unit(); if (typed) within.value = String(+L.fromKm(typed).toFixed(1)); }
  L.onUnits(drawUnit); drawUnit();

  $('ch-rep-file').addEventListener('change', async () => {
    const file = $('ch-rep-file').files[0];
    $('ch-rep-file').value = '';
    if (!file) return;
    try {
      const p = R.parse(await file.text());
      reps = p.reps; fileName = file.name;
      if (ch()) ch().errors(p.errors.map(e => 'Line ' + e.line + ': ' + e.error));
      $('ch-rep').hidden = false;
      $('ch-rep-what').textContent = file.name + ': ' + reps.length + ' repeaters read' + (p.errors.length ? ', ' + p.errors.length + ' rows without a frequency' : '')
        + '. Columns used: ' + p.mapped.join(', ') + '.';
    } catch (e) { reps = null; $('ch-rep').hidden = true; say(file.name + ': ' + e.message); }
  });
  $('ch-rep-gps').addEventListener('click', () => {
    if (!fix) { say('The radio has no GPS fix to use: type the point instead.'); return; }
    $('ch-rep-lat').value = fix.lat.toFixed(4); $('ch-rep-lon').value = fix.lon.toFixed(4);
  });
  $('ch-rep-cancel').addEventListener('click', () => { reps = null; $('ch-rep').hidden = true; say('The repeater list was set aside; nothing was changed.'); });
  $('ch-rep-show').addEventListener('click', () => {
    const c = ch();
    if (!reps || !c) return;
    if (!c.work().length) { say('Read the channels first, so the free slots are known.'); return; }
    const num = id => { const v = $(id).value.trim(); return v === '' ? NaN : Number(v); };
    const bands = [...document.querySelectorAll('#ch-rep-bands input:checked')].map(i => i.value);
    const info = c.info();
    let p;
    try {
      p = R.plan(reps, c.work(), { lat: num('ch-rep-lat'), lon: num('ch-rep-lon'), km: withinKm(), bands, nameMax: info ? info.name_len : 16 });
    } catch (e) { say(e.message); return; }
    const left = [p.far && p.far + ' too far', p.band && p.band + ' on other bands', p.off && p.off + ' off the air',
      p.full && p.full + ' with no free slot left', p.skipped.length && p.skipped.length + ' skipped (listed)'].filter(Boolean);
    const text = fileName + ': ' + p.add.length + ' to write' + (left.length ? '; ' + left.join(', ') : '') + '.';
    if (!p.add.length) { say(text + ' Nothing to write.'); return; }
    const lines = p.add.map(x => 'Channel ' + x.chan.index + ': ' + (x.chan.name || '-') + ', ' + M.mhz(x.chan.rx_hz) + ' MHz, TX ' + M.mhz(x.chan.tx_hz)
      + ', ' + O.CHAN_MODES[x.chan.mode] + (x.chan.tx_tone ? ', tone ' + (x.chan.tx_tone / 10).toFixed(1) : '') + (x.chan.tx_dcs ? ', DCS ' + (x.chan.tx_dcs & 0x1FF).toString(8).padStart(3, '0') : '')
      + (Number.isFinite(x.km) ? ', ' + window.PmrLists.far(Math.round(x.km)) : ''))
      .concat(p.skipped.map(s => 'Skipped ' + (s.rep.call || 'line ' + s.rep.line) + ': ' + s.why));
    c.showPlan((text + ' ' + window.OprotoChan.notKept(p.add, info)).trim() + ' Writing puts them in these free channels:', lines, async () => {
      const w = c.work();
      for (const x of p.add) w[x.chan.index] = x.chan;
      reps = null; $('ch-rep').hidden = true;
      await c.write();
    });
    say('Check the list, then write it or cancel.');
  });

  const views = window.pmrViews || {};
  window.pmrViews = Object.assign({}, views, {
    connected(s) {
      if (views.connected) views.connected(s);
      fix = null;
      s.on('gps', f => { fix = f && f.fix > 0 && Number.isFinite(f.lat_e7) ? { lat: f.lat_e7 / 1e7, lon: f.lon_e7 / 1e7 } : fix; });
    },
    closed() { if (views.closed) views.closed(); fix = null; },
  });
})();
