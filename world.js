/* The world's channel lists on the Channels page, without the page: which lists an area or a type shows, the ticks they
 * start with, the search, and what adding the ticked channels would write. The lists are world-channels.js, made by
 * tools/worldchan/gen.py. A channel is added to an empty place only, and one the radio has already is not added again. */
(function (root) {
  'use strict';
  const O = root.Oproto || require('./oproto.js');
  const C = root.OprotoChan || require('./channels.js');
  const M = root.OprotoMem || require('./memories.js');
  const D = root.WorldChannels || require('./world-channels.js');
  const REGION = 16817;   // the radio's Region setting
  const DATA = 1, UNSURE = 2;

  // each row once, as an object that keeps its identity: the ticks are a Set of them
  const lists = D.lists.map(l => {
    const list = { id: l.id, category: l.category, name: l.name, about: l.about, flag: l.flag, areas: D.areas.map((_, a) => a).filter(a => l.areas >> a & 1) };
    list.rows = l.rows.map(r => ({ list, number: r[0], name: r[1], rx_hz: r[2], tx_hz: r[3] || r[2], mode: r[4], tx_tone: r[5] || 0, data: !!((r[6] || 0) & DATA),
      unsure: !!((r[6] || 0) & UNSURE), place: r[7] || '', note: r[8] || '' }));
    return list;
  });
  const areaOf = region => region > 0 && region < D.regionArea.length ? D.regionArea[region] : -1;   // -1: the radio doesn't say
  const key = c => [c.rx_hz, c.tx_hz, c.mode || 0, c.tx_tone || 0].join('/');
  const different = rows => new Set(rows.map(key)).size;

  // The groups to show. An area: its own lists, then Everywhere's; no area (-1): every list, by type.
  function groups(area) {
    const byType = from => D.categories.map((name, c) => ({ name, lists: from.filter(l => l.category === c) })).filter(t => t.lists.length);
    if (area < 0) return [{ name: '', types: byType(lists) }];
    return [area, D.everywhere].filter((a, i, all) => all.indexOf(a) === i).map(a => ({ name: D.areas[a], types: byType(lists.filter(l => l.areas.includes(a))) }));
  }
  // What a search leaves of a list: all of it when its own words match, else the channels that do, by name or by MHz.
  function found(list, text) {
    const q = String(text || '').trim().toLowerCase();
    if (!q) return list.rows;
    if (/^\d*\.?\d+$|^\d+\.$/.test(q)) return list.rows.filter(r => M.mhz(r.rx_hz).startsWith(q) || M.mhz(r.tx_hz).startsWith(q) || r.name.toLowerCase().includes(q));
    if ([list.name, list.about, D.categories[list.category], ...list.areas.map(a => D.areas[a])].join('\n').toLowerCase().includes(q)) return list.rows;
    return list.rows.filter(r => (r.name + '\n' + r.place + '\n' + r.note).toLowerCase().includes(q));
  }
  // The ticks an area starts with: not a list with a flag, nor one with a channel no second source confirms.
  const first = area => new Set(area < 0 ? [] : groups(area).flatMap(g => g.types.flatMap(t => t.lists)).filter(l => !l.flag && !l.rows.some(r => r.unsure)).flatMap(l => l.rows));

  // What adding these rows would write, against the channels in the table (work), into its empty places from the lowest.
  // -> { add: [{ chan, row }], have, off: [rows this radio can't tune], full: [rows with no place left], free, need }
  function plan(picks, work, info) {
    const out = { add: [], have: 0, off: [], full: [], free: 0, need: 0 }, max = info ? info.name_len : O.CHAN_NAME_MAX;
    const ranges = info && info.ranges && info.ranges.length ? info.ranges : null, tunes = hz => !ranges || ranges.some(([a, b]) => hz >= a && hz <= b);
    const has = new Set(work.filter(C.inUse).map(c => key(Object.assign({}, c, { tx_hz: c.tx_hz || c.rx_hz }))));
    const free = work.filter(c => !C.inUse(c)).map(c => c.index).sort((a, b) => a - b), seen = new Set();
    out.free = free.length;
    for (const list of lists) for (const r of list.rows) {
      const k = key(r);
      if (!picks.has(r) || seen.has(k)) continue;
      seen.add(k);
      if (has.has(k)) { out.have++; continue; }
      if (!tunes(r.rx_hz) || !tunes(r.tx_hz)) { out.off.push(r); continue; }
      out.need++;
      if (!free.length) { out.full.push(r); continue; }
      out.add.push({ row: r, chan: { index: free.shift(), rx_hz: r.rx_hz, tx_hz: r.tx_hz, mode: r.mode, rx_tone: 0, tx_tone: r.tx_tone, rx_dcs: 0, tx_dcs: 0,
        name: r.name.slice(0, max), flags: r.data ? O.CF_SKIP : 0 } });
    }
    return out;
  }
  const mhz = r => M.mhz(r.rx_hz) + (r.tx_hz !== r.rx_hz ? ' / ' + M.mhz(r.tx_hz) : '') + ' MHz';
  const details = r => [mhz(r), O.CHAN_MODES[r.mode], r.tx_tone && 'tone ' + (r.tx_tone / 10).toFixed(1), r.place, r.note, r.data && 'data, skipped in a scan',
    r.unsure && 'not confirmed by a second source'].filter(Boolean).join(', ');

  const api = { REGION, areas: D.areas, categories: D.categories, everywhere: D.everywhere, lists, areaOf, key, different, groups, found, first, plan, mhz, details };
  root.OprotoWorld = api;
  if (typeof module !== 'undefined' && module.exports) module.exports = api;
})(typeof globalThis !== 'undefined' ? globalThis : this);
