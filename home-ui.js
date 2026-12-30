/* My radio at home (app/link/src/road.rs), in Connection: this device is paired once with the app on the computer at home, by
 * its address and the code it shows, and is known by a name from then on. Connect goes there over an encrypted line. What
 * may be done from here is decided at home: listening and tuning. Only in the app: a browser can't open the line.
 */
(function (root) {
  'use strict';
  const digits = s => String(s).replace(/[\s-]/g, '');
  // Why the fields can't be sent yet, or ''. A radio that is paired already (known) can be given a new address without a code.
  const moves = (name, code, known) => !digits(code) && (known || []).includes(name.trim());
  function lacks(name, address, code, known) {
    if (!name.trim()) return 'Give the radio at home a name first, such as "House".';
    if (!address.trim()) return 'Type the address that the app at home shows beside its switch.';
    if (!moves(name, code, known) && !/^\d{8}$/.test(digits(code))) return 'The code has 8 digits. At home, press Add a device in the app to see one.';
    return '';
  }

  // Control stays at home for a while after a key-up or a hand on the radio there: how long still, in seconds.
  const waitText = s => (s > 0 ? 'Your radio was used at home. Tuning from here in ' + Math.floor(s / 60) + ':' + String(s % 60).padStart(2, '0') + '.'
    : 'You can ask for control again now.');
  const BACK_HOME = 'Your radio was used at home, so control went back there. Press Ask for control to see when you can tune from here.';
  // Counts an ACCESS's wait down in put(text), a second at a time; the next ACCESS, or null, ends it.
  function counter(put, clock) {
    const c = clock || { now: () => Date.now(), later: f => setTimeout(f, 1000), drop: t => clearTimeout(t) };
    let timer = null;
    return f => {
      if (timer !== null) c.drop(timer);
      timer = null;
      if (!f || f.access !== 0 || f.reason !== 6) return;   // 0: Access.LISTEN, 6: taken back (oproto.js)
      if (!f.wait) { put(BACK_HOME); return; }
      const end = c.now() + f.wait * 1000;
      const step = () => {
        const left = Math.max(0, Math.ceil((end - c.now()) / 1000));
        timer = left ? c.later(step) : null;
        put(waitText(left));
      };
      step();
    };
  }

  function setup(doc, core, app) {
    const el = id => doc.getElementById(id), box = el('home-radio');
    if (!box || !core) return null;
    box.hidden = false;
    const text = el('home-text'), list = el('home-list'), pair = el('home-pair');
    const say = t => { text.textContent = t; };
    const errText = e => (e && e.message ? e.message : String(e));
    let known = [];
    function show(names) {
      known = names;
      list.replaceChildren(...names.map(name => {
        const li = doc.createElement('li'), who = doc.createElement('strong'), keys = doc.createElement('div');
        const go = doc.createElement('button'), gone = doc.createElement('button');
        who.textContent = name;
        keys.className = 'row';
        go.type = gone.type = 'button';
        go.textContent = 'Connect';
        go.setAttribute('aria-label', 'Connect to ' + name);
        go.addEventListener('click', () => app().connectTo({ home: name, vid: 'home', pid: name }));
        gone.textContent = 'Forget';
        gone.setAttribute('aria-label', 'Forget ' + name);
        gone.addEventListener('click', () => core.invoke('home_forget', { name }).then(show, e => say(errText(e))));
        keys.append(go, gone);
        li.append(who, keys);
        return li;
      }));
    }
    async function add() {
      const name = el('home-name').value, address = el('home-address').value, code = el('home-code').value;
      const no = lacks(name, address, code, known), move = moves(name, code, known);
      if (no) return say(no);
      pair.disabled = true;
      if (!move) say('Asking the computer at home...');
      try {
        const got = await core.invoke('home_pair', { name: name.trim(), address: address.trim(), code: digits(code) });
        show(got.homes || got);
        el('home-code').value = '';
        say(got.note ? got.note : move ? 'Saved. Connect beside its name goes to that address now.' : 'Paired. Press Connect beside its name. To tune from here, tick "May tune" for this device in the app at home.');
      } catch (e) { say(errText(e)); }
      pair.disabled = false;
    }
    pair.addEventListener('click', add);
    core.invoke('home_list', {}).then(show, e => say(errText(e)));
    // for Connect (app.js): what the app has now; none when it can't say
    const names = () => core.invoke('home_list', {}).then(l => (Array.isArray(l) ? l : []), () => []);
    const count = counter(t => { el('access-text').textContent = t; });
    return { show, add, names, count };
  }

  const api = { setup, lacks, waitText, counter };
  if (typeof module !== 'undefined' && module.exports) module.exports = api;
  else root.pmrHome = setup(document, root.__TAURI__ && root.__TAURI__.core, () => root.pmrApp);
})(typeof window !== 'undefined' ? window : globalThis);
