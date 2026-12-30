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
      half: 'Paired, for this home network only: what the new device needs to connect from away could not be saved, here or on the device. Is one of the two disks full? Make room, then pair it again.',
      wrong: 'That code is dead: three tries were wrong, or the line broke. If you didn\'t type it wrong, somebody else on this network may have tried it. Show a new one to try again.',
      far: 'That code ran out. ' + FAR,
      old: 'That code ran out. Show a new one to try again.' }[st.code_fate] || '';
  }
  // From away (app/link/src/far/): all of it only while the app says that it has this road (st.away).
  const AWAY = ['Devices with "May connect from away" ticked also reach this radio from other networks, such as mobile data. There they may do what they may do at home: listen, tune if "May tune" is ticked, '
    + 'and stop what the radio is sending. They can never start a sending. A device hears of its tick from this computer: at once when it is connected, otherwise the next time it connects on this home network, so let it do that before you leave. Until then it looks for nobody from away. This computer has to be on and awake, with this app open and sharing on.',
  'The two find each other through a public lookup network, the one BitTorrent uses, and then speak to each other alone: no server in between, and nothing to set in your router. '
    + 'While a tick is on, strangers\' computers in that network can see the internet addresses of this computer and of the device, when this computer is on, and when the device looks for it. '
    + 'Every day other computers of that network are asked, and only the addresses can tell them that it is the same two as the day before. They can also tell that it is OpenPMR that asks. They can\'t read what the two say, and they can\'t get in. '
    + 'A phone network often gives a device a new way in for every connection: then this computer sends up to 3,500 small packets to that network\'s address to find the right one.',
  'Whoever has such a device, or a copy of its app\'s folder, can listen and tune from anywhere. If one is lost or stolen, press Remove beside it here at once: its way in ends there and then.',
  '"Cut them off" takes this tick off every device, also off one that was not here for a long time. Set it again for those that may.'];
  const AWAY_TROUBLE = 'Connecting from away could not start on this computer. Turn sharing off and on again. If that doesn\'t help, remove the devices that use it and pair them again at home.';
  const AWAY_OLD = 'Connecting from away: the app on the device has to have this too, so far on Linux only. Then pair it again at home to use this.';
  // "Stay reachable from away" (book.rs): hours, 0 for always.
  const STAYS = [[6, '6 hours'], [24, '24 hours'], [168, '7 days'], [0, 'Always']];
  function stayText(s) {
    if (!s.hours) return 'Always means until you change it here: ticked devices get in day and night, also after this computer was restarted and the app opened again. All that time computers in the lookup network can see this computer\'s internet address.';
    if (!s.until) return 'The time begins when you tick the first device.';
    const end = new Date(s.until * 1000).toLocaleString([], { weekday: 'short', day: 'numeric', month: 'short', hour: '2-digit', minute: '2-digit' });
    return s.on ? 'Until ' + end + ' ticked devices may connect as often as they like. Then their connections end, and none gets in until you start the time again.'
      : (s.until * 1000 > Date.now() ? 'The time is over: it ran out by the app\'s own count, or this computer\'s clock was changed. No device gets in from away. ' : 'The time is over (' + end + '), so no device gets in from away. ')
        + 'The ticks stay: start the time again to use them.';
  }
  const ROUND = 'This computer reaches the internet through a VPN, which can keep your devices out when they are away. With this tick, two things go round the VPN, straight out by this computer\'s own network card: '
    + 'the connection with your own devices from away, and the questions that find the way for it. Strangers\' computers in the lookup network and your devices then see your own internet address beside the VPN\'s, and that the two belong together. '
    + 'Everything else stays in the VPN. A VPN that blocks all other ways out is left alone, and then no device gets in from away while it is on.';
  const ROUNDS = { past: 'Its connection from away goes round the VPN.',
    blocked: 'The VPN on this computer blocks every other way out, so this device can\'t connect from away while the VPN is on.',
    nohelp: 'Going round the VPN didn\'t help: this network changes the way in as well, so this device may not get in from away.',
    nocard: 'No way round the VPN was found: this computer shows no network card of its own that leads out.',
    nosocket: 'This computer couldn\'t open a network connection for this device, so it can\'t get in from away. The app tries again every half minute.',
    broke: 'What waits here for this device stopped by a fault in this app. It starts again by itself, within five minutes. Until then this device doesn\'t get in from away.' };
  // The app's refusals of the two ticks (Remotes::away and go_round), with what to do.
  const AWAY_NO = { off: 'This app doesn\'t connect devices from away. The device can still connect on the home network.',
    cut: 'This device was cut off. Press Let back in, then pair it again at home to use this.',
    'no such pair': 'Nothing is kept for this device to connect from away. Pair it again at home, then tick this.' };
  const awayNo = e => { const w = e && e.message ? e.message : String(e); return AWAY_NO[w] || 'That was not changed: ' + w + '. Is this computer\'s disk full? Try again once there is room.'; };

  const deviceText = d => (d.cut ? 'Cut off: it stays out until you let it back in.' : d.here ? (d.far ? 'Connected now, from away.' : 'Connected now.') : 'Last connected: ' + when(d.seen_s) + '.')
    + ' Paired ' + when(d.paired_s) + '.';

  function setup(doc, core, clock) {
    const $ = id => doc.getElementById(id), box = $('remote');
    if (!box || !core) return null;
    const ui = { on: $('remote-on'), text: $('remote-text'), make: $('remote-code-make'), code: $('remote-code'), list: $('remote-list'),
      bar: $('remote-bar'), who: $('remote-bar-text'), cut: $('remote-cut'), seen: $('remote-seen'), holds: $('remote-holds'), away: $('remote-away') };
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
    const make = (tag, text) => { const x = doc.createElement(tag); if (text) x.textContent = text; return x; };
    // One of the two ticks: a refusal puts it back, and stays beside it until the next press or change.
    function awayTick(on, words, says, cmd, args) {
      const label = make('label'), tick = make('input');
      tick.type = 'checkbox';
      tick.checked = on;
      tick.addEventListener('change', async () => {
        const want = tick.checked, mine = ++turn;
        try {
          const st = await core.invoke(cmd, { ...args, on: want });
          if (mine === turn) show(st);
        } catch (e) { tick.checked = !want; put(says, awayNo(e)); }
      });
      label.append(tick, ' ' + words);
      return label;
    }
    function awayRow(d) {
      if (d.away === undefined) return [make('p', AWAY_OLD)];
      const says = make('p', d.away && d.round ? ROUNDS[d.round] : '');
      says.setAttribute('role', 'status');
      return [awayTick(d.away, 'May connect from away', says, 'remote_away', { who: d.key_hash }), says];
    }
    function awayBox(st) {
      const l = !st.away ? [] : [make('h3', 'Connecting from away'), ...AWAY.map(t => make('p', t))];
      if (st.away === 'trouble') l.push(make('p', AWAY_TROUBLE));
      if (st.away && st.stay) {
        const says = make('p', stayText(st.stay)), label = make('label'), pick = make('select'), again = make('button', 'Start the time again');
        says.setAttribute('role', 'status');
        for (const [h, words] of STAYS) { const o = make('option', words); o.value = String(h); pick.append(o); }
        pick.value = String(st.stay.hours);
        again.type = 'button';
        again.hidden = !st.stay.hours || !st.stay.until;
        const set = async () => {
          const mine = ++turn;
          try {
            const now = await core.invoke('remote_stay', { hours: Number(pick.value) });
            if (mine === turn) show(now);
          } catch (e) { pick.value = String(st.stay.hours); put(says, awayNo(e)); }
        };
        pick.addEventListener('change', set);
        again.addEventListener('click', set);
        label.append('Stay reachable from away ', pick);
        l.push(label, again, says);
      }
      if (st.away && st.round !== undefined) {
        const says = make('p');
        says.setAttribute('role', 'status');
        l.push(awayTick(st.round, 'Go round the VPN for devices from away', says, 'remote_round', {}), make('p', ROUND), says);
      }
      return l;
    }
    function row(d, away) {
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
      li.append(name, text, label, ...(away ? awayRow(d) : []), keys);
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
      const now = JSON.stringify([st.devices, st.away, st.round, st.stay]);
      if (now !== shown) {
        shown = now;
        ui.list.replaceChildren(...st.devices.map(d => row(d, !!st.away)));
        ui.away.hidden = !st.away;
        ui.away.replaceChildren(...awayBox(st));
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

  const api = { setup, barText, stateText, codeText, deviceText, holdsText, ROWS, AWAY, AWAY_TROUBLE, AWAY_OLD, AWAY_NO, ROUND, ROUNDS };
  if (typeof module !== 'undefined' && module.exports) module.exports = api;
  else setup(document, root.__TAURI__ && root.__TAURI__.core);
})(typeof window !== 'undefined' ? window : globalThis);
