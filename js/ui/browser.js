// Navegador lateral: patterns, instrumentos e samples.
import { store, emit, defaultKey, INSTRUMENTS } from '../state.js';
import { engine } from '../engine.js';
import { h } from './dom.js';
import { addChannel, importSample } from './channelrack.js';
import { addPlugin } from './mixer.js';
import { getWindow } from './windows.js';
import { EFFECTS } from '../plugins.js';

export function initBrowser() {
  const root = document.getElementById('browser');
  const picker = h('input', {
    type: 'file', accept: 'audio/*', multiple: true, hidden: true,
    onchange: async (e) => { for (const f of e.target.files) await importSample(f); e.target.value = ''; },
  });
  const closed = new Set();
  const folder = (name, items) => {
    const d = h('details', { open: !closed.has(name) }, h('summary', {}, name), items);
    d.addEventListener('toggle', () => { if (d.open) closed.delete(name); else closed.add(name); });
    return d;
  };
  const item = (label, onclick, selected) => h('button', { class: `item${selected ? ' selected' : ''}`, onclick }, label);

  return {
    render() {
      root.replaceChildren(
        h('div', { class: 'browser-title' }, 'Browser'),
        folder('Patterns', store.project.patterns.map((p) =>
          item(p.name, () => { store.ui.patternId = p.id; emit(); }, p.id === store.ui.patternId))),
        folder('Instrumentos', Object.entries(INSTRUMENTS).filter(([k]) => k !== 'sampler')
          .map(([k, v]) => item(`+ ${v}`, () => { const ch = addChannel(k); engine.preview(ch, defaultKey(ch)); }))),
        folder('Efeitos', Object.entries(EFFECTS).map(([k, v]) =>
          item(`+ ${v.name}`, () => { getWindow('mixer').show(); addPlugin(k); }))),
        folder('Samples', [
          ...[...store.samples].map(([id, s]) => item(s.name, () => engine.preview({ ...store.project.channels.find((c) => c.sampleId === id) }))),
          item('+ Importar áudio…', () => picker.click()),
        ]),
        picker);
    },
  };
}
