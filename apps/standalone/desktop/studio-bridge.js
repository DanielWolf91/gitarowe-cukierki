(() => {
  const backend = window.__JUCE__?.backend;
  if (!backend) return;

  const styles = document.createElement('style');
  styles.textContent = [
    '.gc-audio-controls { display: flex; gap: .4rem; white-space: nowrap; }',
    '.gc-audio-controls button { border: 1px solid #52525b; border-radius: 6px; padding: 3px 7px; color: #fafafa; }',
    '.gc-audio-controls button:disabled { opacity: .5; }',
    '.gc-audio-controls button[aria-pressed="true"] { border-color: #e8b37c; color: #e8b37c; }',
    '.gc-audio-status { white-space: nowrap; font-size: 10px; }',
    '@media (max-width: 1150px) { .gc-audio-status { display: none; } }'
  ].join('\n');
  document.head.append(styles);

  const byId = id => document.getElementById(id);
  const send = (command, value) => backend.emitEvent('studioCommand', {command, value});
  const bindClick = (id, handler) => byId(id).addEventListener('click', event => {
    event.stopImmediatePropagation();
    handler();
  }, true);

  for (const id of ['menuBtn', 'settingsBtn'])
    bindClick(id, () => send('settings'));

  const monitor = document.createElement('button');
  monitor.type = 'button';
  monitor.textContent = 'Włącz odsłuch';
  monitor.disabled = true;
  monitor.addEventListener('click', () => send('monitor'));
  const bypass = document.createElement('button');
  bypass.type = 'button';
  bypass.textContent = 'Bypass';
  bypass.setAttribute('aria-pressed', 'false');
  bypass.addEventListener('click', () => {
    const active = bypass.getAttribute('aria-pressed') !== 'true';
    bypass.setAttribute('aria-pressed', String(active));
    send('bypass', active);
  });
  const audioControls = document.createElement('div');
  audioControls.className = 'gc-audio-controls';
  audioControls.append(bypass, monitor);
  byId('statusToast').before(audioControls);

  const audioStatus = document.createElement('span');
  audioStatus.className = 'gc-audio-status';
  byId('statusToast').after(audioStatus);
  byId('statusToast').textContent = '';
  backend.addEventListener('studioState', state => {
    monitor.disabled = !state.ready;
    monitor.textContent = state.monitoring ? 'Wyłącz odsłuch' : 'Włącz odsłuch';
    audioStatus.textContent = state.status;
    byId('inMeter').style.height = meterHeight(state.inputPeak);
    byId('outMeter').style.height = meterHeight(state.outputPeak);
  });
  function meterHeight(peak) {
    return Math.max(0, Math.min(100, (20 * Math.log10(Math.max(peak, 0.001)) + 60) * 100 / 60)) + '%';
  }

  // Use the same drag and reset behavior as the mockup, with the native output range.
  const output = document.querySelector('[data-global="output"]');
  const setOutput = norm => {
    const db = -60 + norm * 60;
    byId('val-output').textContent = db.toFixed(1) + ' dB';
    send('output', db);
  };
  output.dataset.defaultNorm = '0.7';
  output.addEventListener('dblclick', event => {
    event.stopImmediatePropagation();
    applyNdspKnob(output, 0.7);
  }, true);
  applyNdspKnob(output, 0.7);
  setOutput(0.7);
  new MutationObserver(() => setOutput(Number(output.dataset.norm)))
    .observe(output, {attributes: true, attributeFilter: ['data-norm']});

  for (const [key, minimum, maximum, initial] of [['input', -12, 12, 0], ['gate', -90, -20, -55]]) {
    const knob = document.querySelector('[data-global="' + key + '"]');
    applyNdspKnob(knob, (initial - minimum) / (maximum - minimum));
    new MutationObserver(() => send(key, minimum + Number(knob.dataset.norm) * (maximum - minimum)))
      .observe(knob, {attributes: true, attributeFilter: ['data-norm']});
  }
  byId('gateToggle').addEventListener('click', () => {
    send('gateEnabled', byId('gatePill').classList.contains('justify-end'));
  });

  let lastDrive = -1;
  let lastAmpPlaying;
  const syncAmp = () => {
    const drive = LIB_AMPS[libState.activeId].knobs[0].val * 30;
    if (drive !== lastDrive) {
      lastDrive = drive;
      send('drive', drive);
    }
    const playing = libState.power && !libState.standby;
    if (playing !== lastAmpPlaying) {
      lastAmpPlaying = playing;
      send('ampPlaying', playing);
    }
  };
  for (const canvas of libCanvases) {
    for (const event of ['pointerdown', 'pointermove'])
      canvas.el.addEventListener(event, syncAmp);
  }
  for (const control of document.querySelectorAll('[data-rig-amp], [data-lib-amp], .preset-opt'))
    control.addEventListener('click', syncAmp);
  LIB_AMPS.gc800.knobs[0].val = 14 / 30;
  syncAmp();

  const unavailable = {
    loadIrBtn: 'Wczytywanie własnego IR jest w przygotowaniu.',
    autoAlignBtn: 'Wyrównanie fazy Dual IR jest w przygotowaniu.',
    t3kSearchBtn: 'Wyszukiwanie w TONE3000 jest w przygotowaniu.',
    vaultCaptureBtn: 'AI Capture jest w przygotowaniu.',
    tunerBtn: 'Tuner sygnału na żywo jest w przygotowaniu.'
  };
  for (const [id, message] of Object.entries(unavailable))
    bindClick(id, () => toast(message));

  const presets = [...document.querySelectorAll('.preset-opt')];
  let selectedPreset = 0;
  presets.forEach((preset, index) => preset.addEventListener('click', () => {
    selectedPreset = index;
  }));
  for (const [id, direction] of [['prevPreset', -1], ['nextPreset', 1]]) {
    bindClick(id, () => {
      presets[(selectedPreset + direction + presets.length) % presets.length].click();
    });
  }

  let taps = [];
  bindClick('tapBtn', () => {
    const now = performance.now();
    if (taps.length && now - taps.at(-1) > 2500) taps = [];
    taps.push(now);
    if (taps.length > 5) taps.shift();
    if (taps.length > 1)
      byId('bpmText').textContent = (60000 * (taps.length - 1) / (now - taps[0])).toFixed(1) + ' BPM';
  });
  send('ready');
})();
