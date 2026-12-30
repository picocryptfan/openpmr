/* The page's own yes-or-no question, for everything the page asks before it does something. The browser's confirm, alert
 * and prompt are not used: in the desktop app its dialog plugin replaces confirm with one that answers later, and code
 * that didn't wait went on with no yes (test.13 to test.15). A page's script, and in Node for web/test.
 *   if (!(await window.pmrAsk('What happens, in full?', 'Write the firmware'))) return;
 * Yes is a press on the button that names what it does. Cancel has the focus; Escape, a closed dialog, a page without
 * <dialog> and a question asked while another is open are a no. The page runs on behind the question, so what it was
 * about may have changed by the yes: compare with pmrAsk.same before going on. */
(function (root) {
  'use strict';
  const NO = -1, EARLY_MS = 400;   // a double click's second press must not land on the yes that just appeared

  // doc: the page's document (the <dialog id="question"> of index.html); win: where the keys are heard
  function make(doc, win, now) {
    const $ = id => doc.getElementById(id);
    let done = null;   // answers the open question, null when none is open

    // choices: the words on the buttons beside Cancel. The number of the one pressed, or -1 for a no.
    function pick(words, choices, title) {
      const box = $('question');
      if (done || !box || typeof box.showModal !== 'function') return Promise.resolve(NO);
      return new Promise(resolve => {
        const at = now();
        const finish = n => {
          if (done !== finish) return;
          done = null;
          if (box.open) box.close();   // gives the focus back to what had it
          resolve(n);
        };
        $('ask-title').textContent = title || choices[0] + '?';
        $('ask-words').textContent = words;
        $('ask-yes').replaceChildren(...choices.map((c, n) => {
          const b = doc.createElement('button');
          b.type = 'button'; b.textContent = c;
          b.onclick = () => { if (now() - at >= EARLY_MS) finish(n); };
          return b;
        }));
        $('ask-no').onclick = () => finish(NO);
        box.onclose = () => { if (!box.open) finish(NO); };   // told late: the next question may be open by then
        done = finish;
        try { box.showModal(); } catch (e) { finish(NO); return; }
        const w = $('ask-words');
        if (w.scrollHeight > w.clientHeight) w.tabIndex = 0; else w.removeAttribute('tabindex');   // long words scroll by the keys too
        $('ask-no').focus();
      });
    }
    const ask = (words, yes, title) => pick(words, [yes], title).then(n => n === 0);

    // While a question is open no key reaches the page: Space there would key PTT and the arrows would tune. Escape is a
    // no and goes on to the one stop (txstop.js), as everywhere; facekeys-ui.js leaves a key alone that is used already.
    win.addEventListener('keydown', e => {
      if (!done) return;
      if (e.key === 'Escape') { e.preventDefault(); done(NO); return; }
      e.stopImmediatePropagation();
      if (e.key === 'Tab') return;
      if (e.repeat && (e.key === 'Enter' || e.key === ' ')) { e.preventDefault(); return; }   // the key that opened it, still held
      if (!$('question').contains(e.target)) { e.preventDefault(); $('ask-no').focus(); }
    }, true);

    // Whether two lists hold the same things in the same order: what a question was about, before it and after the yes
    const same = (a, b) => a.length === b.length && a.every((x, i) => Object.is(x, b[i]));
    return Object.assign(ask, { pick, same, isOpen: () => !!done });
  }

  if (root.document && root.document.getElementById) root.pmrAsk = make(root.document, root, () => Date.now());
  if (typeof module !== 'undefined' && module.exports) module.exports = { make, EARLY_MS };
})(typeof window !== 'undefined' ? window : globalThis);
