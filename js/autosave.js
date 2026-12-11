// Salvamento automático no IndexedDB (aguenta samples grandes).
import { store, onChange, setProject } from './state.js';
import { engine } from './engine.js';

const open = () => new Promise((resolve, reject) => {
  const r = indexedDB.open('zest-studio', 1);
  r.onupgradeneeded = () => r.result.createObjectStore('autosave');
  r.onsuccess = () => resolve(r.result);
  r.onerror = () => reject(r.error);
});

let db, timer = null;

function write() {
  clearTimeout(timer);
  timer = null;
  if (!db) return;
  const used = new Set(store.project.channels.map((c) => c.sampleId));
  const samples = [...store.samples].filter(([id]) => used.has(id))
    .map(([id, s]) => ({ id, name: s.name, dataUrl: s.dataUrl }));
  db.transaction('autosave', 'readwrite').objectStore('autosave')
    .put({ project: JSON.stringify(store.project), samples }, 'last');
}
function schedule() {
  clearTimeout(timer);
  timer = setTimeout(write, 600);
}

export async function initAutosave() {
  try {
    db = await open();
    const saved = await new Promise((resolve, reject) => {
      const r = db.transaction('autosave').objectStore('autosave').get('last');
      r.onsuccess = () => resolve(r.result);
      r.onerror = () => reject(r.error);
    });
    if (saved) {
      for (const s of saved.samples) {
        const bytes = await (await fetch(s.dataUrl)).arrayBuffer();
        // decodifica sem abrir o áudio ao vivo, que exige um clique do usuário
        const buffer = await new OfflineAudioContext(2, 1, 44100).decodeAudioData(bytes);
        store.samples.set(s.id, { name: s.name, dataUrl: s.dataUrl, buffer });
      }
      engine.stop();
      setProject(JSON.parse(saved.project));
    }
  } catch (err) {
    console.warn('Salvamento automático indisponível:', err);
  }
  onChange(schedule);
  // botões giratórios e faders não disparam onChange: salva ao soltar o mouse
  window.addEventListener('pointerup', schedule);
  window.addEventListener('pagehide', () => { if (timer) write(); });
  // se ainda há algo por gravar, o navegador pergunta antes de sair
  window.addEventListener('beforeunload', (e) => {
    if (!timer) return;
    write();
    e.preventDefault();
  });
}
