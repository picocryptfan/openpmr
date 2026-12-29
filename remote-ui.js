/* "Let my other devices use this radio" (app/link/src/remote.rs): the switch, the pairing code and the list in This app, and
 * the line that says who is connected, on every page, with the one key that cuts them off. The app's server holds all of
 * it; the page only shows its state and passes presses on. Only in the app: a browser has no server.
 */
(function (root) {
  'use strict';
  const FAST_MS = 1000, SLOW_MS = 3000;

  const when = s => (s ? new Date(s * 1000).toLocaleString([], { dateStyle: 'medium', timeStyle: 'short' }) : 'never');
  const spaced = c => c.slice(0, 4) + ' ' + c.slice(4);
  const minutes = s => Math.floor(s / 60) + ':' + String(s % 60).padStart(2, '0');

  // The line on every page: which device ended a sending and when, until its Close is pressed; who is connected, and who
  // has the dial.
  function barText(st) {
    const here = st.devices.filter(d => d.here);
    if (st.stopped) return st.stopped + ' stopped what this radio was sending, ' + when(st.stopped_s) + '. ' + barText({ ...st, stopped: '' });
    if (!here.length) return '';
    const tuning = here.find(d => d.tuning);
    return here.map(d => d.name).join(', ') + (here.length === 1 ? ' is' : ' are') + ' connected to this radio'
      + (tuning ? '. ' + tuning.name + ' has control: a change made on the radio itself, or Ask for control here, takes it back.' : ', listening.');
  }
  // A connection was turned away a moment ago, since others held the places for it (app/link/src/remote.rs MAX_FAR, MAX_CONNS).
  const FULL = { far: ' Connections from outside this home network, by no device of yours that is known here, hold all the places kept for such. Pairing at home still works, '
      + 'but one of your devices that connects from away may be turned away: try it again in a minute.',
    all: ' Connections by no device of yours that is known here hold all the places for new ones, so a new device may be turned away: try it again in a minute. '
      + 'If this goes on, turn this off until you need it. The connections may come from your home network or from outside it.' };
  const fullText = st => FULL[st.full] || '';
  // In place of a code that could not work (app/link/src/near.rs address).
  const NO_CARD = 'No new device can be added now: this computer has no plain Wi-Fi or cable connection to a home network. Connect it to your Wi-Fi, or plug in a network cable. '
    + 'If it is connected already, it reaches the network through a virtual switch, a network bridge or a VPN alone, or its address isn\'t a home network\'s: pairing needs the Wi-Fi or cable connection itself.';
  function stateText(st) {
    if (st.trouble) return 'Could not start: ' + st.trouble;
    if (!st.on) return 'Off. No other device can reach the radio.';
    if (st.no_card) return 'On, port ' + st.port + '. The devices listed here still get in, and no new one can pair now.' + fullText(st);
    return 'On, at ' + (st.address || "this computer's address") + ', port ' + st.port + '. Only the devices listed here get in.' + fullText(st);
  }
  // Why no device can tune now (app/link/src/hub.rs holds_off): a word, or the settings row in the way by its id. Nothing while
  // no device may tune anyway.
  const HOLDS = { update: "the radio's firmware is being updated.", sending: 'the radio is sending, or a schedule or automatic replies run.',
    program: 'a program is connected, under Other programs.', unknown: "the radio hasn't said yet whether it is set to send by itself." };
  const ROWS = { 4127: 'the CW beacon', 16928: 'the APRS beacon', 16932: 'the KISS TNC', 16890: 'VOX', 16793: 'PTT by USB RTS' };
  function holdsText(st) {
    if (!st.on || !st.holds_off || !st.devices.some(d => d.level === 'tune' && !d.cut)) return '';
    return 'Your other devices can listen but not tune now: ' + (HOLDS[st.holds_off]
      || (ROWS[st.holds_off] || 'a setting that lets the radio send by itself') + ' is on. Turn it off in Radio settings to let them tune.');
  }
  // A device that isn't near was refused (app/link/src/near.rs); the code itself is still good.
  const FAR = 'A device that is not on this home network asked to pair, and was refused. Both devices have to be on the same home network to pair. '
    + "If it wasn't yours, nothing got in. If it was, put it on this computer's Wi-Fi or cable network, with no VPN in between, and press Pair there again. If it is on it already, one of the two "
    + 'may reach it through a virtual switch or a network bridge, as computers with virtual machines do: pairing needs a plain Wi-Fi or cable connection.';
  function codeText(st) {
    if (st.on && st.no_card) return NO_CARD;
    if (st.code) return 'On the other device, type this code within ' + minutes(st.code_s) + ': ' + spaced(st.code) + '. It works once, with both devices on this home network.'
      + (st.code_far ? ' ' + FAR : '');
    return { used: 'Paired. The new device can listen; tick "May tune" to let it do more.',
      wrong: 'That code is dead: three tries were wrong, or the line broke. If you didn\'t type it wrong, somebody else on this network may have tried it. Show a new one to try again.',
      far: 'That code ran out. ' + FAR,
      old: 'That code ran out. Show a new one to try again.' }[st.code_fate] || '';
  }
  const deviceText = d => (d.cut ? 'Cut off: it stays out until you let it back in.' : d.here ? 'Connected now.' : 'Last connected: ' + when(d.seen_s) + '.')
    + ' Paired ' + when(d.paired_s) + '.';

  function setup(doc, core, clock) {
    const $ = id => doc.getElementById(id), box = $('remote');
    if (!box || !core) return null;
    const ui = { on: $('remote-on'), text: $('remote-text'), make: $('remote-code-make'), code: $('remote-code'), list: $('remote-list'),
      bar: $('remote-bar'), who: $('remote-bar-text'), cut: $('remote-cut'), seen: $('remote-seen'), holds: $('remote-holds') };
    const later = clock || ((f, ms) => setTimeout(f, ms));
    box.hidden = false;
    let shown = '', turn = 0;
    const put = (el, s) => { if (el.textContent !== s) el.textContent = s; };   // an unchanged status line isn't read out again

    // One press: the app's answer is the new state. A press while a look is on its way: the older answer is dropped.
    async function call(cmd, args) {
      const mine = ++turn;
      try {
        const st = await core.invoke(cmd, args || {});
        if (mine === turn) show(st);
        return st;
      } catch (e) {
        if (mine === turn) put(ui.text, 'That did not work: ' + (e && e.message ? e.message : e));
        return null;
      }
    }
    function row(d) {
      const li = doc.createElement('li'), name = doc.createElement('strong'), text = doc.createElement('p');
      name.textContent = d.name;
      text.textContent = deviceText(d);
      const label = doc.createElement('label'), tick = doc.createElement('input');
      tick.type = 'checkbox';
      tick.checked = d.level === 'tune';
      tick.addEventListener('change', () => call('remote_level', { who: d.key_hash, tune: tick.checked }));
      label.append(tick, ' May tune: frequency, mode, filter, volume and squelch');
      const keys = doc.createElement('div'), gone = doc.createElement('button');
      keys.className = 'row';
      if (d.cut) {
        const back = doc.createElement('button');
        back.type = 'button';
        back.textContent = 'Let back in';
        back.addEventListener('click', () => call('remote_let', { who: d.key_hash }));
        keys.append(back);
      }
      gone.type = 'button';
      gone.textContent = 'Remove';
      gone.setAttribute('aria-label', 'Remove ' + d.name);
      gone.addEventListener('click', () => call('remote_remove', { who: d.key_hash }));
      keys.append(gone);
      li.append(name, text, label, keys);
      return li;
    }
    function show(st) {
      ui.on.checked = st.on;
      put(ui.text, stateText(st));
      ui.make.disabled = !st.on || !!st.trouble || (!!st.no_card && !st.code);
      ui.make.textContent = st.code ? 'Put the code away' : 'Add a device';
      ui.make.dataset.shown = st.code ? '1' : '';
      put(ui.code, codeText(st));
      ui.code.hidden = !ui.code.textContent;
      const who = barText(st);
      ui.bar.hidden = !who;
      ui.seen.hidden = !st.stopped;
      put(ui.holds, holdsText(st));
      ui.holds.hidden = !ui.holds.textContent;
      put(ui.who, who.trim());
      const now = JSON.stringify(st.devices);
      if (now !== shown) {
        shown = now;
        ui.list.replaceChildren(...st.devices.map(row));
      }
    }
    ui.on.addEventListener('change', () => call('remote_switch', { on: ui.on.checked }));
    ui.make.addEventListener('click', () => call('remote_code', { on: !ui.make.dataset.shown }));
    ui.cut.addEventListener('click', () => call('remote_cut'));
    ui.seen.addEventListener('click', () => call('remote_stop_seen'));
    async function look() {
      const mine = turn, st = await core.invoke('remote_status', {}).catch(() => null);
      if (st && mine === turn) show(st);
      later(look, st && st.on ? FAST_MS : SLOW_MS);
    }
    look();
    return { show };
  }

  const api = { setup, barText, stateText, codeText, deviceText, holdsText, ROWS };
  if (typeof module !== 'undefined' && module.exports) module.exports = api;
  else setup(document, root.__TAURI__ && root.__TAURI__.core);
})(typeof window !== 'undefined' ? window : globalThis);
