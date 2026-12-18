/* The Audio section of the Receive view: Play or Stop, the app's own volume and mute (rxaudio.js). */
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
  player.onstate = (state, note) => {
    const on = state !== 'off';
    $('rxa-play').textContent = on ? 'Stop' : 'Play';
    $('rxa-play').setAttribute('aria-pressed', on ? 'true' : 'false');
    $('rxa-note').textContent = note;
  };
  $('rxa-play').addEventListener('click', () => {
    if (player.state === 'off') player.start(session); else player.stop(session);
  });
  $('rxa-vol').addEventListener('input', e => {
    player.setVolume(e.target.value); $('rxa-vol-out').value = player.volume + ' %';
    try { localStorage.setItem('pmr-rx-volume', String(player.volume)); } catch (err) { /* private mode */ }
  });
  $('rxa-mute').addEventListener('change', e => player.setMuted(e.target.checked));

  const views = window.pmrViews || {};
  window.pmrViews = Object.assign({}, views, {
    connected(s) {
      if (views.connected) views.connected(s);
      session = s; $('rxa').hidden = false;
      const ok = can && s.has(O.Cap.AUDIO);
      $('rxa-play').disabled = !ok;
      $('rxa-note').textContent = !can ? 'This page has no AudioWorklet: browsers allow it only on a secure page (https or the app).'
        : ok ? 'Plays what the radio receives, at its own volume here. The radio\'s speaker stays as it is.'
        : "This radio doesn't send its receive audio (cap bit 8).";
    },
    closed() { if (views.closed) views.closed(); player.closed(); session = null; $('rxa').hidden = true; },
  });
})();
