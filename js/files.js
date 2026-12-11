// Salvar, abrir e exportar.
import { store, setProject } from './state.js';
import { engine } from './engine.js';
import { download, hint } from './ui/dom.js';

const safeName = () => store.project.name.replace(/[^\p{L}\p{N} _-]/gu, '').trim() || 'projeto';

export function saveProject() {
  const used = new Set(store.project.channels.map((c) => c.sampleId));
  const samples = [...store.samples].filter(([id]) => used.has(id))
    .map(([id, s]) => ({ id, name: s.name, dataUrl: s.dataUrl }));
  download(new Blob([JSON.stringify({ project: store.project, samples })], { type: 'application/json' }), `${safeName()}.zest`);
  hint('Projeto salvo.');
}

export async function openProject(file) {
  try {
    const { project, samples = [] } = JSON.parse(await file.text());
    if (project?.version !== 1 || !project.patterns?.length || !Array.isArray(project.channels) || !Array.isArray(project.mixer)) {
      throw new Error('formato');
    }
    for (const s of samples) {
      // só aceita áudio embutido; nunca busca endereços externos
      if (!String(s.dataUrl).startsWith('data:')) continue;
      const bytes = await (await fetch(s.dataUrl)).arrayBuffer();
      store.samples.set(s.id, { name: s.name, dataUrl: s.dataUrl, buffer: await engine.decode(bytes) });
    }
    engine.stop();
    setProject(project);
    hint(`Aberto: ${file.name}`);
  } catch {
    hint(`"${file.name}" não é um projeto válido do Zest Studio.`);
  }
}

export async function exportWav() {
  hint('Renderizando WAV…');
  const blob = await engine.renderWav(store.ui.mode);
  download(blob, `${safeName()}.wav`);
  hint(`WAV exportado (${store.ui.mode === 'pat' ? 'pattern atual' : 'música inteira'}).`);
}
