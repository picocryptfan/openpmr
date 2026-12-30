/* nav-shell: the app's views (docs/app-nav-design.md §3, §6 job 1). Six groups of views; each view has an address
 * (#digital/ft8), so the back button, a reload and a bookmark keep it. The side list (a laptop), the group's tabs and
 * the bottom bar (a phone) are drawn from GROUPS. Each view is a <div class="view" data-view="group/view"> holding the
 * page's sections listed for it, moved there with their ids unchanged. Showing a view only hides or shows those
 * wrappers: a section's own hidden flag stays the capability's, set by its *-ui.js file. With no address the app
 * opens on Radio › Connection before a radio is connected and on Operate › Receive once one is.
 * A classic script: in a page it draws the lists and shows the view; in Node it exports the table for web/test. */
(function (root) {
  'use strict';
  const GROUPS = [
    { id: 'operate', name: 'Operate', views: [
      { id: 'receive', name: 'Receive', sections: ['dsp', 'scan'] },
      { id: 'cw', name: 'CW', sections: ['cwd', 'cw', 'cw-side', 'koch'] },   // dash-cw-pictures: one dashboard
      { id: 'spots', name: 'Spots', sections: ['spots'] },
      { id: 'satellites', name: 'Satellites', sections: ['sats'] },
      { id: 'panel', name: 'Front panel', sections: ['panel'] }] },
    { id: 'digital', name: 'Digital', views: [
      { id: 'ft8', name: 'FT8 and FT4', sections: ['ft8'] },
      { id: 'js8', name: 'JS8', sections: ['js8'] },
      { id: 'wspr', name: 'WSPR', sections: ['wspr'],   // none: said in place of the general line when no section shows
        none: 'This radio’s firmware can’t send WSPR beacons for the app: it is an older version, or a receive-only one.' },
      { id: 'keyboard', name: 'Text modes', sections: ['txt', 'kbd', 'nbems', 'olivia', 'dec'] },   // dash-text: one dashboard
      { id: 'pictures', name: 'Pictures', sections: ['pic', 'sstv', 'wefax'] }] },
    { id: 'channels', name: 'Channels and memories', views: [
      { id: 'channels', name: 'Channels', sections: ['channels'] }] },
    { id: 'log', name: 'Log', views: [
      { id: 'log', name: 'Log', sections: ['log'] },
      { id: 'contest', name: 'Contest', sections: ['ct'] }] },
    { id: 'settings', name: 'Settings', views: [
      { id: 'list', name: 'Settings', sections: [] },   // a phone's list of them, from facekeys-ui.js; wider, the list is beside each page
      { id: 'radio', name: 'Radio settings', sections: ['settings'] },
      { id: 'app', name: 'This app', sections: ['this-app'] }] },
    { id: 'radio', name: 'Radio', views: [
      { id: 'connection', name: 'Connection', sections: ['connection', 'home-radio'] },
      { id: 'update', name: 'Update', sections: ['dfu'] },
      { id: 'gps', name: 'GPS', sections: ['gps'] },
      { id: 'sweep', name: 'SWR sweep', sections: ['sweep'] },
      { id: 'keys', name: 'Encryption keys', sections: ['keys'] }] },
  ];
  // The phone's bottom bar: five tabs. Settings and the radio's upkeep share Radio (the owner's question 1 in
  // docs/reports/app-nav.md, built to its recommendation); move 'settings' to a tab of its own to change that.
  const PHONE_TABS = [
    { id: 'operate', name: 'Operate', groups: ['operate'] },
    { id: 'digital', name: 'Digital', groups: ['digital'] },
    { id: 'channels', name: 'Channels', groups: ['channels'] },
    { id: 'log', name: 'Log', groups: ['log'] },
    { id: 'radio', name: 'Settings', groups: ['settings', 'radio'] },
  ];
  const SCOPE_ON_PHONE = ['operate', 'digital'];   // the phone shows the scope above these groups' views only
  const HOME = 'operate/receive', FIRST = 'radio/connection';
  // dash-frame: the bar's dashboards (docs/app-dashboard.md § 1), Radio first as the way back. Each opens today's view
  // for it until its own dashboard job; the other views stay in the side list, shown or hidden by Menu.
  const DASH_TABS = [
    { name: 'Radio', addr: HOME }, { name: 'FT8', addr: 'digital/ft8' }, { name: 'JS8', addr: 'digital/js8' },
    { name: 'Text', addr: 'digital/keyboard' }, { name: 'CW', addr: 'operate/cw' }, { name: 'Pictures', addr: 'digital/pictures' },
  ];
  // look-frame: the bar below adds the two pages opened most; the rest are the menu's.
  const BAR = DASH_TABS.concat([{ name: 'Channels', addr: 'channels/channels' }, { name: 'Log', addr: 'log/log' }, { name: 'Settings', addr: 'settings/radio' }]);
  // dash-menu: a page (any view but the dashboards, the front panel and the decoders) takes the area under the bar
  // wider than 40rem, as Settings takes the radio's whole screen (docs/app-dashboard.md § 3): body[data-page="on"].
  const SCREEN_VIEWS = DASH_TABS.map(t => t.addr).concat(['operate/panel', 'digital/decoders']);

  // Inside Dashboard (link.js, PageTransport) the page listens and tunes: these can do nothing there, by the connector's
  // page_rule (settings, keys, update, sweep, front panel, beacon, pictures, GPS and satellites) or because the page
  // reaches no internet (spots). No tab, tile or key leads to them; an address of one opens Radio.
  const AWAY = ['operate/spots', 'operate/satellites', 'operate/panel', 'digital/wspr', 'digital/pictures', 'settings/radio',
    'radio/connection', 'radio/update', 'radio/gps', 'radio/sweep', 'radio/keys'];
  // On this computer's cable ({"up"}'s "whole", dash() below) all but these: the encryption keys, which would pass
  // Dashboard in plain text, and the connection, which is Dashboard's. The update shows while the connector can write the
  // radio's firmware, and as long as its steps are open: during an update it can't, for one is on (writer() below).
  const AWAY_NEAR = ['radio/connection', 'radio/update', 'radio/keys'];
  let whole = false, writes = false, steps = false;
  const told = [];
  const inDash = () => !!root.radioPage && typeof root.radioPage.send === 'function';
  const away = addr => inDash() && (addr === 'radio/update' ? !(writes || steps) : (whole ? AWAY_NEAR : AWAY).includes(addr));
  // A list of keys or tiles without those; Settings leads to This app.
  const kept = list => (inDash() ? list.map(t => (t.addr === 'settings/radio' && away(t.addr) ? Object.assign({}, t, { addr: 'settings/app' }) : t)).filter(t => !away(t.addr)) : list);

  // The page's rights as the connector says them: every list of keys is drawn again when they change.
  function dash(on) { if (whole === !!on) return; whole = !!on; for (const f of told) f(whole); }
  function writer(can, open) {
    const had = writes || steps;
    if (can !== undefined) writes = !!can;
    if (open !== undefined) steps = !!open;
    if (inDash() && (writes || steps) !== had) for (const f of told) f(whole);
  }
  const onDash = f => told.push(f);

  const VIEWS = [];
  for (const g of GROUPS) for (const v of g.views) VIEWS.push(Object.assign({ addr: g.id + '/' + v.id, group: g.id, name: v.name, sections: v.sections }, v.none ? { none: v.none } : {}));
  const byAddr = new Map(VIEWS.map(v => [v.addr, v]));

  // An address ("#digital/ft8", "digital/ft8") -> the view's address, or null when no view has it.
  function parse(hash) {
    const a = String(hash || '').replace(/^#/, '').trim().toLowerCase();
    return byAddr.has(a) ? a : null;
  }
  // The view to show: the address when it names one, else Connection before a radio and Receive with one.
  const start = (hash, connected) => { const a = parse(hash); return a && !away(a) ? a : connected || inDash() ? HOME : FIRST; };
  const view = addr => byAddr.get(addr) || null;
  const tabOf = group => PHONE_TABS.find(t => t.groups.includes(group));
  const viewsOfTab = tab => VIEWS.filter(v => tab.groups.includes(v.group));
  const sectionOwner = id => VIEWS.filter(v => v.sections.includes(id)).map(v => v.addr);
  const isPage = addr => byAddr.has(addr) && (!SCREEN_VIEWS.includes(addr) || (inDash() && addr === 'operate/panel'));   // there the front panel is a picture on a page of its own

  // The pictures on the bar's keys, one stroke on a 24 grid, by the key's name (the phone's five borrow the same ones).
  const PICS = {
    Radio: 'M4 9h16v11H4zM6 9l11-5M10.5 14.5a2.5 2.5 0 1 1-5 0 2.5 2.5 0 0 1 5 0zM14 13h3M14 16h3', FT8: 'M4 10v4M8 7v10M12 4v16M16 7v10M20 10v4',
    JS8: 'M3 4h13v9H8l-5 4zM20 8v12l-4-3h-5', Text: 'M4 6h16M4 12h16M4 18h9', CW: 'M3 12h6M14 12h.01M19 12h2', Pictures: 'M3 5h18v14H3zM3 16l5-5 4 4 3-3 6 5',
    Channels: 'M8 6h13M8 12h13M8 18h13M3 6h.01M3 12h.01M3 18h.01', Settings: 'M4 7h9M19 7h1M4 17h1M11 17h9M19 7a3 3 0 1 1-6 0 3 3 0 0 1 6 0zM11 17a3 3 0 1 1-6 0 3 3 0 0 1 6 0z', Log: 'M5 4h14v16H5zM9 8h6M9 12h6',
  };
  const PHONE_PICS = { Operate: 'Radio', Digital: 'FT8', Channels: 'Channels', Log: 'Log', Settings: 'Settings' };
  function picture(doc, a, name) {
    if (!PICS[name] || !doc.createElementNS) return a;
    const ns = 'http://www.w3.org/2000/svg', s = doc.createElementNS(ns, 'svg'), p = doc.createElementNS(ns, 'path');
    s.setAttribute('class', 'ic'); s.setAttribute('viewBox', '0 0 24 24'); s.setAttribute('aria-hidden', 'true'); p.setAttribute('d', PICS[name]);
    s.appendChild(p); a.insertBefore(s, a.firstChild); return a;
  }

  // --- the page --------------------------------------------------------------------------------------------
  function init(doc, win) {
    const $ = id => doc.getElementById(id);
    const list = $('nav-list'), tabs = $('nav-tabs'), bar = $('nav-bar'), dash = $('dash-tabs');
    const panes = Array.from(doc.querySelectorAll('.view[data-view]'));
    const connected = () => { const d = $('disconnect'); return !!d && !d.hidden; };
    const link = (addr, text) => { const a = doc.createElement('a'); a.href = '#' + addr; a.textContent = text; return a; };
    const empty = new Map();
    for (const p of panes) {
      const e = doc.createElement('p'); e.className = 'view-empty'; e.hidden = true; p.appendChild(e); empty.set(p, e);
    }
    let current = null;

    function draw() {
      const v = view(current), tab = tabOf(v.group);
      list.textContent = '';
      for (const g of GROUPS) {
        const h = doc.createElement('h3'); const a = link(g.id + '/' + g.views[0].id, g.name);
        if (g.id === v.group) a.setAttribute('aria-current', 'true');
        h.appendChild(a); list.appendChild(h);
        if (g.id !== v.group) continue;
        const items = doc.createElement('div'); items.className = 'items';
        for (const w of VIEWS.filter(x => x.group === g.id)) {
          const i = link(w.addr, w.name); if (w.addr === current) i.setAttribute('aria-current', 'page'); items.appendChild(i);
        }
        list.appendChild(items);
      }
      tabs.textContent = '';
      const mine = viewsOfTab(tab).filter(w => !away(w.addr));
      tabs.hidden = mine.length < 2 || (inDash() && mine.every(w => BAR.some(t => t.addr === w.addr)));   // the bar has them all
      for (const w of mine) { const i = link(w.addr, w.name); if (w.addr === current) i.setAttribute('aria-current', 'page'); tabs.appendChild(i); }
      bar.textContent = '';
      for (const t of PHONE_TABS) {
        const first = viewsOfTab(t)[0].addr, i = picture(doc, link(first, t.name), PHONE_PICS[t.name]);
        if (t === tab) i.setAttribute('aria-current', 'page');
        bar.appendChild(i);
      }
      if (dash) {
        dash.textContent = '';
        for (const t of kept(BAR)) { const i = picture(doc, link(t.addr, t.name), t.name); if (t.addr === current) i.setAttribute('aria-current', 'page'); dash.appendChild(i); }
      }
    }
    // A view whose every section is hidden (a capability the radio doesn't report) says so in one line.
    function fill() {
      for (const p of panes) {
        const v = view(p.dataset.view), all = v ? v.sections.map($).filter(Boolean) : [];
        const none = all.length > 0 && all.every(s => s.hidden), e = empty.get(p);
        if (e.hidden !== !none) e.hidden = !none;   // a set of the same value is still a mutation: no loop
        if (none) e.textContent = !whole && root.pmrApp && root.pmrApp.inDash && root.pmrApp.inDash() ? 'Not available inside Dashboard: here you can listen and tune. The OpenPMR app has this page.'
          : connected() ? (root.pmrApp && root.pmrApp.far && root.pmrApp.far() ? 'Not available from here: over the line to a radio at home you can listen and tune. This works at the computer that has the radio.'
          : v.none || 'This radio’s firmware doesn’t report this feature.')
          : 'Nothing to show until a radio is connected. Connect radio, or Try the demo.';
      }
    }
    function show(addr) {
      if (addr === current) return;
      current = addr;
      const v = view(addr);
      for (const p of panes) { const h = p.dataset.view !== addr; if (p.hidden !== h) p.hidden = h; }
      doc.body.dataset.view = addr;
      doc.body.dataset.scope = SCOPE_ON_PHONE.includes(v.group) ? 'on' : 'off';
      doc.body.dataset.page = isPage(addr) ? 'on' : 'off';
      draw(); fill();
      win.scrollTo(0, 0);
      const col = doc.querySelector && doc.querySelector('.col'); if (col) col.scrollTop = 0;   // nav-strip: the view column scrolls itself
    }
    function route() {
      const want = start(win.location.hash, connected());
      if (parse(win.location.hash) !== want) win.location.replace('#' + want);
      show(want);
    }
    win.addEventListener('hashchange', route);
    onDash(() => { route(); draw(); fill(); });
    route();
    // dash-menu: wider than 40rem the side list shows only while no radio is connected (Connect radio, Try the demo);
    // Menu is menu.js's. dash-frame: the bar's clock in UTC; the link line copies #status (read once there).
    const side = () => { doc.body.dataset.side = connected() ? 'off' : 'on'; };
    side();
    const utc = $('dash-utc'), local = $('dash-local'), bat = $('m-bat'), volts = $('dash-bat');
    if (utc && win.setInterval) { const tick = () => { const d = new Date(); utc.textContent = d.toISOString().slice(11, 19) + ' UTC'; if (local) local.textContent = d.toTimeString().slice(0, 5); }; tick(); win.setInterval(tick, 1000); }
    const status = $('status'), line = $('dash-link');
    if (status && line && win.MutationObserver) {
      const copy = () => { line.textContent = status.textContent; line.title = status.textContent; };
      copy();
      new win.MutationObserver(copy).observe(status, { childList: true, characterData: true, subtree: true });
    }
    if (bat && volts && win.MutationObserver) {
      const copy = () => { volts.textContent = /\d/.test(bat.textContent) ? bat.textContent : ''; };
      copy(); new win.MutationObserver(copy).observe(bat, { childList: true, characterData: true, subtree: true });
    }
    // Once a radio answers, Connection has done its job: go to Receive (a reload keeps whatever view was open).
    const d = $('disconnect');
    if (d && win.MutationObserver) {
      new win.MutationObserver(() => {
        if (connected() && current === FIRST) win.location.hash = '#' + HOME;
        side(); fill();
      }).observe(d, { attributes: true, attributeFilter: ['hidden'] });
      const watch = new win.MutationObserver(fill);
      for (const p of panes) watch.observe(p, { attributes: true, attributeFilter: ['hidden'], subtree: true });
    }
    return { show, route, current: () => current };
  }

  const api = { AWAY, AWAY_NEAR, dash, writer, onDash, away, kept, PICS, PHONE_PICS, GROUPS, PHONE_TABS, SCOPE_ON_PHONE, DASH_TABS, BAR, SCREEN_VIEWS, isPage, HOME, FIRST, VIEWS, parse, start, view, tabOf, viewsOfTab, sectionOwner, init };
  root.PmrNav = api;
  if (typeof module !== 'undefined' && module.exports) module.exports = api;
  if (typeof document !== 'undefined' && typeof window !== 'undefined' && document.getElementById('nav-list'))
    api.page = init(document, window);
  // A row or a table wider than its box says so: it fades out at the right while there is more of it (index.html, data-more)
  function more(doc, win) {
    for (const box of doc.querySelectorAll('.wide, .ch-wrap, .dash-tabs, .subtabs')) {
      const mark = () => box.toggleAttribute('data-more', box.scrollLeft + box.clientWidth < box.scrollWidth - 2);
      box.addEventListener('scroll', mark, { passive: true });
      const size = new win.ResizeObserver(mark); size.observe(box); for (const c of box.children) size.observe(c);
      new win.MutationObserver(() => { for (const c of box.children) size.observe(c); mark(); }).observe(box, { childList: true });
    }
  }
  if (typeof document !== 'undefined' && document.querySelectorAll && typeof window !== 'undefined' && window.ResizeObserver && window.MutationObserver) more(document, window);
  // Inside another program (Dashboard) the screen's own keyboard covers the lower half: a text field goes to the upper half once touched
  if (typeof document !== 'undefined' && document.addEventListener) document.addEventListener('focusin', e => {
    const f = e.target;
    if (document.documentElement.dataset.held && f.matches && f.matches('textarea, input:not([type=checkbox], [type=radio], [type=range], [type=file], [type=button], [readonly])') && f.closest('.view') && f.getBoundingClientRect().bottom > innerHeight / 2) f.scrollIntoView({ block: 'start' });
  });
  // There the page goes back as soon as the field loses the focus, and a key pressed beside it would be let go somewhere else.
  // So a press on a key leaves the focus where it is, and the click it makes takes it away first, as the press did before:
  // the field's own change still comes ahead of what the key does. With a finger these come after the touch, in the same order.
  function keepField(doc, win) {
    let kept = null;
    const field = () => { const a = doc.activeElement; return a && a.matches && a.matches('textarea, input:not([type=checkbox], [type=radio], [type=range], [type=file], [type=button])') && a.closest('.view') ? a : null; };
    doc.addEventListener('mousedown', e => {
      kept = null;
      const on = e.target && e.target.closest && e.target.closest('button, a, label, summary, input[type=checkbox], input[type=radio], input[type=button]');
      if (!doc.documentElement.dataset.held || e.button !== 0 || !on || !field()) return;
      if (on.matches('label') && on.contains(field())) return;
      kept = field();
      e.preventDefault();
    }, true);
    win.addEventListener('click', () => { const f = kept; kept = null; if (f && doc.activeElement === f) f.blur(); }, true);
  }
  if (typeof document !== 'undefined' && document.addEventListener && typeof window !== 'undefined') keepField(document, window);
})(typeof window !== 'undefined' ? window : globalThis);
