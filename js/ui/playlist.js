// Playlist: organiza os patterns na linha do tempo.
import { store, emit, checkpoint, currentPattern, patternLength, songLength, uid, PLAYLIST_TRACKS } from '../state.js';
import { engine } from '../engine.js';
import { drag, hint } from './dom.js';
import { createWindow } from './windows.js';
import { createGrid, drawTimeline, HEADER } from './grid.js';

export function initPlaylist() {
  const win = createWindow('playlist', 'Playlist', { x: 20, y: 305, w: 1060, h: 290 });
  const grid = createGrid(win.body, {
    gutter: 90, rowH: 34, rows: PLAYLIST_TRACKS, stepW: 7,
    steps: () => songLength() + 16 * 16,
    draw,
  });
  const colorOf = (id) => {
    const i = store.project.patterns.findIndex((p) => p.id === id);
    return ['#5fae8b', '#c98a4b', '#6d93c9', '#b56f94', '#9a82c4', '#b9a94f'][i % 6];
  };

  function draw(g) {
    const c = g.ctx, p = store.project;
    c.fillStyle = '#2a3036';
    c.fillRect(0, 0, g.w, g.h);
    for (let t = 0; t < PLAYLIST_TRACKS; t++) {
      c.fillStyle = t % 2 ? '#2c3339' : '#30383f';
      c.fillRect(g.gutter, g.y(t), g.w, g.rowH - 1);
    }
    drawTimeline(g, g.h);
    c.save();
    c.beginPath();
    c.rect(g.gutter, HEADER, g.w, g.h - HEADER);
    c.clip();
    for (const clip of p.clips) {
      const pat = p.patterns.find((x) => x.id === clip.pattern);
      const x = g.x(clip.start), w = clip.len * g.stepW - 1, y = g.y(clip.track);
      if (!pat || x > g.w || x + w < g.gutter) continue;
      c.globalAlpha = p.mutedTracks.includes(clip.track) ? 0.35 : 1;
      c.fillStyle = colorOf(pat.id);
      c.fillRect(x, y + 1, w, g.rowH - 3);
      c.fillStyle = 'rgba(0,0,0,.55)';
      const len = patternLength(pat);
      const all = Object.values(pat.notes).flat();
      for (let offset = 0; offset < clip.len; offset += len) {
        for (const n of all) {
          if (offset + n.start >= clip.len) continue;
          c.fillRect(x + (offset + n.start) * g.stepW, y + 15 + (1 - n.key / 120) * 14,
            Math.max(1, Math.min(n.len, clip.len - offset - n.start) * g.stepW - 1), 2);
        }
      }
      c.fillStyle = '#101416';
      c.font = 'bold 10px system-ui';
      c.save();
      c.beginPath();
      c.rect(x, y, w, g.rowH);
      c.clip();
      c.fillText(pat.name, x + 4, y + 12);
      c.restore();
      c.globalAlpha = 1;
    }
    c.restore();
    for (let t = 0; t < PLAYLIST_TRACKS; t++) {
      const y = g.y(t);
      if (y + g.rowH < HEADER || y > g.h) continue;
      c.save();
      c.beginPath();
      c.rect(0, HEADER, g.gutter, g.h);
      c.clip();
      c.fillStyle = '#3a434b';
      c.fillRect(0, y, g.gutter - 2, g.rowH - 1);
      c.fillStyle = p.mutedTracks.includes(t) ? '#555d64' : '#7bea7b';
      c.beginPath();
      c.arc(g.gutter - 14, y + g.rowH / 2, 4, 0, Math.PI * 2);
      c.fill();
      c.fillStyle = '#dce2e7';
      c.font = '11px system-ui';
      c.fillText(`Track ${t + 1}`, 8, y + 21);
      c.restore();
    }
  }

  const clipAt = (step, track) => [...store.project.clips].reverse()
    .find((c) => c.track === track && step >= c.start && step < c.start + c.len);

  grid.canvas.addEventListener('pointerdown', (e) => {
    const g = grid, p = g.point(e), project = store.project;
    if (p.y < HEADER) {
      if (p.x < g.gutter) return;
      const seek = (pt) => engine.seek(Math.floor(g.stepAt(pt.x) / 4) * 4);
      seek(p);
      return;
    }
    const track = g.rowAt(p.y), step = g.stepAt(p.x);
    if (track < 0 || track >= PLAYLIST_TRACKS) return;
    if (p.x < g.gutter) {
      checkpoint();
      const i = project.mutedTracks.indexOf(track);
      if (i < 0) project.mutedTracks.push(track); else project.mutedTracks.splice(i, 1);
      emit();
      return;
    }
    let clip = clipAt(step, track);
    if (e.button === 2) {
      checkpoint();
      const erase = (pt) => {
        const hit = clipAt(g.stepAt(pt.x), g.rowAt(pt.y));
        if (hit) { store.project.clips = store.project.clips.filter((c) => c !== hit); g.redraw(); }
      };
      erase(p);
      drag(e, (_, __, ev) => erase(g.point(ev)), emit);
      return;
    }
    checkpoint();
    let resizing = false;
    if (!clip) {
      const pat = currentPattern();
      clip = { id: uid(), pattern: pat.id, track, start: Math.max(0, Math.floor(step / 16) * 16), len: patternLength(pat) };
      project.clips.push(clip);
    } else {
      store.ui.patternId = clip.pattern;
      resizing = p.x > g.x(clip.start + clip.len) - 7;
    }
    const origin = { ...clip };
    g.redraw();
    drag(e, (dx, dy, ev) => {
      const unit = ev.altKey ? 1 : 4;
      const ds = Math.round(dx / g.stepW / unit) * unit;
      if (resizing) clip.len = Math.max(unit, origin.len + ds);
      else {
        clip.start = Math.max(0, origin.start + ds);
        clip.track = Math.min(PLAYLIST_TRACKS - 1, Math.max(0, origin.track + Math.round(dy / g.rowH)));
      }
      g.redraw();
    }, emit);
  });
  grid.canvas.addEventListener('pointermove', () =>
    hint('Clique: inserir o pattern atual · Arraste: mover · Borda: redimensionar · Botão direito: apagar'));

  return {
    render() { grid.redraw(); },
    frame(position) {
      if (!win.visible) return;
      grid.setPlayhead(store.ui.mode === 'song' ? position : null);
    },
  };
}
