// Channel Rack: sequenciador de passos e ajustes de cada canal.
import { store, emit, checkpoint, currentPattern, currentChannel, notesOf, patternLength, makeChannel, uid, defaultKey, INSTRUMENTS, COLORS } from '../state.js';
import { engine } from '../engine.js';
import { h, knob, hint } from './dom.js';
import { createWindow, getWindow } from './windows.js';

let win, list, cells = [], lastStep = -1;
let painting = null;
window.addEventListener('pointerup', () => { painting = null; });

export function addChannel(type, name, extra = {}) {
  checkpoint();
  const p = store.project;
  const ch = Object.assign(makeChannel(type, name, p.channels.length), extra);
  ch.insert = Math.min(p.mixer.length - 1, p.channels.length + 1);
  p.channels.push(ch);
  store.ui.channelId = ch.id;
  emit();
  return ch;
}

export async function importSample(file) {
  const dataUrl = await new Promise((resolve, reject) => {
    const r = new FileReader();
    r.onload = () => resolve(r.result);
    r.onerror = reject;
    r.readAsDataURL(file);
  });
  try {
    const buffer = await engine.decode(await file.arrayBuffer());
    const id = uid();
    store.samples.set(id, { name: file.name, dataUrl, buffer });
    addChannel('sampler', file.name.replace(/\.[^.]+$/, ''), { sampleId: id });
    hint(`Sample importado: ${file.name}`);
  } catch {
    hint(`Não foi possível ler "${file.name}" como áudio.`);
  }
}

function setStep(ch, step, on) {
  const notes = notesOf(ch.id);
  const i = notes.findIndex((n) => Math.floor(n.start) === step);
  if (on && i < 0) notes.push({ start: step, len: 1, key: defaultKey(ch), vel: 0.8 });
  else if (!on && i >= 0) {
    const kept = notes.filter((n) => Math.floor(n.start) !== step);
    currentPattern().notes[ch.id] = kept;
  } else return;
  emit();
}

function row(ch, length) {
  const p = store.project;
  const filled = new Set((currentPattern().notes[ch.id] || []).map((n) => Math.floor(n.start)));
  const steps = h('div', { class: 'steps' });
  const rowCells = [];
  for (let s = 0; s < length; s++) {
    const cell = h('button', {
      class: `step${Math.floor(s / 4) % 2 ? ' alt' : ''}${filled.has(s) ? ' on' : ''}`,
      'aria-label': `${ch.name} passo ${s + 1}`,
      onpointerdown: (e) => {
        e.preventDefault();
        cell.releasePointerCapture?.(e.pointerId);
        const on = e.button !== 2 && !cell.classList.contains('on');
        painting = { on, channel: ch.id };
        checkpoint();
        cell.classList.toggle('on', on);
        if (on) engine.preview(ch, defaultKey(ch));
        setStep(ch, s, on);
      },
      onpointerenter: () => {
        if (painting?.channel !== ch.id) return;
        cell.classList.toggle('on', painting.on);
        setStep(ch, s, painting.on);
      },
    });
    rowCells.push(cell);
    steps.append(cell);
  }
  cells.push(rowCells);

  const select = () => { store.ui.channelId = ch.id; emit(); };
  return h('div', { class: `ch-row${ch.id === store.ui.channelId ? ' selected' : ''}` },
    h('button', {
      class: `led${ch.mute ? '' : ' on'}`, title: 'Ligar/silenciar (Ctrl+clique: solo)',
      onclick: (e) => {
        checkpoint();
        if (e.ctrlKey) {
          const solo = p.channels.every((c) => c.mute === (c !== ch));
          p.channels.forEach((c) => { c.mute = solo ? false : c !== ch; });
        } else ch.mute = !ch.mute;
        emit();
      },
    }),
    knob({ label: `${ch.name} panorama`, min: -1, max: 1, value: ch.pan, def: 0, onStart: checkpoint, onInput: (v) => { ch.pan = v; engine.sync(); } }),
    knob({ label: `${ch.name} volume`, value: ch.vol, def: 0.8, onStart: checkpoint, onInput: (v) => { ch.vol = v; engine.sync(); } }),
    h('input', {
      class: 'num', type: 'number', min: 0, max: p.mixer.length - 1, value: ch.insert, title: 'Canal do mixer',
      onchange: (e) => {
        checkpoint();
        ch.insert = Math.min(p.mixer.length - 1, Math.max(0, Math.round(+e.target.value) || 0));
        emit();
      },
    }),
    h('button', {
      class: 'ch-name', style: `--c:${ch.color}`, title: 'Clique: ajustes do canal · Botão direito: piano roll',
      onclick: () => { engine.preview(ch, defaultKey(ch)); select(); getWindow('settings').show(); },
      oncontextmenu: (e) => { e.preventDefault(); select(); getWindow('pianoroll').show(); },
    }, ch.name),
    h('button', { class: 'mini', title: 'Abrir no piano roll', onclick: () => { select(); getWindow('pianoroll').show(); } }, '♪'),
    steps);
}

function render() {
  const length = patternLength(currentPattern());
  cells = [];
  lastStep = -1;
  list.replaceChildren(
    ...store.project.channels.map((ch) => row(ch, length)),
    h('div', { class: 'ch-add' },
      h('select', {
        'aria-label': 'Adicionar canal',
        onchange: (e) => { if (e.target.value) addChannel(e.target.value); },
      }, h('option', { value: '' }, '+ Adicionar canal'),
      Object.entries(INSTRUMENTS).filter(([k]) => k !== 'sampler').map(([k, v]) => h('option', { value: k }, v)))));
  win.setTitle(`Channel Rack — ${currentPattern().name}`);
}

function renderSettings(settings) {
  const ch = currentChannel();
  if (!ch) { settings.body.replaceChildren(); return; }
  settings.setTitle(`Canal — ${ch.name}`);
  const par = (label, key, min, max, fmt) => h('label', { class: 'param' },
    knob({ label, min, max, value: ch.params[key], format: fmt, onStart: checkpoint, onInput: (v) => { ch.params[key] = v; } }),
    h('span', {}, label));
  const sec = (v) => `${(v * 1000).toFixed(0)} ms`;
  const PARAMS = {
    synth: () => [par('Ataque', 'attack', 0.001, 2, sec), par('Decay', 'decay', 0.01, 2, sec),
      par('Sustain', 'sustain', 0, 1), par('Release', 'release', 0.01, 3, sec),
      par('Cutoff', 'cutoff', 60, 16000, (v) => `${v.toFixed(0)} Hz`), par('Ressonância', 'res', 0.1, 20, (v) => v.toFixed(1)),
      par('Detune', 'detune', 0, 50, (v) => `${v.toFixed(0)} cents`)],
    fm: () => [par('Razão', 'ratio', 0.25, 12, (v) => v.toFixed(2)), par('Intensidade', 'amount', 0, 12, (v) => v.toFixed(1)),
      par('Decay', 'decay', 0.01, 2, sec), par('Release', 'release', 0.01, 3, sec)],
    pluck: () => [par('Abafamento', 'damping', 0, 1), par('Release', 'release', 0.01, 1, sec)],
    bass808: () => [par('Duração', 'length', 0.1, 3, sec), par('Drive', 'drive', 0, 1)],
  };
  settings.body.replaceChildren(h('div', { class: 'settings' },
    h('div', { class: 'field' }, h('span', {}, 'Nome'),
      h('input', { value: ch.name, onchange: (e) => { checkpoint(); ch.name = e.target.value.trim() || ch.name; emit(); } })),
    h('div', { class: 'field' }, h('span', {}, 'Cor'),
      h('div', { class: 'swatches' }, COLORS.map((c) => h('button', {
        class: `swatch${c === ch.color ? ' on' : ''}`, style: `background:${c}`, 'aria-label': `Cor ${c}`,
        onclick: () => { checkpoint(); ch.color = c; emit(); },
      })))),
    ch.type === 'synth' && h('div', { class: 'field' }, h('span', {}, 'Onda'),
      h('select', { onchange: (e) => { checkpoint(); ch.params.wave = e.target.value; engine.preview(ch, defaultKey(ch)); } },
        ['sawtooth', 'square', 'triangle', 'sine'].map((w) => h('option', { value: w, selected: w === ch.params.wave },
          { sawtooth: 'Serra', square: 'Quadrada', triangle: 'Triangular', sine: 'Senoide' }[w])))),
    PARAMS[ch.type] && h('div', { class: 'params' }, PARAMS[ch.type]()),
    h('div', { class: 'field' },
      h('button', { class: 'btn', onclick: () => engine.preview(ch, defaultKey(ch)) }, '▶ Ouvir'),
      h('button', {
        class: 'btn', onclick: () => {
          checkpoint();
          const p = store.project;
          p.channels = p.channels.filter((c) => c.id !== ch.id);
          p.patterns.forEach((pat) => delete pat.notes[ch.id]);
          settings.hide();
          emit();
        },
      }, 'Excluir canal'))));
}

export function initChannelRack() {
  win = createWindow('channelrack', 'Channel Rack', { x: 20, y: 20, w: 700, h: 270 });
  list = h('div', { class: 'rack' });
  list.addEventListener('contextmenu', (e) => e.preventDefault());
  win.body.append(list);
  const settings = createWindow('settings', 'Canal', { x: 740, y: 20, w: 340, h: 300, open: false });
  settings.onShow = () => renderSettings(settings);

  return {
    render() { render(); if (settings.visible) renderSettings(settings); },
    frame(position) {
      const step = engine.playing && store.ui.mode === 'pat' ? Math.floor(position) : -1;
      if (step === lastStep) return;
      for (const r of cells) {
        r[lastStep]?.classList.remove('now');
        r[step]?.classList.add('now');
      }
      lastStep = step;
    },
  };
}
