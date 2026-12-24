/* SPDX-License-Identifier: GPL-3.0-or-later
 * PMR-171 open firmware web app: refuses to run inside another site's page (sec-fixes-3). The page can key the radio, so
 * another site must not be able to show it under a picture of its own and lead the visitor's clicks. A server would say
 * so with a header; GitHub Pages sends none and a policy in the page can't, so this script, the page's first, does it:
 * framed, it takes the browser's ports away, stops the rest of the page from loading and shows a link to the page by
 * itself. A window of its own, a file on this computer and the desktop app are never framed. */
(function (root) {
  'use strict';
  const framed = w => w.top !== w.self;
  function refuse(w) {
    for (const k of ['serial', 'usb', 'bluetooth', 'hid']) {
      try { Object.defineProperty(w.navigator, k, { value: undefined, configurable: false }); } catch (e) { /* not in this browser */ }
    }
    w.stop();   // nothing after this script is read or run
    const d = w.document, el = (tag, text) => { const e = d.createElement(tag); if (text) e.textContent = text; return e; };
    const url = w.location.href.split('#')[0].split('?')[0], body = el('body'), p = el('p'), a = el('a', 'Open OpenPMR by itself');
    a.href = url; a.target = '_blank'; a.rel = 'noopener noreferrer';
    p.append(a, el('span', ' (' + url + ')'));
    body.append(el('h1', 'OpenPMR does not run inside another page'),
      el('p', 'Another site is showing this page inside its own. It can control a radio, so here it opens no port and sends nothing.'), p);
    for (const old of d.querySelectorAll('body')) old.remove();
    d.documentElement.append(body);
  }
  if (typeof module !== 'undefined' && module.exports) module.exports = { framed, refuse };
  else if (framed(root)) refuse(root);
})(typeof window !== 'undefined' ? window : globalThis);
