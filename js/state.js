// Modelo do projeto, eventos e desfazer/refazer.
export const STEPS_PER_BAR = 16;
export const PLAYLIST_TRACKS = 24;
export const COLORS = ['#ff9f43', '#4bd0a0', '#5aa9ff', '#e86a92', '#c28bff', '#f4d35e', '#5ee0e6', '#ff6b6b'];

let nextId = 1;
export const uid = () => `${Date.now().toString(36)}-${(nextId++).toString(36)}`;

export const INSTRUMENTS = {
  kick: 'Bumbo', snare: 'Caixa', hat: 'Chimbal', clap: 'Palma',
  synth: 'Zest Synth', fm: 'Zest FM', pluck: 'Zest Pluck', bass808: 'Zest 808', sampler: 'Sampler',
};
const MELODIC = ['synth', 'fm', 'pluck', 'bass808'];
/** Nota usada nos passos do Channel Rack e na pré-escuta. */
export const defaultKey = (ch) => (ch.type === 'bass808' ? 36 : MELODIC.includes(ch.type) ? 48 : 60);

export function makeChannel(type, name, i = 0) {
  return {
    id: uid(), type, name: name || INSTRUMENTS[type], color: COLORS[i % COLORS.length],
    vol: 0.8, pan: 0, mute: false, insert: 0, sampleId: null,
    params: { wave: 'sawtooth', attack: 0.005, decay: 0.2, sustain: 0.6, release: 0.15, cutoff: 5000, res: 1, detune: 8,
      ratio: 2, amount: 3, damping: 0.5, drive: 0.3, length: 0.9 },
  };
}

export const makePattern = (n) => ({ id: uid(), name: `Pattern ${n}`, notes: {} });

export function makeInsert(i) {
  return { name: i === 0 ? 'Master' : `Insert ${i}`, vol: 0.8, pan: 0, mute: false,
    fx: { low: 0, mid: 0, high: 0 }, slots: [] };
}

function demoProject() {
  const channels = [
    makeChannel('kick', null, 0), makeChannel('clap', null, 1), makeChannel('hat', null, 2),
    makeChannel('snare', null, 3), makeChannel('synth', 'Baixo', 4),
  ];
  channels.forEach((c, i) => { c.insert = i + 1; });
  Object.assign(channels[4].params, { cutoff: 900, res: 4, release: 0.08 });
  const pat = makePattern(1);
  const steps = (ch, list) => { pat.notes[ch.id] = list.map((s) => ({ start: s, len: 1, key: 60, vel: 0.8 })); };
  steps(channels[0], [0, 4, 8, 12]);
  steps(channels[1], [4, 12]);
  steps(channels[2], [2, 6, 10, 14]);
  pat.notes[channels[4].id] = [[0, 36], [3, 36], [6, 39], [8, 41], [11, 36], [14, 34]]
    .map(([start, key]) => ({ start, len: 2, key, vel: 0.8 }));
  const mixer = Array.from({ length: 13 }, (_, i) => makeInsert(i));
  mixer[2].slots.push({ id: uid(), type: 'reverb', on: true, params: { size: 1.4, mix: 0.25 } });
  return {
    version: 1, name: 'Demo', bpm: 128, swing: 0, masterPitch: 0,
    channels, patterns: [pat],
    clips: [0, 1, 2, 3].map((b) => ({ id: uid(), pattern: pat.id, track: 0, start: b * 16, len: 16 })),
    mutedTracks: [],
    mixer,
  };
}

export const store = {
  project: demoProject(),
  samples: new Map(), // id -> { name, dataUrl, buffer }
  ui: { patternId: null, channelId: null, insert: 0, mode: 'pat', snap: 1, metronome: false, typing: false, record: false },
};

function fixSelection() {
  const p = store.project, ui = store.ui;
  if (!p.patterns.some((x) => x.id === ui.patternId)) ui.patternId = p.patterns[0].id;
  if (!p.channels.some((x) => x.id === ui.channelId)) ui.channelId = p.channels[0]?.id ?? null;
}
fixSelection();

const listeners = new Set();
export const onChange = (fn) => listeners.add(fn);
let pending = false;
/** Agrupa várias mudanças em um único redesenho por quadro. */
export function emit() {
  fixSelection();
  if (pending) return;
  pending = true;
  queueMicrotask(() => { pending = false; listeners.forEach((fn) => fn()); });
}

const undoStack = [], redoStack = [];
const snapshot = () => JSON.stringify(store.project);
/** Chame ANTES de alterar o projeto. */
export function checkpoint() {
  undoStack.push(snapshot());
  if (undoStack.length > 100) undoStack.shift();
  redoStack.length = 0;
}
function travel(from, to) {
  if (!from.length) return;
  to.push(snapshot());
  store.project = JSON.parse(from.pop());
  emit();
}
export const undo = () => travel(undoStack, redoStack);
export const redo = () => travel(redoStack, undoStack);

export function setProject(project) {
  store.project = project;
  undoStack.length = redoStack.length = 0;
  emit();
}
export const newProject = () => {
  const p = demoProject();
  p.name = 'Sem título';
  p.patterns[0].notes = {};
  p.clips = [];
  p.mixer.forEach((m) => { m.slots = []; });
  setProject(p);
};

export const currentPattern = () => store.project.patterns.find((p) => p.id === store.ui.patternId);
export const currentChannel = () => store.project.channels.find((c) => c.id === store.ui.channelId);
export function notesOf(channelId, pattern = currentPattern()) {
  return (pattern.notes[channelId] ||= []);
}
export function patternLength(pattern) {
  let end = 0;
  for (const list of Object.values(pattern.notes)) for (const n of list) end = Math.max(end, n.start + n.len);
  return Math.max(1, Math.ceil(end / STEPS_PER_BAR)) * STEPS_PER_BAR;
}
export const songLength = () =>
  Math.max(STEPS_PER_BAR, Math.ceil(Math.max(0, ...store.project.clips.map((c) => c.start + c.len)) / STEPS_PER_BAR) * STEPS_PER_BAR);
