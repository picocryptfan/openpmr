/* Other programs through the app: the app's rigctld server (app/link/src/rigctld.rs) speaks Hamlib's network protocol on
 * 127.0.0.1 and asks the page for the link work, which this answers through the page's own Session, control and PTT
 * (window.pmrRig, from app.js), so a client's key-up passes the same TX gate as the PTT button. Off by default; the
 * choice, the port and the quiet time are kept in localStorage. Only in the app: a browser has no server. Set-up: docs/rigctld.md.
 * A classic script: window.PmrRigctl in a page, a module in Node. */
(function (root) {
  'use strict';
  const O = root.Oproto || (typeof require !== 'undefined' ? require('./oproto.js') : null);
  const KEY = 'rigctld', PORT = 4532, PTT_WAIT_MS = 1000;
  // "Unkey a quiet program after", in seconds: a key-up ends when its program has sent nothing for this long. 0 is Off:
  // it ends only at the program's unkey or disconnect or the server stopping, the radio's TX timer the only time limit.
  const QUIET = [120, 300, 600, 1800, 0], QUIET_DEFAULT = 120;

  // A failed request as the server reads it (rigctld.rs, LinkErr).
  function failure(e, s) {
    if (e && e.name === 'OprotoError') return { why: 'radio', code: e.code };
    if (!s.connected) return { why: 'link' };
    if (e && /did not answer/.test(e.message)) return { why: 'timeout' };
    return { why: 'page' };
  }
  function stateOf(f) {
    const a = { rx_hz: f.rx_hz, tx_hz: f.tx_hz, mode: f.mode, flags: f.flags, filter_hz: f.filter_hz };
    if (f.power_step !== undefined) a.power_step = f.power_step;
    if (f.power_step && f.power_dw) a.power_dw = f.power_dw; // watts-app: the watts a radio in steps is set to
    if (f.drive_dw) a.drive_dw = f.drive_dw;
    if (f.step_top) a.step_top = f.step_top; // vu-steps: 2 m and 70 cm have fewer, and a percent is a share of them
    return a;
  }

  // An unkey always reaches the radio, held here or not: it locks VOX if VOX is transmitting or was within the last 10 s
  // (firmware/vox/vox.h). The radio's PTT_STATE is waited for, or the next key-up would take it for its own refusal.
  function unkey(rig, s) {
    return new Promise(resolve => {
      let timer = null;
      const done = () => { clearTimeout(timer); s.off('ptt', heard); resolve({ answer: { on: false } }); };
      const heard = p => { if (!p.on) done(); };
      s.on('ptt', heard);
      timer = setTimeout(done, PTT_WAIT_MS);
      if (!rig.stop()) done(); // nothing sent: no link
    });
  }
  // Keys or unkeys through the app's PTT; a key-up waits for the radio's PTT_STATE, and one it doesn't answer in
  // time is let go again, so it can't key late.
  function ptt(rig, s, on) {
    if (!on) return unkey(rig, s);
    if (!rig.control()) return Promise.resolve({ error: { why: 'control' } });
    return new Promise(resolve => {
      let done = false, timer = null;
      const finish = r => {
        if (done) return;
        done = true; clearTimeout(timer); s.off('ptt', heard);
        if (!r.answer) rig.ptt(false);
        resolve(r);
      };
      const heard = p => finish(p.on ? { answer: { on: true } } : { error: { why: 'refused', reason: p.reason || 0 } });
      s.on('ptt', heard);
      timer = setTimeout(() => finish({ error: { why: 'timeout' } }), PTT_WAIT_MS);
      if (s.ptt && s.ptt.on) { finish({ answer: { on: true } }); return; } // on the air already, from the app or the radio
      if (!rig.ptt(true)) finish({ error: { why: 'control' } });
    });
  }

  // One request from the server, { id, op, ... }: resolves { answer } or { error }.
  async function answer(rig, req) {
    const s = rig.session();
    if (!s || !s.connected) return { error: { why: 'link' } };
    const needsControl = req.op === 'set_state' || req.op === 'set_setting';
    if (needsControl && !rig.control()) return { error: { why: 'control' } };
    try {
      switch (req.op) {
        case 'state': return { answer: stateOf(await s.getState()) };
        case 'set_state': {
          const st = await s.setState(req.fields);
          if (rig.sayPower) rig.sayPower(req.fields, st); // Hamlib has no way to tell its program why the step is higher: the page does
          return { answer: stateOf(st) };
        }
        case 'meters': {
          const m = s.meters;
          if (!m) return { answer: {} };
          return { answer: { signal_dbm_x10: m.signal_dbm_x10, fwd_dw: m.fwd_dw, swr_x100: m.swr_x100,
            age_ms: Math.max(0, Math.round(s.now() - s.metersAt)) } };
        }
        case 'ptt': return await ptt(rig, s, !!req.on);
        case 'get_setting': return { answer: { value: (await s.request(O.T.SET_GET, { item: req.item }, [O.T.SETTING])).value } };
        case 'set_setting': return { answer: { value: (await s.request(O.T.SET_VALUE, { item: req.item, value: req.value }, [O.T.SETTING])).value } };
        default: return { error: { why: 'page' } };
      }
    } catch (e) { return { error: failure(e, s) }; }
  }

  function load(store) {
    const off = { on: false, port: PORT, quiet: QUIET_DEFAULT };
    try {
      const k = JSON.parse(store.getItem(KEY) || '{}') || {};
      return { on: k.on === true, port: +k.port || PORT, quiet: QUIET.includes(k.quiet) ? k.quiet : QUIET_DEFAULT };
    } catch (e) { return off; }
  }

  // The setting in This app: a box to turn the server on, its port and the quiet time.
  function setup(doc, core, rig, store) {
    const box = doc.getElementById('rigctld');
    if (!box || !core) return null;
    const on = doc.getElementById('rigctld-on'), port = doc.getElementById('rigctld-port'), text = doc.getElementById('rigctld-text');
    const quiet = doc.getElementById('rigctld-quiet');
    const kept = load(store);
    on.checked = kept.on; port.value = kept.port;
    if (quiet) quiet.value = String(kept.quiet);
    const quietSecs = () => { const q = quiet ? +quiet.value : kept.quiet; return QUIET.includes(q) ? q : QUIET_DEFAULT; };
    box.hidden = false;
    const save = () => { try { store.setItem(KEY, JSON.stringify({ on: on.checked, port: +port.value || PORT, quiet: quietSecs() })); } catch (e) { /* storage off */ } };
    async function apply() {
      if (!on.checked) {
        await core.invoke('rigctld_stop').catch(() => {});
        text.textContent = 'Off. Other programs can\'t reach the radio through the app.';
        return;
      }
      const p = Math.round(+port.value);
      if (!(p >= 1024 && p <= 65535)) { text.textContent = 'Pick a port from 1024 to 65535.'; return; }
      const requests = new core.Channel();
      requests.onmessage = req => answer(rig, req).then(r =>
        core.invoke('rigctld_reply', { id: req.id, answer: r.answer || null, error: r.error || null })
          .then(unkey => { if (unkey === true) rig.ptt(false); }) // a key-up answered after the server gave up on it
          .catch(() => {}));
      try {
        const got = await core.invoke('rigctld_start', { port: p, quiet: quietSecs(), requests });
        text.textContent = 'On at 127.0.0.1:' + got + '. In Hamlib, pick "NET rigctl" (model 2) with that address.';
      } catch (e) {
        text.textContent = 'Could not start: ' + (e && e.message ? e.message : e) + '. Is another program on that port?';
      }
    }
    on.addEventListener('change', () => { save(); apply(); });
    port.addEventListener('change', () => { save(); if (on.checked) apply(); });
    // From the next key-up, without a restart: a restart would drop every program and end a key-up on the air.
    if (quiet) quiet.addEventListener('change', () => { save(); if (on.checked) core.invoke('rigctld_quiet', { quiet: quietSecs() }).catch(() => {}); });
    apply();
    return { apply };
  }

  const api = { answer, load, setup, PORT, KEY, QUIET };
  if (typeof module !== 'undefined' && module.exports) module.exports = api;
  else {
    root.PmrRigctl = api;
    const core = root.__TAURI__ && root.__TAURI__.core;
    if (core && root.pmrRig) setup(root.document, core, root.pmrRig, root.localStorage);
  }
})(typeof window !== 'undefined' ? window : globalThis);
