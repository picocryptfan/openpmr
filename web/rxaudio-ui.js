/* The Listen in the app section of the Receive view: Play or Stop, the app's own volume and mute (rxaudio.js). */
(function () {
  const O = window.Oproto, R = window.OprotoRxAudio;
  const $ = id => document.getElementById(id);
  const saved = Number(localStorage.getItem('pmr-rx-volume'));
  const player = new R.Player({
    url: 'rxaudio-worklet.js',
    context: () => new AudioContext({ latencyHint: 'interactive' }),
    node: ctx => new AudioWorkletNode(ctx, 'pmr-rx-audio', { numberOfInputs: 0, outputChannelCount: [1] }),
  });
  let session = null;
  const can = typeof AudioWorkletNode !== 'undefined' && window.isSecureContext;
  player.volume = Number.isFinite(saved) && localStorage.getItem('pmr-rx-volume') !== null ? saved : 70;
  $('rxa-vol').value = player.volume; $('rxa-vol-out').value = player.volume + ' %';
  window.pmrHear = { playing: () => player.state !== 'off' };   // fall.js: who has the stream
  player.onstate = (state, note) => {
    $('rxa-play').textContent = state !== 'off' ? 'Stop' : 'Play';   // the name says it: no aria-pressed beside it
    $('rxa-note').textContent = note;
  };
  $('rxa-play').addEventListener('click', () => {
    if (player.state === 'off') player.start(session); else player.stop(session);
  });
  $('rxa-vol').addEventListener('input', e => {
    player.setVolume(e.target.value); $('rxa-vol-out').value = player.volume + ' %';
    try { localStorage.setItem('pmr-rx-volume', String(player.volume)); } catch (err) { /* private mode */ }
  });
  try { player.better = localStorage.getItem('pmr-rx-better') === '1'; } catch (e) { /* storage off */ }
  $('rxa-better').value = player.better ? '1' : '0';
  $('rxa-better').addEventListener('change', async e => {
    player.better = e.target.value === '1';
    try { localStorage.setItem('pmr-rx-better', e.target.value); } catch (err) { /* storage off: kept for this visit */ }
    if (player.state !== 'off') { await player.stop(session); player.start(session); }
  });
  $('rxa-mute').addEventListener('change', e => player.setMuted(e.target.checked));

  const views = window.pmrViews || {};
  window.pmrViews = Object.assign({}, views, {
    connected(s) {
      if (views.connected) views.connected(s);
      session = s; $('rxa').hidden = false;
      const ok = can && s.has(O.Cap.AUDIO);
      $('rxa-play').disabled = !ok;
      $('rxa-better-lab').hidden = !(ok && s.t && s.t.far && !s.t.near);
      $('rxa-note').textContent = !can ? 'Browsers play sound only from a secure page: open this page over https, or use the OpenPMR app.'
        : ok && s.t && s.t.far && !s.t.held ? 'Plays what the radio at home hears, up to a second late. The radio\'s own volume stays as it is.'
        : ok && s.t && s.t.held ? 'Dashboard plays the radio\'s sound itself. Play here comes on top of that.'
        : ok ? 'Plays what the radio hears. The radio\'s own volume stays as it is.'
        : R.none(s);
    },
    closed() { if (views.closed) views.closed(); player.closed(); session = null; $('rxa').hidden = true; },
  });
})();
