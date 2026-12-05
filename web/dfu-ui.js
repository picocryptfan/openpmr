/* The Update the radio section: one guided flow behind one button. Restart into the updater, connect to it, back up
 * (by itself), write and check, done (the page connects to the radio again by itself). The order and the reasons a
 * button is shut are in dfu-flow.js, the work and its guards in dfu.js; this file only draws and asks. */
(function () {
  const D = window.PmrDfu, F = window.PmrFlow;
  const $ = id => document.getElementById(id);
  const li = (t, bad) => { const e = document.createElement('li'); e.textContent = (bad ? 'Refused: ' : '') + t; return e; };
  const when = t => new Date(t).toLocaleString();
  let flow = null, store = null, session = null, builtIn = null, fw = null, fwWhy = '';
  let busy = false, writing = false, asked = false, skipRestart = false, done = false, searching = false, askTimer = null;

  const say = t => { $('dfu-why').textContent = t; };
  const serialOpen = () => !!(session && session.connected);
  const linked = () => serialOpen() && !!window.Oproto && session.access === window.Oproto.Access.CONTROL;
  const dfu = () => flow && flow.dfu;
  function state() {
    const d = dfu();
    return { usb: !!navigator.usb, busy, writing, store: !!store, serialOpen: serialOpen(), linked: linked(), asked, skipRestart,
      dfu: d ? { backup: d.backup, phase: d.phase } : null, unfinished: !!(flow && flow.markHere()), fw, fwWhy, done };
  }
  function recover(e) {
    const n = $('dfu-recover');
    n.hidden = !e;
    n.textContent = e ? [e.state, e.recover].filter(Boolean).join(' ') : '';
  }
  function button(id, b, label) {
    const n = $(id);
    n.disabled = b.disabled; n.title = b.why;
    if (label) n.textContent = label;
  }
  const WORDS = {
    restart: 'Step 1 of 4. With the radio connected here and in control, press the button, then press ▶ on the radio ' +
      'to say yes. The radio leaves this page\'s link and restarts into its updater.',
    connect: 'Step 2 of 4. Press "Connect to the updater". The first time, a window opens: pick "DFU in FS Mode" in it, ' +
      'then Connect. After that the page finds it by itself.',
    backup: 'Step 3 of 4. The page is backing up what is on the radio. The backup is kept in this browser and saved ' +
      'to your Downloads folder.',
    write: 'Step 4 of 4. Keep the cable in and the radio on until the page says it\'s done.',
    done: 'Done. The radio restarts into the new firmware, and this page connects to it again by itself.',
  };
  function update() {
    const v = F.view(state());
    for (const n of $('dfu-steps').children) {
      const k = F.STEPS.indexOf(n.dataset.step) + 1;
      n.className = k < v.number ? 'done' : k === v.number ? 'now' : '';
      if (k === v.number) n.setAttribute('aria-current', 'step'); else n.removeAttribute('aria-current');
    }
    $('dfu-say').textContent = WORDS[v.step];
    button('dfu-ask', v.ask); button('dfu-skip', v.skip); button('dfu-connect', v.connect); button('dfu-backup', v.backup);
    button('dfu-write', v.write, 'Write ' + (fw && fw.ok ? fw.label : 'the firmware') + ' and check it');
    button('dfu-leave', v.leave, done ? 'Close' : 'Leave without writing');
    $('dfu-ask').hidden = $('dfu-skip').hidden = v.step !== 'restart';
    $('dfu-connect').hidden = v.step !== 'connect';
    $('dfu-backup').hidden = v.step !== 'backup';
    $('dfu-write').hidden = v.step !== 'write';
    const main = v.main && v[v.main];
    $('dfu-off').textContent = main && main.disabled ? main.why : '';
    $('dfu-leave-why').textContent = v.leave.disabled ? v.leave.why : '';
    $('dfu-start').disabled = !navigator.usb || !flow;
    $('dfu-start').title = navigator.usb ? '' : v.ask.why;
    $('dfu-start-why').textContent = navigator.usb ? '' : v.ask.why;
    $('dfu-fw').replaceChildren(fwLine());
  }
  function fwLine() {
    const s = document.createElement('span');
    if (fw && fw.ok) s.append('Firmware to write: ' + fw.label + (fw === builtIn ? ', which came with this app.' : ' (your file).'));
    else s.append(fwWhy || 'Looking for the firmware that came with this app...');
    if (builtIn && builtIn.ok && fw !== builtIn) {
      const b = document.createElement('button');
      b.type = 'button'; b.textContent = 'Use ' + builtIn.label + ' instead';
      b.addEventListener('click', () => { fw = builtIn; fwWhy = ''; $('dfu-checks').replaceChildren(); update(); });
      s.append(' ', b);
    }
    return s;
  }
  function progress(text, d, t) {
    const p = $('dfu-progress');
    p.hidden = false; p.max = t || 1; p.value = d;
    say(text + ': ' + Math.round(100 * d / (t || 1)) + '%');
  }
  function link(rec) {
    const a = document.createElement('a');
    a.href = URL.createObjectURL(new Blob([rec.bytes], { type: 'application/octet-stream' }));
    a.download = rec.name; a.textContent = 'Download ' + rec.name;
    return a;
  }
  function row(rec, lead) {
    const e = document.createElement('li');
    e.append(lead + ': ', link(rec), ' (' + when(rec.time) + '; ' + (rec.bootable ? 'startable' : 'not startable: ' + rec.why) +
      (rec.serial ? '; radio ' + rec.serial : '') + ')');
    return e;
  }
  // the kept backups: the newest startable one of this radio first, its others, then other radios' (not offered)
  async function drawKept() {
    if (!flow) return;
    const plan = await flow.refresh();
    if (!plan) return;
    const rows = [];
    if (plan.offer) rows.push(row(plan.offer, 'Newest startable backup, the one to keep'));
    for (const r of plan.others) rows.push(row(r, 'Older, or not startable'));
    for (const r of plan.foreign) rows.push(row(r, 'From another radio, not offered for this one'));
    $('dfu-kept').replaceChildren(...rows);
  }
  function show(open) { $('dfu-flow').hidden = !open; $('dfu-start').hidden = open; }
  function reset() {
    asked = skipRestart = done = false; clearTimeout(askTimer);
    $('dfu-progress').hidden = true; recover(null);
  }
  async function run(work) {
    busy = true; update();
    try { await work(); } finally { busy = false; writing = false; update(); }
  }

  // the radio comes back on its usual link after a restart: try for up to 90 s
  async function reconnect() {
    if (!window.pmrApp || !navigator.serial) return;
    for (let i = 0; i < 45 && !serialOpen(); i++) {
      if (await window.pmrApp.reconnect().catch(() => false)) return;
      await new Promise(r => setTimeout(r, 2000));
    }
    if (!serialOpen()) say('The radio hasn\'t come back on its usual link. Turn it off and on, then press Connect at the top of the page.');
  }

  async function connectTo(dev) {
    recover(null);
    try {
      const r = await flow.connect(dev);
      await drawKept();
      if (r.unfinished) {
        $('dfu-details').open = true;
        say('A write started ' + when(r.unfinished.time) + ' didn\'t finish, so the radio can\'t start yet. ' + (r.before ?
          'The backup from before it, ' + r.before.name + ', is kept (under Details). Write the update again, or write ' +
          'that backup back with "Use another file".' :
          'No backup of this radio is kept in this browser: write the update again, or the backup file you saved.'));
        return;
      }
      say('Connected to the updater.');
    } catch (e) { flow.dfu = null; say('Couldn\'t use the updater: ' + e.message); return; }
    await backup();
  }
  async function backup() {
    recover(null);
    try {
      const rec = await flow.backup((d, t) => progress('Backing up', d, t));
      $('dfu-saved').replaceChildren(link(rec));
      $('dfu-progress').hidden = true;
      say('Backed up: ' + rec.name + ' is in your Downloads folder and kept in this browser' +
        (store.persistent ? '' : ' until the tab closes') + (rec.bootable ? '' : ' (not startable: ' + rec.why + ')') + '.');
      await drawKept();
    } catch (e) { say('The backup failed: ' + e.message + '. Press "Back up again".'); recover(e); }
  }
  // after the radio says yes: wait for its usual link to go, then for an updater this browser knows
  async function search() {
    if (searching || dfu() || !flow) return;
    searching = true;
    try {
      const dev = await flow.waitForUpdater(60000, () => !!dfu() || (!asked && !skipRestart) || busy);
      if (dev && !dfu() && !busy) await run(() => connectTo(dev));
    } finally { searching = false; }
  }

  $('dfu-start').addEventListener('click', () => { reset(); show(true); update(); });

  $('dfu-ask').addEventListener('click', () => run(async () => {
    recover(null);
    try {
      const r = await D.askUpdater(session, writing);
      say(r.words);
      if (r.ok) {
        asked = true;
        clearTimeout(askTimer);
        askTimer = setTimeout(() => { if (asked && serialOpen()) { asked = false; say('The radio didn\'t restart. Press the button ' +
          'again, then press ▶ on the radio within 30 seconds.'); update(); } }, 35000);
      }
    } catch (e) { say(e.message); }
  }));

  $('dfu-skip').addEventListener('click', () => { skipRestart = true; say('Looking for the updater...'); update(); search(); });

  $('dfu-connect').addEventListener('click', () => run(async () => {
    let dev;
    try { dev = await flow.pick(); } catch (e) {
      say(e.name === 'NotFoundError' ? 'Nothing picked. Is the radio in its updater, with the cable in? Pick "DFU in FS Mode".' :
        'Couldn\'t open the list: ' + e.message);
      return;
    }
    await connectTo(dev);
  }));

  $('dfu-backup').addEventListener('click', () => run(backup));

  $('dfu-write').addEventListener('click', () => { writing = true; run(async () => {
    recover(null);
    const names = { erase: 'Erasing', write: 'Writing', verify: 'Checking', vectors: 'Writing the start of the firmware' };
    try {
      await flow.write(fw.img, p => progress(names[p.step], p.done, p.total));
      done = true; $('dfu-progress').hidden = true;
      say('Written and checked. The radio is restarting into ' + fw.label + '.');
    } catch (e) {
      if (flow.written) { done = true; say('Written and checked, but the restart didn\'t go: turn the radio off and on.'); }
      else { say('Stopped: ' + e.message + '.'); recover(e); }
    }
    await drawKept();
  }).then(() => { if (done) reconnect(); }); });

  $('dfu-leave').addEventListener('click', () => run(async () => {
    const wasIn = !!dfu();
    try { await flow.leave(); } catch (e) { say('Stopped: ' + e.message + '.'); recover(e); return; }
    reset(); show(false);
    say(wasIn ? 'Nothing was written. The radio restarts as it was; if it doesn\'t within a minute, turn it off and on.' : '');
    if (wasIn) reconnect();
  }));

  $('dfu-other').addEventListener('click', ev => { ev.preventDefault(); $('dfu-file').click(); });
  $('dfu-file').addEventListener('change', async ev => {
    const f = ev.target.files[0];
    if (!f) return;
    const c = D.checkImage(new Uint8Array(await f.arrayBuffer()));
    const list = [li(f.name + ': ' + c.info.size + ' bytes' + (c.ok ? ', sectors 1 to ' + c.info.lastSector : ''))];
    if (c.ok && c.info.size === D.APP_END - D.APP_BASE) list.push(li('A backup of sectors 1-9: it goes back with the same ' +
      'checks and the same order as an update.'));
    for (const e of c.errs) list.push(li(e, true));
    $('dfu-checks').replaceChildren(...list);
    if (c.ok) { fw = { ok: true, label: f.name, img: c.padded }; fwWhy = ''; }
    else { fw = null; fwWhy = f.name + ' can\'t be written: ' + c.errs.join(' '); $('dfu-details').open = true; }
    ev.target.value = '';
    show(true); update();
  });

  const views = window.pmrViews || {};
  window.pmrViews = Object.assign({}, views, {
    connected(s) { if (views.connected) views.connected(s); session = s; s.on('access', update); update(); },
    closed() {
      if (views.closed) views.closed();
      session = null; update();
      if (asked) { say('The radio left its link. Waiting for its updater...'); search(); }
    },
  });

  if (navigator.usb) navigator.usb.addEventListener('disconnect', ev => {
    const d = dfu();
    if (d && ev.device === d.dev && !busy) { flow.dfu = null; say('The updater went away. Connect again to go on.'); update(); }
  });

  // the firmware that came with the app: firmware/manifest.json and the file it names, next to index.html
  (async () => {
    try {
      if (location.protocol === 'file:') throw new Error('opened from disk');   // no fetch there; the start scripts serve it
      const r = await fetch('firmware/manifest.json', { cache: 'no-store' });
      if (!r.ok) throw new Error('none');
      const m = await r.json();
      const file = F.manifestFile(m);
      const b = file ? await fetch('firmware/' + file, { cache: 'no-store' }) : null;
      const bytes = b && b.ok ? new Uint8Array(await b.arrayBuffer()) : null;
      const c = await F.checkBuiltIn(D, m, bytes);
      if (c.ok) { builtIn = c; if (!fw) fw = c; }
      else if (!fw) fwWhy = c.errs.join(' ') + ' Use another file.';
    } catch (e) {
      if (!fw) fwWhy = 'No firmware came with this copy of the app. Use another file.';
    }
    update();
  })();

  D.openStore(window.indexedDB).then(async s => {
    store = s;
    flow = new F.Flow(D, { usb: navigator.usb, store: s, save: rec => link(rec).click() });
    await drawKept();                                    // the kept backups survive a closed tab
    if (flow.mark) {
      show(true); $('dfu-details').open = true; skipRestart = true;
      say('A write started ' + when(flow.mark.time) + ' didn\'t finish, so the radio may start only its updater. Its ' +
        'backup from before is kept (under Details). With the radio in its updater (see Details), connect and write the ' +
        'update again.');
    }
    update();
  });
  update();
})();
