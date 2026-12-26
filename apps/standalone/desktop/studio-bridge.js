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
    '.gc-chain-frame { display: block; width: 100%; border: 0; min-height: 340px; }',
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
  });
  let activeModel = '';
  let modelHasCab = false;
  const gateDefaults = { threshold: -55, attack: 0.8, hold: 30, release: 70, range: 90, hysteresis: 8 };
  const defaultChain = () => [
    { id: 'gate', on: true, settings: { ...gateDefaults } }, { id: 'amp', on: true }, { id: 'cab', on: true },
    { id: 'delay', on: false, value: 350 }
  ];
  let chainBlocks = defaultChain();
  let chainRevision = 0;
  const editor = document.createElement('section');
  editor.id = 'view-chain';
  editor.className = 'view-panel';
  const frame = document.createElement('iframe');
  frame.title = 'Edytor toru sygnałowego';
  frame.className = 'gc-chain-frame';
  const chainTab = document.createElement('button');
  chainTab.textContent = 'Tor sygnałowy';
  chainTab.className = 'nav-icon relative p-1.5 hover:text-white transition';
  chainTab.dataset.view = 'chain';
  chainTab.addEventListener('click', () => switchStudioView('chain'));
  document.querySelector('.nav-icon').before(chainTab);
  function showEditor(resetHistory = false) {
    if (resetHistory) ++chainRevision;
    frame.contentWindow?.postMessage({
      type: 'chain-state', blocks: chainBlocks, activeAmp: activeModel, ampContainsCab: modelHasCab,
      bypass: bypass.getAttribute('aria-pressed') === 'true', resetHistory, revision: chainRevision
    }, location.origin);
  }
  function applyChain(blocks, resetHistory = false) {
    chainBlocks = blocks.map(block => block.id === 'gate'
      ? { ...block, settings: { ...gateDefaults, ...block.settings } } : block);
    const gate = chainBlocks.find(block => block.id === 'gate');
    gateOn = Boolean(gate?.on);
    byId('gatePill').classList.toggle('justify-end', gateOn);
    byId('gatePill').classList.toggle('justify-start', !gateOn);
    byId('gatePill').classList.toggle('bg-white/20', gateOn);
    byId('gatePill').classList.toggle('bg-white/10', !gateOn);
    send('chain', chainBlocks);
    if (gate) {
      send('gateResponse', gate.settings);
      send('gate', gate.settings.threshold);
      const knob = document.querySelector('[data-global="gate"]');
      const norm = (gate.settings.threshold + 90) / 70;
      if (Math.abs(Number(knob.dataset.norm) - norm) > 0.00006) applyNdspKnob(knob, norm);
    }
    showEditor(resetHistory);
  }
  window.addEventListener('message', event => {
    if (event.source !== frame.contentWindow || event.origin !== location.origin) return;
    const message = event.data;
    if (message?.type === 'chain-ready') showEditor(true);
    if (message?.type === 'chain-height' && Number.isFinite(message.height))
      frame.style.height = Math.min(3000, Math.max(340, message.height + 2)) + 'px';
    if (message?.type === 'chain-change' && message.revision === chainRevision && Array.isArray(message.blocks))
      applyChain(message.blocks);
    if (message?.type === 'chain-open' && ['amp', 'cab', 'cloud'].includes(message.view))
      switchStudioView(message.view);
  });
  byId('shell').children[1].after(editor);
  frame.src = 'chain-editor.html';
  editor.append(frame);
  const selectStudioView = switchStudioView;
  switchStudioView = (view, label) => {
    selectStudioView(view, label);
    document.querySelectorAll('.nav-icon').forEach(button => {
      if (button.dataset.view === view) button.setAttribute('aria-current', 'page');
      else button.removeAttribute('aria-current');
    });
    if (view === 'chain') showEditor();
  };
  switchStudioView('chain');
  bypass.addEventListener('click', () => showEditor());
  const audioControls = document.createElement('div');
  audioControls.className = 'gc-audio-controls';
  audioControls.append(bypass, monitor);
  byId('statusToast').before(audioControls);

  const audioStatus = document.createElement('span');
  audioStatus.className = 'gc-audio-status';
  byId('statusToast').after(audioStatus);
  byId('statusToast').textContent = '';
  let tunerState = {};
  let showTunerCents = false;
  backend.addEventListener('studioState', state => {
    monitor.disabled = !state.ready;
    monitor.textContent = state.monitoring ? 'Wyłącz odsłuch' : 'Włącz odsłuch';
    audioStatus.textContent = state.status;
    byId('inMeter').style.height = meterHeight(state.inputPeak);
    byId('outMeter').style.height = meterHeight(state.outputPeak);
    const gateIsOn = chainBlocks.find(block => block.id === 'gate')?.on
      && bypass.getAttribute('aria-pressed') !== 'true';
    frame.contentWindow?.postMessage({ type: 'gate-meter',
      gain: state.gateGain, enabled: gateIsOn }, location.origin);
    tunerState = state;
    if (byId('tunerModal').open) renderTuner(state);
    const metronome = byId('metroBtn');
    metronome.setAttribute('aria-pressed', String(Boolean(state.metroOn)));
    metronome.textContent = state.metroOn ? 'METRONOM ■ ' + (state.metroBeat || '') : 'METRONOM ▸';
  });
  backend.addEventListener('practiceMessage', message => toast(message));
  function renderTuner(state) {
    const valid = state.tunerReady && Number.isFinite(state.tunerHz) &&
      Number.isFinite(state.tunerNote) && Number.isFinite(state.tunerCents);
    const notes = ['C', 'C♯', 'D', 'D♯', 'E', 'F', 'F♯', 'G', 'G♯', 'A', 'A♯', 'B'];
    const note = byId('tunerNote');
    const needle = byId('tunerNeedle');
    needle.hidden = !valid;
    note.textContent = valid ? notes[((state.tunerNote % 12) + 12) % 12] + (Math.floor(state.tunerNote / 12) - 1) : '—';
    const cents = valid && Math.abs(state.tunerCents) >= 0.05 ? state.tunerCents : 0;
    byId('tunerReading').textContent = valid
      ? showTunerCents ? (cents > 0 ? '+' : '') + cents.toFixed(1) + ' ct' : state.tunerHz.toFixed(2) + ' Hz'
      : state.tunerReady ? 'Zagraj pojedynczą strunę' : 'Wybierz wejście w ustawieniach audio';
    if (valid) needle.style.left = clamp(cents + 50, 0, 100) + '%';
    const inTune = valid && Math.abs(cents) <= 1;
    needle.classList.toggle('in-tune', inTune);
    note.classList.toggle('in-tune', inTune);
    const mute = byId('tunerMute');
    const muted = state.tunerMute !== false;
    mute.setAttribute('aria-pressed', String(muted));
    mute.textContent = muted ? 'Gitara wyciszona' : 'Gitara bez wyciszenia tunera';
    const reference = byId('tunerReference');
    if (document.activeElement !== reference && Number.isFinite(state.tunerReference))
      reference.value = state.tunerReference.toFixed(1);
  }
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
    new MutationObserver(() => {
      const value = minimum + Number(knob.dataset.norm) * (maximum - minimum);
      if (key !== 'gate') {
        send(key, value);
        return;
      }
      const threshold = Math.round(value * 10) / 10;
      const gate = chainBlocks.find(block => block.id === 'gate');
      if (gate && gate.settings.threshold !== threshold)
        applyChain(chainBlocks.map(block => block.id === 'gate'
          ? { ...block, settings: { ...block.settings, threshold } } : block));
    })
      .observe(knob, {attributes: true, attributeFilter: ['data-norm']});
  }
  byId('gateToggle').addEventListener('click', () => {
    applyChain(chainBlocks.map(block => block.id === 'gate' ? { ...block, on: gateOn } : block));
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
    vaultCaptureBtn: 'AI Capture jest w przygotowaniu.'
  };
  for (const [id, message] of Object.entries(unavailable))
    bindClick(id, () => toast(message));
  const tunerModal = byId('tunerModal');
  bindClick('tunerBtn', () => {
    tunerModal.showModal();
    renderTuner(tunerState);
    send('tuner', true);
  });
  bindClick('closeTuner', () => tunerModal.close());
  tunerModal.addEventListener('close', () => {
    send('tuner', false);
    byId('tunerBtn').focus();
  });
  byId('tunerMute').addEventListener('click', () => send('tunerMute', tunerState.tunerMute === false));
  byId('tunerUnits').addEventListener('click', event => {
    showTunerCents = !showTunerCents;
    event.currentTarget.textContent = showTunerCents ? 'Pokaż Hz' : 'Pokaż centy';
    renderTuner(tunerState);
  });
  byId('tunerReference').addEventListener('change', event => {
    const reference = event.currentTarget.valueAsNumber;
    if (Number.isFinite(reference)) send('tunerReference', clamp(reference, 400, 480));
    else event.currentTarget.value = (tunerState.tunerReference ?? 440).toFixed(1);
  });
  bindClick('metroBtn', () => send('metroToggle'));

  const tonePanel = byId('t3kSearchBtn').parentElement.parentElement;
  tonePanel.innerHTML = `
    <h2 class="text-sm font-bold text-white">TONE3000</h2>
    <form class="gc-tone-form" data-tone="connect">
      <button type="submit">Zaloguj się w przeglądarce</button>
      <details data-tone="client">
        <summary>Klucz publiczny TONE3000</summary>
        <input type="text" placeholder="t3k_pub_…" aria-label="Klucz publiczny TONE3000"
               maxlength="256" autocomplete="off" spellcheck="false">
      </details>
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
      <button type="button" data-tone="disconnect">Wyloguj z aplikacji</button>
    </div>
    <p class="text-xs text-zinc-400" role="status" data-tone="status">Zaloguj się, aby otworzyć katalog.</p>
    <div class="gc-tone-form" data-tone="active-panel" hidden>
      <strong data-tone="active"></strong>
      <button type="button" data-tone="unload">Przywróć Studio Crunch</button>
    </div>
    <h3 class="text-xs font-bold text-white">Pobrane brzmienia</h3>
    <p class="text-xs text-zinc-400" data-tone="empty">Brak pobranych modeli.</p>
    <ul class="space-y-2 text-xs" data-tone="downloaded"></ul>
    <ul class="space-y-2 text-xs" data-tone="models"></ul>
    <ul class="space-y-2 text-xs" data-tone="results"></ul>`;
  const tone = name => tonePanel.querySelector('[data-tone="' + name + '"]');
  for (const [form, command] of [['connect', 'toneConnect'], ['search', 'toneSearch']]) {
    tone(form).addEventListener('submit', event => {
      event.preventDefault();
      const input = tone(form).querySelector('input');
      if (form === 'connect' && input.required && !input.value.trim()) {
        tone('client').open = true;
        input.focus();
        return;
      }
      send(command, input.value);
      if (form === 'connect') input.value = '';
    });
  }
  for (const [button, command] of [['copy', 'toneCopyCode'], ['open', 'toneActivate'], ['disconnect', 'toneDisconnect']])
    tone(button).addEventListener('click', () => send(command));
  tone('unload').addEventListener('click', () => send('toneUnload'));
  tone('connect').noValidate = true;
  let toneConfigured;
  backend.addEventListener('toneState', state => {
    if (activeModel !== state.active || modelHasCab !== Boolean(state.activeCab)) {
      activeModel = state.active;
      modelHasCab = Boolean(state.activeCab);
      showEditor();
    }
    tone('connect').hidden = state.connected || state.pending;
    if (toneConfigured !== state.configured) {
      toneConfigured = state.configured;
      tone('client').open = !toneConfigured;
      tone('client').querySelector('input').required = !toneConfigured;
    }
    tone('activate').hidden = !state.code;
    tone('session').hidden = !state.canDisconnect;
    tone('disconnect').disabled = state.busy;
    tone('search').hidden = !state.connected;
    tone('code').textContent = state.code;
    tone('status').textContent = state.status;
    tone('connect').querySelector('button').disabled = state.busy;
    tone('search').querySelector('button').disabled = state.busy;
    tone('active-panel').hidden = !state.active;
    tone('unload').disabled = state.busy;
    tone('active').textContent = 'W torze: ' + state.active;
    const row = (title, value, actions) => {
      const entry = document.createElement('li');
      entry.className = 'gc-tone-form';
      const name = document.createElement('span');
      name.textContent = title;
      entry.append(name);
      for (const [label, command] of actions) {
        const button = document.createElement('button');
        button.textContent = label;
        button.setAttribute('aria-label', label + ' — ' + title);
        button.disabled = state.busy && command !== 'toneLibraryLoad';
        button.addEventListener('click', () => send(command, value));
        entry.append(button);
      }
      return entry;
    };
    const downloaded = state.downloaded || [];
    tone('empty').hidden = downloaded.length > 0;
    tone('downloaded').replaceChildren(...downloaded.map(item =>
      row(item.name + ' · ' + item.rate + ' Hz', item.id, [['Dodaj do toru', 'toneLibraryLoad']])));
    tone('results').replaceChildren(...(state.connected ? state.results : []).map(item =>
      row(item.title, item.id, [['Pokaż modele', 'toneModels']])));
    tone('models').replaceChildren(...(state.connected ? state.models : []).map((title, index) =>
      row(title, index, [['Pobierz', 'toneDownload'], ['Wczytaj do toru', 'toneLoad']])));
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
      chain: chainBlocks,
      mics: micBindings.map(binding => binding.read())
    };
  }
  function restoreControls(state) {
    for (const key of ['input', 'gate', 'output'])
      if (Number.isFinite(state[key])) applyNdspKnob(globalKnob(key), state[key]);
    const savedChain = (Array.isArray(state.chain) ? state.chain : defaultChain()).map(block => {
      if (block.id !== 'gate' || block.settings && Array.isArray(state.chain)) return block;
      const threshold = Number.isFinite(state.gate) ? Math.round((-90 + 70 * state.gate) * 10) / 10 : gateDefaults.threshold;
      return { ...block, on: Array.isArray(state.chain) || typeof state.gateOn !== 'boolean' ? block.on : state.gateOn,
        settings: { ...gateDefaults, threshold } };
    });
    applyChain(savedChain, true);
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
    if (taps.length > 1) {
      const bpm = clamp(60000 * (taps.length - 1) / (now - taps[0]), 30, 300);
      byId('bpmText').textContent = bpm.toFixed(1) + ' BPM';
      send('metroBpm', bpm);
    }
  });
  send('ready');
})();
