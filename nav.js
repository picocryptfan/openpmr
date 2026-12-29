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
    { id: 'radio', name: 'Radio', groups: ['settings', 'radio'] },
  ];
  const SCOPE_ON_PHONE = ['operate', 'digital'];   // the phone shows the scope above these groups' views only
  const HOME = 'operate/receive', FIRST = 'radio/connection';
  // dash-frame: the bar's dashboards (docs/app-dashboard.md § 1), Radio first as the way back. Each opens today's view
  // for it until its own dashboard job; the other views stay in the side list, shown or hidden by Menu.
  const DASH_TABS = [
    { name: 'Radio', addr: HOME }, { name: 'FT8', addr: 'digital/ft8' }, { name: 'JS8', addr: 'digital/js8' },
    { name: 'Text', addr: 'digital/keyboard' }, { name: 'CW', addr: 'operate/cw' }, { name: 'Pictures', addr: 'digital/pictures' },
  ];
  // dash-menu: a page (any view but the dashboards, the front panel and the decoders) takes the area under the bar
  // wider than 40rem, as Settings takes the radio's whole screen (docs/app-dashboard.md § 3): body[data-page="on"].
  const SCREEN_VIEWS = DASH_TABS.map(t => t.addr).concat(['operate/panel', 'digital/decoders']);

  const VIEWS = [];
  for (const g of GROUPS) for (const v of g.views) VIEWS.push(Object.assign({ addr: g.id + '/' + v.id, group: g.id, name: v.name, sections: v.sections }, v.none ? { none: v.none } : {}));
  const byAddr = new Map(VIEWS.map(v => [v.addr, v]));

  // An address ("#digital/ft8", "digital/ft8") -> the view's address, or null when no view has it.
  function parse(hash) {
    const a = String(hash || '').replace(/^#/, '').trim().toLowerCase();
    return byAddr.has(a) ? a : null;
  }
  // The view to show: the address when it names one, else Connection before a radio and Receive with one.
  const start = (hash, connected) => parse(hash) || (connected ? HOME : FIRST);
  const view = addr => byAddr.get(addr) || null;
  const tabOf = group => PHONE_TABS.find(t => t.groups.includes(group));
  const viewsOfTab = tab => VIEWS.filter(v => tab.groups.includes(v.group));
  const sectionOwner = id => VIEWS.filter(v => v.sections.includes(id)).map(v => v.addr);
  const isPage = addr => byAddr.has(addr) && !SCREEN_VIEWS.includes(addr);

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
      const mine = viewsOfTab(tab);
      tabs.hidden = mine.length < 2;
      for (const w of mine) { const i = link(w.addr, w.name); if (w.addr === current) i.setAttribute('aria-current', 'page'); tabs.appendChild(i); }
      bar.textContent = '';
      for (const t of PHONE_TABS) {
        const first = viewsOfTab(t)[0].addr, i = link(first, t.name);
        if (t === tab) i.setAttribute('aria-current', 'page');
        bar.appendChild(i);
      }
      if (dash) {
        dash.textContent = '';
        for (const t of DASH_TABS) { const i = link(t.addr, t.name); if (t.addr === current) i.setAttribute('aria-current', 'page'); dash.appendChild(i); }
      }
    }
    // A view whose every section is hidden (a capability the radio doesn't report) says so in one line.
    function fill() {
      for (const p of panes) {
        const v = view(p.dataset.view), all = v ? v.sections.map($).filter(Boolean) : [];
        const none = all.length > 0 && all.every(s => s.hidden), e = empty.get(p);
        if (e.hidden !== !none) e.hidden = !none;   // a set of the same value is still a mutation: no loop
        if (none) e.textContent = connected() ? (root.pmrApp && root.pmrApp.far && root.pmrApp.far() ? 'Not available from here: over the line to a radio at home you can listen and tune. This works at the computer that has the radio.'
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
    route();
    // dash-menu: wider than 40rem the side list shows only while no radio is connected (Connect radio, Try the demo);
    // Menu is menu.js's. dash-frame: the bar's clock in UTC; the link line copies #status (read once there).
    const side = () => { doc.body.dataset.side = connected() ? 'off' : 'on'; };
    side();
    const utc = $('dash-utc');
    if (utc && win.setInterval) { const tick = () => { utc.textContent = new Date().toISOString().slice(11, 19) + ' UTC'; }; tick(); win.setInterval(tick, 1000); }
    const status = $('status'), line = $('dash-link');
    if (status && line && win.MutationObserver) {
      const copy = () => { line.textContent = status.textContent; line.title = status.textContent; };
      copy();
      new win.MutationObserver(copy).observe(status, { childList: true, characterData: true, subtree: true });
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

  const api = { GROUPS, PHONE_TABS, SCOPE_ON_PHONE, DASH_TABS, SCREEN_VIEWS, isPage, HOME, FIRST, VIEWS, parse, start, view, tabOf, viewsOfTab, sectionOwner, init };
  root.PmrNav = api;
  if (typeof module !== 'undefined' && module.exports) module.exports = api;
  if (typeof document !== 'undefined' && typeof window !== 'undefined' && document.getElementById('nav-list'))
    api.page = init(document, window);
})(typeof window !== 'undefined' ? window : globalThis);
