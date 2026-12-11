// Mixer: Master + inserts, com medidores e efeitos do canal selecionado.
import { store, emit, checkpoint, uid } from '../state.js';
import { EFFECTS, MAX_SLOTS, defaultsOf } from '../plugins.js';
import { engine } from '../engine.js';
import { h, knob, drag, hint } from './dom.js';
import { createWindow } from './windows.js';

const openSlots = new Set();

/** Coloca um plugin no insert selecionado do mixer. */
export function addPlugin(type) {
  const m = store.project.mixer[store.ui.insert];
  if (m.slots.length >= MAX_SLOTS) { hint(`${m.name} já tem ${MAX_SLOTS} plugins.`); return; }
  checkpoint();
  const slot = { id: uid(), type, on: true, params: defaultsOf(type) };
  m.slots.push(slot);
  openSlots.add(slot.id);
  hint(`${EFFECTS[type].name} adicionado em ${m.name}.`);
  emit();
}

function slotView(m, slot, index) {
  const def = EFFECTS[slot.type];
  if (!def) return null;
  const change = (fn) => () => { checkpoint(); fn(); emit(); };
  const swap = (to) => change(() => { [m.slots[index], m.slots[to]] = [m.slots[to], m.slots[index]]; });
  const open = openSlots.has(slot.id);
  return h('div', { class: 'slot' },
    h('div', { class: 'slot-head' },
      h('button', { class: `led${slot.on ? ' on' : ''}`, title: 'Ligar/desligar', onclick: change(() => { slot.on = !slot.on; }) }),
      h('button', { class: 'slot-name', 'aria-expanded': String(open), onclick: () => { if (open) openSlots.delete(slot.id); else openSlots.add(slot.id); emit(); } }, def.name),
      h('button', { class: 'slot-btn', title: 'Subir', disabled: index === 0, onclick: swap(index - 1) }, '▲'),
      h('button', { class: 'slot-btn', title: 'Descer', disabled: index === m.slots.length - 1, onclick: swap(index + 1) }, '▼'),
      h('button', { class: 'slot-btn', title: 'Remover', onclick: change(() => { m.slots.splice(index, 1); }) }, '✕')),
    open && h('div', { class: 'params' }, def.params.map((q) => h('label', { class: 'param' },
      knob({ label: q.label, min: q.min, max: q.max, def: q.def, format: q.format, value: slot.params[q.key] ?? q.def,
        onStart: checkpoint, onInput: (v) => { slot.params[q.key] = v; engine.sync(); } }),
      h('span', {}, q.label)))));
}

export function initMixer() {
  const win = createWindow('mixer', 'Mixer', { x: 120, y: 100, w: 940, h: 440, open: false });
  const strips = h('div', { class: 'strips' });
  const fx = h('div', { class: 'fx' });
  win.body.append(h('div', { class: 'mixer' }, strips, fx));
  let meters = [];

  function fader(m) {
    const thumb = h('div', { class: 'thumb' });
    const el = h('div', { class: 'fader', role: 'slider', 'aria-label': `Volume ${m.name}` }, thumb);
    const place = () => { thumb.style.bottom = `calc(${m.vol * 100}% - ${m.vol * 14}px)`; };
    const set = (v) => {
      m.vol = Math.min(1, Math.max(0, v));
      place();
      engine.sync();
      const db = 20 * Math.log10(m.vol * 1.25);
      hint(`${m.name}: ${m.vol ? `${db.toFixed(1)} dB` : '-∞ dB'}`);
    };
    el.addEventListener('pointerdown', (e) => {
      e.preventDefault();
      checkpoint();
      const start = m.vol, height = el.clientHeight - 14;
      drag(e, (_, dy) => set(start - dy / height));
    });
    el.addEventListener('dblclick', () => { checkpoint(); set(0.8); });
    place();
    return el;
  }

  function render() {
    const mixer = store.project.mixer;
    meters = [];
    strips.replaceChildren(...mixer.map((m, i) => {
      const meter = h('div', { class: 'meter-fill' });
      meters.push({ el: meter, value: 0 });
      return h('div', {
        class: `strip${i === store.ui.insert ? ' selected' : ''}${i === 0 ? ' master' : ''}`,
        onpointerdown: () => {
          if (store.ui.insert === i) return;
          store.ui.insert = i;
          strips.querySelectorAll('.strip').forEach((s, k) => s.classList.toggle('selected', k === i));
          renderFx();
        },
      },
      h('div', { class: 'strip-num' }, i === 0 ? 'M' : String(i)),
      h('div', { class: 'strip-name' }, m.name),
      h('div', { class: 'strip-mid' }, h('div', { class: 'meter' }, meter), fader(m)),
      knob({ label: `${m.name} panorama`, min: -1, max: 1, value: m.pan, def: 0, onStart: checkpoint, onInput: (v) => { m.pan = v; engine.sync(); } }),
      h('button', { class: `led${m.mute ? '' : ' on'}`, title: 'Ligar/silenciar', onclick: () => { checkpoint(); m.mute = !m.mute; emit(); } }));
    }));
    renderFx();
  }

  function renderFx() {
    const i = store.ui.insert, m = store.project.mixer[i];
    const par = (label, key, min, max, def, fmt) => h('label', { class: 'param' },
      knob({ label, min, max, def, value: m.fx[key], format: fmt, onStart: checkpoint, onInput: (v) => { m.fx[key] = v; engine.sync(); } }),
      h('span', {}, label));
    const db = (v) => `${v.toFixed(1)} dB`;
    fx.replaceChildren(
      h('input', { value: m.name, 'aria-label': 'Nome do insert', onchange: (e) => { checkpoint(); m.name = e.target.value.trim() || m.name; emit(); } }),
      h('h4', {}, 'Equalizador'),
      h('div', { class: 'params' }, par('Grave', 'low', -18, 18, 0, db), par('Médio', 'mid', -18, 18, 0, db), par('Agudo', 'high', -18, 18, 0, db)),
      h('h4', {}, `Plugins (${m.slots.length}/${MAX_SLOTS})`),
      ...m.slots.map((slot, k) => slotView(m, slot, k)).filter(Boolean),
      h('select', { 'aria-label': 'Adicionar plugin', onchange: (e) => { if (e.target.value) addPlugin(e.target.value); } },
        h('option', { value: '' }, '+ Adicionar plugin'),
        Object.entries(EFFECTS).map(([k, v]) => h('option', { value: k }, v.name))),
      i === 0 ? h('p', { class: 'note' }, 'O Master tem um limiter de proteção sempre ativo.') : '');
  }

  return {
    render,
    frame() {
      if (!win.visible) return;
      meters.forEach((m, i) => {
        const next = Math.max(Math.min(1, engine.level(i)), m.value * 0.88);
        if (Math.abs(next - m.value) < 0.002) return;
        m.value = next < 0.003 ? 0 : next;
        m.el.style.transform = `scaleY(${Math.sqrt(m.value)})`;
      });
    },
  };
}
