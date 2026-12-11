import { store, emit, onChange, checkpoint, undo, redo, newProject, currentPattern, currentChannel, notesOf, makePattern, INSTRUMENTS } from './state.js';
import { EFFECTS } from './plugins.js';
import { engine } from './engine.js';
import { h, knob, hint } from './ui/dom.js';
import { getWindow, activeWindow } from './ui/windows.js';
import { initChannelRack, addChannel, importSample } from './ui/channelrack.js';
import { initPianoRoll } from './ui/pianoroll.js';
import { initPlaylist } from './ui/playlist.js';
import { initMixer, addPlugin } from './ui/mixer.js';
import { initBrowser } from './ui/browser.js';
import { saveProject, openProject, exportWav } from './files.js';
import { initAutosave } from './autosave.js';

const $ = (id) => document.getElementById(id);

const rack = initChannelRack();
const playlist = initPlaylist();
const piano = initPianoRoll();
const mixer = initMixer();
const browser = initBrowser();
getWindow('channelrack').focus();

// ---------- ações ----------
const openPicker = h('input', {
  type: 'file', accept: '.zest,.json', hidden: true,
  onchange: (e) => { if (e.target.files[0]) openProject(e.target.files[0]); e.target.value = ''; },
});
const samplePicker = h('input', {
  type: 'file', accept: 'audio/*', hidden: true,
  onchange: (e) => { if (e.target.files[0]) importSample(e.target.files[0]); e.target.value = ''; },
});
document.body.append(openPicker, samplePicker);

function addPattern(clone) {
  checkpoint();
  const p = store.project;
  const pat = makePattern(p.patterns.length + 1);
  if (clone) pat.notes = structuredClone(currentPattern().notes);
  p.patterns.push(pat);
  store.ui.patternId = pat.id;
  emit();
}
function stepPattern(delta) {
  const list = store.project.patterns;
  const i = list.findIndex((p) => p.id === store.ui.patternId) + delta;
  if (list[i]) { store.ui.patternId = list[i].id; emit(); }
  else if (delta > 0) addPattern();
}
function renamePattern() {
  const name = window.prompt('Nome do pattern', currentPattern().name)?.trim();
  if (name) { checkpoint(); currentPattern().name = name; emit(); }
}
function toggleBrowser() { $('browser').hidden = !$('browser').hidden; updateButtons(); }
function setMode(mode) {
  const was = engine.playing;
  engine.stop();
  store.ui.mode = mode;
  engine.startPos = 0;
  if (was) engine.play();
  emit();
}
const flip = (key) => { store.ui[key] = !store.ui[key]; updateButtons(); };
function stop() { engine.stop(); engine.startPos = 0; updateButtons(); }
function playPause() {
  if (engine.playing) {
    const at = Math.floor(engine.position());
    engine.stop();
    engine.startPos = at;
  } else engine.play();
  updateButtons();
}

// ---------- menus ----------
const toggleWin = (id) => getWindow(id).toggle();
const MENUS = {
  ARQUIVO: [
    ['Novo projeto', '', () => { if (window.confirm('Descartar o projeto atual e começar um novo?')) { stop(); newProject(); } }],
    ['Abrir…', 'Ctrl+O', () => openPicker.click()],
    ['Salvar', 'Ctrl+S', saveProject],
    ['Exportar WAV', 'Ctrl+R', exportWav],
  ],
  EDITAR: [['Desfazer', 'Ctrl+Z', undo], ['Refazer', 'Ctrl+Y', redo]],
  ADICIONAR: [
    ...Object.entries(INSTRUMENTS).filter(([k]) => k !== 'sampler').map(([k, v]) => [v, '', () => addChannel(k)]),
    ['Sample de áudio…', '', () => samplePicker.click()],
  ],
  EFEITOS: Object.entries(EFFECTS).map(([k, v]) => [v.name, '', () => { getWindow('mixer').show(); addPlugin(k); }]),
  PATTERNS: [
    ['Novo pattern', 'F4', () => addPattern()], ['Clonar pattern', '', () => addPattern(true)],
    ['Renomear…', 'F2', renamePattern],
  ],
  VER: [
    ['Playlist', 'F5', () => toggleWin('playlist')], ['Channel Rack', 'F6', () => toggleWin('channelrack')],
    ['Piano roll', 'F7', () => toggleWin('pianoroll')], ['Mixer', 'F9', () => toggleWin('mixer')],
    ['Browser', 'Alt+F8', toggleBrowser],
  ],
  OPÇÕES: [
    ['Metrônomo', 'Ctrl+M', () => flip('metronome')],
    ['Teclado do computador como piano', 'Ctrl+T', () => flip('typing')],
  ],
  AJUDA: [['Atalhos', 'F1', () => $('help').showModal()]],
};
let openMenu = null;
function closeMenu() { openMenu?.remove(); openMenu = null; }
function showMenu(button, items) {
  closeMenu();
  const r = button.getBoundingClientRect();
  openMenu = h('div', { class: 'menu', style: `left:${r.left}px;top:${r.bottom}px` },
    items.map(([label, key, fn]) => h('button', { onclick: () => { closeMenu(); fn(); } }, h('span', {}, label), h('kbd', {}, key))));
  openMenu.dataset.for = button.textContent;
  document.body.append(openMenu);
}
$('menubar').append(...Object.entries(MENUS).map(([name, items]) => {
  const b = h('button', {
    onclick: () => (openMenu?.dataset.for === name ? closeMenu() : showMenu(b, items)),
    onpointerenter: () => { if (openMenu && openMenu.dataset.for !== name) showMenu(b, items); },
  }, name);
  return b;
}));
document.addEventListener('pointerdown', (e) => { if (!e.target.closest('.menu,#menubar')) closeMenu(); });

// ---------- barra de transporte ----------
$('btn-play').onclick = playPause;
$('btn-stop').onclick = stop;
$('btn-record').onclick = () => {
  flip('record');
  if (store.ui.record) { store.ui.typing = true; updateButtons(); hint('Gravação armada: toque no teclado do computador com o transporte rodando.'); }
};
$('btn-pat').onclick = () => setMode('pat');
$('btn-song').onclick = () => setMode('song');
$('btn-metro').onclick = () => flip('metronome');
$('btn-typing').onclick = () => flip('typing');
$('btn-prev').onclick = () => stepPattern(-1);
$('btn-next').onclick = () => stepPattern(1);
$('pattern-select').onchange = (e) => { store.ui.patternId = e.target.value; e.target.blur(); emit(); };
$('btn-undo').onclick = undo;
$('btn-redo').onclick = redo;
$('btn-save').onclick = saveProject;
$('btn-export').onclick = exportWav;
for (const b of document.querySelectorAll('[data-toggle]')) {
  b.onclick = () => (b.dataset.toggle === 'browser' ? toggleBrowser() : toggleWin(b.dataset.toggle));
}
const tempo = $('tempo');
tempo.onchange = () => {
  checkpoint();
  store.project.bpm = Math.min(522, Math.max(10, +tempo.value || 130));
  engine.sync();
  tempo.blur();
  emit();
};

let knobProject = null;
function renderMasterKnobs() {
  if (knobProject === store.project) return;
  knobProject = store.project;
  const p = store.project, m = p.mixer[0];
  const item = (label, el) => h('label', { class: 'master-knob' }, el, h('span', {}, label));
  $('master-knobs').replaceChildren(
    item('VOL', knob({ label: 'Volume master', value: m.vol, def: 0.8, onStart: checkpoint, onInput: (v) => { m.vol = v; engine.sync(); } })),
    item('PITCH', knob({ label: 'Pitch master', min: -12, max: 12, value: p.masterPitch, def: 0, format: (v) => `${Math.round(v)} semitons`, onStart: checkpoint, onInput: (v) => { p.masterPitch = Math.round(v); } })),
    item('SWING', knob({ label: 'Swing', value: p.swing, def: 0, onStart: checkpoint, onInput: (v) => { p.swing = v; } })));
}

function updateButtons() {
  const ui = store.ui;
  const set = (id, on) => { $(id).classList.toggle('on', on); $(id).setAttribute('aria-pressed', on); };
  set('btn-play', engine.playing);
  $('btn-play').textContent = engine.playing ? '❚❚' : '▶';
  set('btn-record', ui.record);
  set('btn-pat', ui.mode === 'pat');
  set('btn-song', ui.mode === 'song');
  set('btn-metro', ui.metronome);
  set('btn-typing', ui.typing);
  for (const b of document.querySelectorAll('[data-toggle]')) {
    const id = b.dataset.toggle;
    b.classList.toggle('on', id === 'browser' ? !$('browser').hidden : getWindow(id).visible);
  }
}
document.addEventListener('winchange', () => { updateButtons(); for (const v of [piano, playlist]) v.render(); });

function renderAll() {
  engine.sync();
  tempo.value = store.project.bpm;
  $('pattern-select').replaceChildren(...store.project.patterns.map((p) =>
    h('option', { value: p.id, selected: p.id === store.ui.patternId }, p.name)));
  renderMasterKnobs();
  for (const v of [rack, piano, playlist, mixer, browser]) v.render();
  updateButtons();
}
onChange(renderAll);

// ---------- teclado ----------
const LOW = 'zsxdcvgbhnjm', HIGH = 'q2w3er5t6y7ui9o0p';
const CODE_CHAR = (code) => (code.startsWith('Key') ? code.slice(3) : code.startsWith('Digit') ? code.slice(5) : '').toLowerCase();
function typedKey(e) {
  const c = CODE_CHAR(e.code);
  if (!c) return null;
  if (LOW.includes(c)) return 48 + LOW.indexOf(c);
  if (HIGH.includes(c)) return 60 + HIGH.indexOf(c);
  return null;
}

window.addEventListener('keydown', (e) => {
  if ($('help').open) return;
  // Só campos de texto "engolem" teclas; seletores e campos numéricos não podem
  // deixar o F5 recarregar a página nem o Espaço parar de controlar o transporte.
  const typingText = e.target.matches('textarea,input:not([type=number]):not([type=file])');
  const inField = e.target.matches('input,textarea,select');
  const global = /^F\d$/.test(e.key) || ((e.ctrlKey || e.metaKey) && ['s', 'o', 'r'].includes(e.key.toLowerCase()))
    || (e.code === 'Space' && !typingText);
  if (inField && !global) return;
  const k = e.key.toLowerCase();
  const done = () => { e.preventDefault(); };

  const fkeys = { F5: 'playlist', F6: 'channelrack', F7: 'pianoroll', F9: 'mixer' };
  if (fkeys[e.key]) { done(); toggleWin(fkeys[e.key]); return; }
  if (e.key === 'F8' && e.altKey) { done(); toggleBrowser(); return; }
  if (e.key === 'F1') { done(); $('help').showModal(); return; }
  if (e.key === 'F2') { done(); renamePattern(); return; }
  if (e.key === 'F4') { done(); addPattern(); return; }
  if (e.code === 'Space') { done(); if (!e.repeat) { if (engine.playing) stop(); else playPause(); } return; }
  if (e.key === 'Escape') { if (openMenu) closeMenu(); else activeWindow()?.hide(); return; }

  if (e.ctrlKey || e.metaKey) {
    const actions = {
      s: saveProject, o: () => openPicker.click(), r: exportWav,
      z: e.shiftKey || e.altKey ? redo : undo, y: redo,
      m: () => flip('metronome'), t: () => flip('typing'),
    };
    if (actions[k]) { done(); actions[k](); return; }
  }
  if (store.ui.typing && !e.ctrlKey && !e.altKey) {
    const key = typedKey(e);
    const ch = currentChannel();
    if (key !== null && ch) {
      done();
      if (e.repeat) return;
      engine.preview(ch, key);
      if (store.ui.record && engine.playing && store.ui.mode === 'pat') {
        checkpoint();
        const snap = store.ui.snap;
        const start = Math.floor(engine.position() / snap) * snap;
        notesOf(ch.id).push({ start, len: 1, key, vel: 0.8 });
        emit();
      }
      return;
    }
  }
  if (activeWindow()?.id === 'pianoroll' && piano.key(e)) { done(); return; }
  if (k === 'l' && !e.ctrlKey) setMode(store.ui.mode === 'pat' ? 'song' : 'pat');
  else if (e.key === '+' || e.key === '=') stepPattern(1);
  else if (e.key === '-') stepPattern(-1);
});

// arrastar arquivos para a janela
window.addEventListener('dragover', (e) => e.preventDefault());
window.addEventListener('drop', async (e) => {
  e.preventDefault();
  for (const f of e.dataTransfer.files) {
    if (/\.(zest|json)$/i.test(f.name)) await openProject(f);
    else await importSample(f);
  }
});
// botões não ficam com foco, para o Espaço sempre controlar o transporte
document.addEventListener('click', (e) => { if (e.detail) e.target.closest('button')?.blur(); });

// ---------- um único laço de animação para tudo ----------
const timeEl = $('time'), cpuEl = $('cpu'), fpsEl = $('fps');
let frames = 0, since = performance.now(), lastTime = '';
function frame(now) {
  const pos = engine.position();
  const seconds = pos * (60 / store.project.bpm / 4);
  const text = `${Math.floor(seconds / 60)}:${String(Math.floor(seconds % 60)).padStart(2, '0')}:${String(Math.floor((seconds % 1) * 100)).padStart(2, '0')}`;
  if (text !== lastTime) { timeEl.textContent = lastTime = text; }
  rack.frame(pos);
  piano.frame(pos);
  playlist.frame(pos);
  mixer.frame();
  frames++;
  if (now - since > 1000) {
    fpsEl.textContent = `${Math.round((frames * 1000) / (now - since))} fps`;
    cpuEl.textContent = `Agendador ${(engine.load * 100).toFixed(1)}%`;
    frames = 0;
    since = now;
  }
  requestAnimationFrame(frame);
}
renderAll();
requestAnimationFrame(frame);
initAutosave();
