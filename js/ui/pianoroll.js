// Piano roll em canvas.
import { store, emit, checkpoint, currentPattern, currentChannel, notesOf, patternLength, defaultKey } from '../state.js';
import { engine } from '../engine.js';
import { h, drag, hint } from './dom.js';
import { createWindow } from './windows.js';
import { createGrid, drawTimeline, HEADER } from './grid.js';

const KEYS = 120, VEL_H = 70;
const NAMES = ['C', 'C#', 'D', 'D#', 'E', 'F', 'F#', 'G', 'G#', 'A', 'A#', 'B'];
const isBlack = (k) => NAMES[k % 12].includes('#');
const keyName = (k) => `${NAMES[k % 12]}${Math.floor(k / 12)}`;

export const TOOLS = [
  ['draw', 'P', '✏', 'Desenhar'], ['paint', 'B', '🖌', 'Pintar'], ['delete', 'D', '⌫', 'Apagar'],
  ['mute', 'T', '🔇', 'Silenciar'], ['slice', 'C', '✂', 'Cortar'], ['select', 'E', '▭', 'Selecionar'],
];

export function initPianoRoll() {
  const win = createWindow('pianoroll', 'Piano roll', { x: 60, y: 60, w: 880, h: 440, open: false });
  let tool = 'draw', selection = new Set(), clipboard = [], box = null, lastLen = 2;

  const toolButtons = TOOLS.map(([id, key, icon, label]) => h('button', {
    class: 'tool', 'data-tool': id, title: `${label} (${key})`, 'aria-label': label, onclick: () => setTool(id),
  }, icon));
  const snapSelect = h('select', {
    'aria-label': 'Snap', onchange: (e) => { store.ui.snap = +e.target.value; e.target.blur(); },
  }, [['1/4 passo', 0.25], ['1/2 passo', 0.5], ['Passo', 1], ['Batida', 4], ['Compasso', 16]]
    .map(([l, v]) => h('option', { value: v, selected: v === 1 }, `Snap: ${l}`)));
  win.tools.append(...toolButtons, snapSelect);
  function setTool(id) {
    tool = id;
    toolButtons.forEach((b) => b.classList.toggle('on', b.dataset.tool === id));
  }
  setTool('draw');

  const grid = createGrid(win.body, {
    gutter: 56, rowH: 16, rows: KEYS, stepW: 24,
    steps: () => patternLength(currentPattern()) + 64,
    draw,
  });
  grid.footer = VEL_H;

  const notes = () => (currentChannel() ? currentPattern().notes[currentChannel().id] || [] : []);
  const rowOf = (key) => KEYS - 1 - key;
  const snap = (s) => Math.floor(s / store.ui.snap) * store.ui.snap;

  function draw(g) {
    const c = g.ctx, bottom = g.h - VEL_H, ch = currentChannel();
    c.fillStyle = '#2a3036';
    c.fillRect(0, 0, g.w, g.h);
    const top = Math.max(0, g.rowAt(HEADER)), end = Math.min(KEYS - 1, g.rowAt(bottom));
    for (let r = top; r <= end; r++) {
      const k = KEYS - 1 - r;
      c.fillStyle = isBlack(k) ? '#252a30' : '#2e353c';
      c.fillRect(g.gutter, g.y(r), g.w, g.rowH - 1);
    }
    drawTimeline(g, bottom);
    // área além do fim do pattern
    c.fillStyle = 'rgba(0,0,0,.18)';
    const endX = g.x(patternLength(currentPattern()));
    c.fillRect(endX, HEADER, Math.max(0, g.w - endX), bottom - HEADER);

    c.save();
    c.beginPath();
    c.rect(g.gutter, HEADER, g.w - g.gutter, bottom - HEADER);
    c.clip();
    for (const n of notes()) {
      const x = g.x(n.start), w = Math.max(3, n.len * g.stepW - 1), y = g.y(rowOf(n.key));
      if (x > g.w || x + w < g.gutter) continue;
      c.globalAlpha = n.mute ? 0.3 : 0.55 + n.vel * 0.45;
      c.fillStyle = selection.has(n) ? '#ff6b6b' : ch.color;
      c.fillRect(x, y, w, g.rowH - 2);
      c.globalAlpha = 1;
      if (w > 24) {
        c.fillStyle = '#14181b';
        c.font = '10px system-ui';
        c.fillText(keyName(n.key), x + 3, y + 11);
      }
    }
    if (box) {
      c.strokeStyle = '#fff';
      c.setLineDash([4, 3]);
      c.strokeRect(box.x, box.y, box.w, box.h);
      c.setLineDash([]);
    }
    c.restore();

    // teclado
    for (let r = top; r <= end; r++) {
      const k = KEYS - 1 - r, y = Math.max(HEADER, g.y(r));
      c.fillStyle = isBlack(k) ? '#16191c' : '#d8dde2';
      c.fillRect(0, y, g.gutter - 2, g.y(r) + g.rowH - 1 - y);
      if (k % 12 === 0 && g.y(r) >= HEADER) {
        c.fillStyle = '#333';
        c.font = '10px system-ui';
        c.fillText(keyName(k), g.gutter - 26, y + 11);
      }
    }
    // faixa de velocidade
    c.fillStyle = '#1c2024';
    c.fillRect(0, bottom, g.w, VEL_H);
    c.fillStyle = '#8b959e';
    c.font = '10px system-ui';
    c.fillText('Velocity', 6, bottom + 14);
    for (const n of notes()) {
      const x = g.x(n.start);
      if (x < g.gutter || x > g.w) continue;
      const bh = n.vel * (VEL_H - 10);
      c.fillStyle = selection.has(n) ? '#ff6b6b' : ch.color;
      c.fillRect(x, g.h - bh, 3, bh);
      c.fillRect(x - 1, g.h - bh - 3, 6, 5);
    }
  }

  function noteAt(p) {
    const step = grid.stepAt(p.x), key = KEYS - 1 - grid.rowAt(p.y);
    const list = notes();
    for (let i = list.length - 1; i >= 0; i--) {
      const n = list[i];
      if (n.key === key && step >= n.start && step < n.start + Math.max(n.len, 4 / grid.stepW)) return n;
    }
    return null;
  }
  const remove = (set) => {
    const ch = currentChannel();
    currentPattern().notes[ch.id] = notes().filter((n) => !set.has(n));
    set.forEach((n) => selection.delete(n));
  };

  grid.canvas.addEventListener('pointerdown', (e) => {
    const ch = currentChannel();
    if (!ch) return;
    const p = grid.point(e), g = grid;

    if (p.y >= g.h - VEL_H) { // editar velocity
      checkpoint();
      const apply = (pt) => {
        const v = Math.min(1, Math.max(0.05, (g.h - pt.y) / (VEL_H - 10)));
        notes().forEach((n) => { if (Math.abs(g.x(n.start) - pt.x) < 6) n.vel = v; });
        g.redraw();
      };
      apply(p);
      drag(e, (_, __, ev) => apply(g.point(ev)), emit);
      return;
    }
    if (p.y < HEADER) { engine.seek(g.stepAt(p.x)); return; }
    if (p.x < g.gutter) { engine.preview(ch, KEYS - 1 - g.rowAt(p.y)); return; }

    const hit = noteAt(p);
    const erasing = e.button === 2 || tool === 'delete';
    if (erasing) {
      checkpoint();
      const erase = (pt) => { const n = noteAt(pt); if (n) { remove(new Set([n])); g.redraw(); } };
      erase(p);
      drag(e, (_, __, ev) => erase(g.point(ev)), emit);
      return;
    }
    if (tool === 'mute') { if (hit) { checkpoint(); hit.mute = !hit.mute; emit(); } return; }
    if (tool === 'slice') {
      const at = Math.round(g.stepAt(p.x) / store.ui.snap) * store.ui.snap;
      if (hit && at > hit.start && at < hit.start + hit.len) {
        checkpoint();
        notesOf(ch.id).push({ ...hit, start: at, len: hit.start + hit.len - at });
        hit.len = at - hit.start;
        emit();
      }
      return;
    }
    if (tool === 'select' || e.ctrlKey) {
      if (hit) { if (!selection.has(hit)) selection = new Set([hit]); move(e, hit); return; }
      const from = p;
      drag(e, (_, __, ev) => {
        const to = g.point(ev);
        box = { x: Math.min(from.x, to.x), y: Math.min(from.y, to.y), w: Math.abs(to.x - from.x), h: Math.abs(to.y - from.y) };
        selection = new Set(notes().filter((n) => {
          const x = g.x(n.start), y = g.y(rowOf(n.key));
          return x < box.x + box.w && x + n.len * g.stepW > box.x && y < box.y + box.h && y + g.rowH > box.y;
        }));
        g.redraw();
      }, () => { box = null; g.redraw(); });
      selection.clear();
      g.redraw();
      return;
    }
    if (hit) { move(e, hit); return; }

    checkpoint();
    const key = KEYS - 1 - g.rowAt(p.y);
    if (key < 0 || key >= KEYS) return;
    const note = { start: Math.max(0, snap(g.stepAt(p.x))), len: lastLen, key, vel: 0.8 };
    notesOf(ch.id).push(note);
    engine.preview(ch, key);
    selection.clear();
    if (tool === 'paint') {
      drag(e, (_, __, ev) => {
        const s = snap(g.stepAt(g.point(ev).x));
        const list = notesOf(ch.id);
        if (s >= 0 && !list.some((n) => n.key === key && s < n.start + n.len && s + lastLen > n.start)) {
          list.push({ start: s, len: lastLen, key, vel: 0.8 });
          g.redraw();
        }
      }, emit);
      g.redraw();
    } else move(e, note, true);
  });

  /** Arrasta notas (ou redimensiona pela borda direita). */
  function move(e, hit, fresh = false) {
    const g = grid, p = g.point(e);
    const resizing = !fresh && p.x > g.x(hit.start + hit.len) - Math.min(7, (hit.len * g.stepW) / 3);
    let group = selection.has(hit) ? [...selection] : [hit];
    if (!fresh) checkpoint();
    if (e.shiftKey && !fresh && !resizing) { // Shift+arrastar duplica
      const copies = group.map((n) => ({ ...n }));
      notesOf(currentChannel().id).push(...copies);
      hit = copies[group.indexOf(hit)];
      group = copies;
      selection = new Set(copies);
    }
    const origin = group.map((n) => ({ ...n }));
    let lastKey = hit.key;
    g.redraw();
    drag(e, (dx, dy) => {
      const ds = Math.round(dx / g.stepW / store.ui.snap) * store.ui.snap;
      const dk = -Math.round(dy / g.rowH);
      group.forEach((n, i) => {
        if (resizing) n.len = Math.max(store.ui.snap, origin[i].len + ds);
        else {
          n.start = Math.max(0, origin[i].start + ds);
          n.key = Math.min(KEYS - 1, Math.max(0, origin[i].key + dk));
        }
      });
      if (resizing) lastLen = hit.len;
      else if (hit.key !== lastKey) { lastKey = hit.key; engine.preview(currentChannel(), hit.key, 0.7, 0.15); }
      g.redraw();
    }, emit);
  }

  grid.canvas.addEventListener('pointermove', (e) => {
    const p = grid.point(e);
    const hit = noteAt(p);
    grid.canvas.style.cursor = hit && p.x > grid.x(hit.start + hit.len) - 7 ? 'ew-resize' : hit ? 'move' : 'default';
    const key = KEYS - 1 - grid.rowAt(p.y);
    if (key >= 0 && p.y > HEADER) hint(`${keyName(key)} · passo ${Math.max(1, Math.floor(grid.stepAt(p.x)) + 1)}`);
  });

  /** Atalhos quando o piano roll está em foco. Retorna true se tratou a tecla. */
  function key(e) {
    const ch = currentChannel();
    if (!ch) return false;
    const k = e.key.toLowerCase();
    const targets = () => (selection.size ? [...selection] : notes());
    if (e.ctrlKey) {
      if (k === 'a') selection = new Set(notes());
      else if (k === 'c') clipboard = targets().map((n) => ({ ...n }));
      else if (k === 'x') { checkpoint(); clipboard = targets().map((n) => ({ ...n })); remove(new Set(targets())); }
      else if (k === 'v' && clipboard.length) {
        checkpoint();
        const copies = clipboard.map((n) => ({ ...n }));
        notesOf(ch.id).push(...copies);
        selection = new Set(copies);
      } else if (k === 'b') {
        const src = targets();
        if (!src.length) return true;
        checkpoint();
        const first = Math.min(...src.map((n) => n.start));
        const span = Math.ceil(Math.max(...src.map((n) => n.start + n.len)) - first);
        const copies = src.map((n) => ({ ...n, start: n.start + span }));
        notesOf(ch.id).push(...copies);
        selection = new Set(copies);
      } else if (k === 'q') {
        checkpoint();
        targets().forEach((n) => { n.start = Math.round(n.start / store.ui.snap) * store.ui.snap; });
      } else if (k === 'arrowup' || k === 'arrowdown') {
        checkpoint();
        targets().forEach((n) => { n.key = Math.min(KEYS - 1, Math.max(0, n.key + (k === 'arrowup' ? 12 : -12))); });
      } else return false;
      emit();
      return true;
    }
    const t = TOOLS.find((x) => x[1].toLowerCase() === k);
    if (t) { setTool(t[0]); return true; }
    if ((k === 'delete' || k === 'backspace') && selection.size) {
      checkpoint();
      remove(new Set(selection));
      emit();
      return true;
    }
    return false;
  }

  /** Rola a grade até as notas do canal (ou até a nota padrão dele). */
  function center() {
    const ch = currentChannel();
    if (!ch) return;
    const keys = notes().map((n) => n.key);
    const mid = keys.length ? (Math.min(...keys) + Math.max(...keys)) / 2 : defaultKey(ch);
    const view = (grid.h || 400) - HEADER - VEL_H;
    grid.sy = (rowOf(mid) + 0.5) * grid.rowH - view / 2;
  }

  let lastContext = '';
  return {
    key,
    render() {
      const ch = currentChannel();
      const context = `${currentPattern().id}/${ch?.id}`;
      if (context !== lastContext) { selection.clear(); lastContext = context; center(); }
      // descarta seleção de notas que sumiram (ex.: desfazer)
      const live = new Set(notes());
      selection.forEach((n) => { if (!live.has(n)) selection.delete(n); });
      win.setTitle(`Piano roll — ${ch?.name ?? '—'}`);
      grid.redraw();
    },
    frame(position) {
      if (win.visible) grid.setPlayhead(engine.playing && store.ui.mode === 'pat' ? position : null);
    },
  };
}
