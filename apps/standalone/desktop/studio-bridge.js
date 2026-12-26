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
    '.gc-tone-form { display: flex; flex-wrap: wrap; gap: .5rem; }',
    '.gc-tone-form[hidden] { display: none; }',
    '.gc-tone-form input { flex: 1 1 12rem; min-width: 0; background: #101113; border: 1px solid #52525b; border-radius: 6px; padding: 6px 9px; }',
    '.gc-tone-form button { border: 1px solid #52525b; border-radius: 6px; padding: 6px 9px; }',
    '.gc-tone-form button:disabled { opacity: .5; }',
    '.gc-chain { width: min(100%, 1280px); margin: 0 auto; padding: 8px 16px; display: flex; flex-wrap: wrap; align-items: center; gap: .45rem; color: #d4d4d8; font-size: 11px; }',
    '.gc-chain button, .gc-chain span { border: 1px solid #52525b; border-radius: 6px; padding: 3px 7px; }',
    '.gc-chain button:hover { border-color: #e8b37c; }',
    '.gc-chain button:disabled { opacity: .5; }',
    '.gc-preset-dialog { width: min(90vw, 430px); padding: 1rem; border: 1px solid #52525b; border-radius: 10px; background: #17181b; color: #f4f4f5; }',
    '.gc-preset-dialog::backdrop { background: #000a; }',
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
    paintChain();
  });
  let activeModel = '';
  let modelHasCab = false;
  const chain = document.createElement('nav');
  chain.className = 'gc-chain';
  chain.setAttribute('aria-label', 'Tor sygnałowy');
  byId('shell').children[1].after(chain);
  function paintChain() {
    const title = document.createElement('strong');
    title.textContent = 'Tor sygnałowy';
    const stage = (label, view, disabled = false) => {
      const el = document.createElement(view ? 'button' : 'span');
      el.textContent = label;
      if (view) {
        el.disabled = disabled;
        el.addEventListener('click', () => switchStudioView(view, label));
      }
      return el;
    };
    const bypassed = bypass.getAttribute('aria-pressed') === 'true';
    const stages = bypassed ? [stage('Wejście'), stage('Bypass'), stage('Wyjście')]
      : [stage('Wejście'), stage('Bramka'), stage(activeModel || 'Studio Crunch', activeModel ? 'cloud' : 'amp'),
         stage(modelHasCab ? 'Kolumna w modelu' : 'Kolumna · Dual IR', 'cab', modelHasCab), stage('Wyjście')];
    chain.replaceChildren(title);
    stages.forEach((element, index) => {
      if (index) chain.append(' → ');
      chain.append(element);
    });
  }
  paintChain();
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
    vaultCaptureBtn: 'AI Capture jest w przygotowaniu.',
    tunerBtn: 'Tuner sygnału na żywo jest w przygotowaniu.'
  };
  for (const [id, message] of Object.entries(unavailable))
    bindClick(id, () => toast(message));

  const tonePanel = byId('t3kSearchBtn').parentElement.parentElement;
  tonePanel.innerHTML = `
    <h2 class="text-sm font-bold text-white">TONE3000</h2>
    <form class="gc-tone-form" data-tone="connect">
      <input type="text" placeholder="t3k_pub_…" aria-label="Publishable Key TONE3000"
             maxlength="256" autocomplete="off" spellcheck="false" required>
      <button type="submit">Połącz</button>
    </form>
    <div class="gc-tone-form" data-tone="activate" hidden>
      <strong data-tone="code"></strong>
      <button type="button" data-tone="copy">Kopiuj kod</button>
      <button type="button" data-tone="open">Otwórz TONE3000</button>
    </div>
    <form class="gc-tone-form" data-tone="search" hidden>
      <input type="search" placeholder="Szukaj brzmienia NAM A2" aria-label="Szukaj brzmienia NAM A2" maxlength="100">
      <button type="submit">Szukaj</button>
    </form>
    <div class="gc-tone-form" data-tone="session" hidden>
      <button type="button" data-tone="disconnect">Rozłącz</button>
    </div>
    <p class="text-xs text-zinc-400" role="status" data-tone="status">Połącz konto za pomocą Publishable Key.</p>
    <div class="gc-tone-form" data-tone="active-panel" hidden>
      <strong data-tone="active"></strong>
      <button type="button" data-tone="unload">Przywróć Studio Crunch</button>
    </div>
    <ul class="space-y-2 text-xs" data-tone="models"></ul>
    <ul class="space-y-2 text-xs" data-tone="results"></ul>`;
  const tone = name => tonePanel.querySelector('[data-tone="' + name + '"]');
  for (const [form, command] of [['connect', 'toneConnect'], ['search', 'toneSearch']]) {
    tone(form).addEventListener('submit', event => {
      event.preventDefault();
      const input = tone(form).querySelector('input');
      send(command, input.value);
      if (form === 'connect') input.value = '';
    });
  }
  for (const [button, command] of [['copy', 'toneCopyCode'], ['open', 'toneActivate'], ['disconnect', 'toneDisconnect']])
    tone(button).addEventListener('click', () => send(command));
  tone('unload').addEventListener('click', () => send('toneUnload'));
  backend.addEventListener('toneState', state => {
    if (activeModel !== state.active || modelHasCab !== Boolean(state.activeCab)) {
      activeModel = state.active;
      modelHasCab = Boolean(state.activeCab);
      paintChain();
    }
    tone('connect').hidden = state.connected || state.pending;
    tone('activate').hidden = !state.code;
    tone('session').hidden = !state.connected && !state.pending && !state.busy;
    tone('search').hidden = !state.connected;
    tone('code').textContent = state.code;
    tone('status').textContent = state.status;
    tone('connect').querySelector('button').disabled = state.busy;
    tone('search').querySelector('button').disabled = state.busy;
    tone('active-panel').hidden = !state.active;
    tone('active').textContent = 'W torze: ' + state.active;
    const row = (title, label, command, value) => {
      const entry = document.createElement('li');
      entry.className = 'gc-tone-form';
      const button = document.createElement('button');
      button.textContent = title + ' · ' + label;
      button.disabled = state.busy;
      button.addEventListener('click', () => send(command, value));
      entry.append(button);
      return entry;
    };
    tone('results').replaceChildren(...state.results.map(item =>
      row(item.title, 'Pokaż modele', 'toneModels', item.id)));
    tone('models').replaceChildren(...state.models.map((title, index) =>
      row(title, 'Wczytaj do toru', 'toneLoad', index)));
  });

  const micBindings = [];
  const phaseB = byId('phaseBtnA').cloneNode(true);
  phaseB.id = 'phaseBtnB';
  byId('autoAlignBtn').before(phaseB);
  for (const [index, letter, defaultLevel] of [[0, 'A', 0], [1, 'B', -2.4]]) {
    const position = byId('mic' + letter + 'PosSlider');
    const distance = byId('mic' + letter + 'DistSlider');
    const power = byId('mic' + letter + 'Power');
    const phase = byId('phaseBtn' + letter);
    const cells = position.parentElement.parentElement.children;
    const level = cells[2].querySelector('.ndsp-knob');
    const pan = cells[3].querySelector('.ndsp-knob');
    let enabled = true;
    let inverted = false;
    let framePending = false;
    const fraction = control => Number(control.value) / 100;
    position.setAttribute('aria-label', 'Pozycja mikrofonu ' + letter);
    distance.setAttribute('aria-label', 'Odległość mikrofonu ' + letter);
    power.setAttribute('aria-label', 'Mikrofon ' + letter);
    phase.setAttribute('aria-label', 'Odwróć polaryzację mikrofonu ' + letter);

    function readMic() {
      const levelDb = Math.round((Number(level.dataset.norm) * 30 - 24) * 10) / 10;
      return {
        index, position: fraction(position), distance: fraction(distance), levelDb,
        pan: Number(pan.dataset.norm) * 2 - 1, enabled, inverted
      };
    }
    function sendMic() {
      framePending = false;
      const mic = readMic();
      level.nextElementSibling.textContent = mic.levelDb.toFixed(1) + ' dB';
      send('cabMic', mic);
    }

    function queueMic() {
      if (framePending) return;
      framePending = true;
      requestAnimationFrame(sendMic);
    }

    function syncButtons() {
      power.setAttribute('aria-pressed', String(enabled));
      power.style.opacity = enabled ? '1' : '0.5';
      byId('svgMic' + letter).style.opacity = enabled ? '1' : '0.45';
      phase.setAttribute('aria-pressed', String(inverted));
      phase.style.color = inverted ? '#fbbf24' : '';
    }

    for (const slider of [position, distance]) {
      const knob = slider.parentElement.querySelector('.ndsp-knob');
      const syncKnob = () => applyNdspKnob(knob, fraction(slider));
      syncKnob();
      slider.addEventListener('input', () => {
        syncKnob();
        queueMic();
      });
      new MutationObserver(() => {
        const value = String(Math.round(Number(knob.dataset.norm) * 100));
        if (slider.value !== value) {
          slider.value = value;
          slider.dispatchEvent(new Event('input'));
        }
      }).observe(knob, {attributes: true, attributeFilter: ['data-norm']});
    }
    applyNdspKnob(level, (defaultLevel + 24) / 30);
    applyNdspKnob(pan, 0.5);
    for (const knob of [level, pan])
      new MutationObserver(queueMic).observe(knob, {attributes: true, attributeFilter: ['data-norm']});
    power.addEventListener('click', () => {
      enabled = !enabled;
      syncButtons();
      queueMic();
    });
    phase.addEventListener('click', () => {
      inverted = !inverted;
      syncButtons();
      queueMic();
    });
    syncButtons();
    sendMic();
    micBindings.push({read: readMic, restore: mic => {
      if (!mic) return;
      position.value = Math.round(clamp(Number(mic.position), 0, 1) * 100);
      distance.value = Math.round(clamp(Number(mic.distance), 0, 1) * 100);
      position.dispatchEvent(new Event('input'));
      distance.dispatchEvent(new Event('input'));
      applyNdspKnob(level, (Number(mic.levelDb) + 24) / 30);
      applyNdspKnob(pan, (Number(mic.pan) + 1) / 2);
      enabled = Boolean(mic.enabled);
      inverted = Boolean(mic.inverted);
      syncButtons();
      sendMic();
    }});
  }
  for (const option of document.querySelectorAll('.mic-a-opt'))
    option.addEventListener('click', event => {
      event.stopImmediatePropagation();
      byId('micADropMenu').classList.add('hidden');
      toast('W tej wersji mikser używa dwóch wbudowanych mikrofonów.');
    }, true);

  const presets = [...document.querySelectorAll('.preset-opt')];
  let selectedPreset = 0;
  let savedPresets = [];
  let savedSelection = '';
  const globalKnob = name => document.querySelector('[data-global="' + name + '"]');
  function snapshot() {
    return {
      input: Number(globalKnob('input').dataset.norm),
      gate: Number(globalKnob('gate').dataset.norm),
      output: Number(output.dataset.norm),
      gateOn: byId('gatePill').classList.contains('justify-end'),
      bypass: bypass.getAttribute('aria-pressed') === 'true',
      amp: libState.activeId,
      drive: LIB_AMPS[libState.activeId].knobs[0].val,
      power: libState.power,
      standby: libState.standby,
      mics: micBindings.map(binding => binding.read())
    };
  }
  function restoreControls(state) {
    for (const key of ['input', 'gate', 'output'])
      if (Number.isFinite(state[key])) applyNdspKnob(globalKnob(key), state[key]);
    if (typeof state.gateOn === 'boolean' &&
        state.gateOn !== byId('gatePill').classList.contains('justify-end')) byId('gateToggle').click();
    if (typeof state.bypass === 'boolean' &&
        state.bypass !== (bypass.getAttribute('aria-pressed') === 'true')) bypass.click();
    if (Object.hasOwn(LIB_AMPS, state.amp)) setLibAmpTheme(state.amp);
    if (Number.isFinite(state.drive)) LIB_AMPS[libState.activeId].knobs[0].val = clamp(state.drive, 0, 1);
    if (typeof state.power === 'boolean') libState.power = state.power;
    if (typeof state.standby === 'boolean') libState.standby = state.standby;
    syncAmp();
    if (Array.isArray(state.mics)) micBindings.forEach((binding, i) => binding.restore(state.mics[i]));
  }

  const saveDialog = document.createElement('dialog');
  saveDialog.className = 'gc-preset-dialog';
  saveDialog.innerHTML = `<form class="gc-tone-form">
    <input required maxlength="64" placeholder="Nazwa presetu" aria-label="Nazwa presetu">
    <button type="submit">Zapisz preset</button>
    <button type="button" data-cancel>Anuluj</button>
  </form>`;
  document.body.append(saveDialog);
  const nameInput = saveDialog.querySelector('input');
  saveDialog.querySelector('[data-cancel]').onclick = () => saveDialog.close();
  saveDialog.querySelector('form').onsubmit = event => {
    event.preventDefault();
    const name = nameInput.value.trim();
    if (!name) return;
    send('presetSave', {name, replace: false, controls: snapshot()});
    saveDialog.close();
  };
  function saveAs() {
    nameInput.value = byId('currentPresetName').textContent.trim().slice(0, 64);
    saveDialog.showModal();
    nameInput.select();
  }
  bindClick('savePresetAsBtn', saveAs);
  bindClick('savePresetBtn', () => {
    const selected = savedPresets.find(item => item.id === savedSelection);
    if (!selected) return saveAs();
    send('presetSave', {name: selected.name, replace: true, controls: snapshot()});
  });
  const localMenu = document.createElement('div');
  byId('presetMenu').prepend(localMenu);
  const loadSaved = id => {
    byId('presetMenu').classList.add('hidden');
    send('presetLoad', id);
  };
  backend.addEventListener('presets', state => {
    savedPresets = state.items;
    savedSelection = state.selected;
    localMenu.replaceChildren(...savedPresets.map(item => {
      const button = document.createElement('button');
      button.className = 'w-full px-3 py-1.5 text-left hover:bg-white/10';
      button.textContent = item.name;
      button.onclick = () => loadSaved(item.id);
      return button;
    }));
    if (state.controls) restoreControls(state.controls);
    const selected = savedPresets.find(item => item.id === savedSelection);
    if (selected) byId('currentPresetName').textContent = selected.name;
    if (state.message) toast(state.message);
  });
  presets.forEach((preset, index) => preset.addEventListener('click', () => {
    selectedPreset = index;
    savedSelection = '';
  }));
  for (const [id, direction] of [['prevPreset', -1], ['nextPreset', 1]]) {
    bindClick(id, () => {
      const current = savedPresets.findIndex(item => item.id === savedSelection);
      if (current >= 0)
        return loadSaved(savedPresets[(current + direction + savedPresets.length) % savedPresets.length].id);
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
