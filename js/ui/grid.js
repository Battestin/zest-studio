// Base dos editores em canvas (piano roll e playlist): rolagem, zoom e cursor de reprodução.
import { h } from './dom.js';

export const HEADER = 22;

export function createGrid(parent, { gutter, rowH, rows, stepW, draw, steps }) {
  const canvas = h('canvas');
  const playhead = h('div', { class: 'playhead', hidden: true });
  const wrap = h('div', { class: 'grid-wrap' }, canvas, playhead);
  parent.append(wrap);
  const g = {
    canvas, wrap, gutter, rowH, rows, stepW, sx: 0, sy: 0, w: 0, h: 0, footer: 0,
    ctx: canvas.getContext('2d', { alpha: false }),
    x: (step) => g.gutter + step * g.stepW - g.sx,
    y: (row) => HEADER + row * g.rowH - g.sy,
    stepAt: (px) => (px - g.gutter + g.sx) / g.stepW,
    rowAt: (py) => Math.floor((py - HEADER + g.sy) / g.rowH),
    point(e) {
      const r = canvas.getBoundingClientRect();
      return { x: e.clientX - r.left, y: e.clientY - r.top };
    },
    clamp() {
      const maxX = Math.max(0, steps() * g.stepW - (g.w - g.gutter));
      const maxY = Math.max(0, g.rows * g.rowH - (g.h - HEADER - g.footer));
      g.sx = Math.min(maxX, Math.max(0, g.sx));
      g.sy = Math.min(maxY, Math.max(0, g.sy));
    },
    redraw() {
      if (g.queued) return;
      g.queued = true;
      requestAnimationFrame(() => {
        g.queued = false;
        if (!g.w) return;
        g.clamp();
        draw(g);
      });
    },
    setPlayhead(step) {
      const px = step === null ? -1 : g.x(step);
      playhead.hidden = px < g.gutter || px > g.w;
      if (!playhead.hidden) playhead.style.transform = `translateX(${px}px)`;
    },
  };
  new ResizeObserver(() => {
    const dpr = window.devicePixelRatio || 1;
    g.w = wrap.clientWidth;
    g.h = wrap.clientHeight;
    canvas.width = g.w * dpr;
    canvas.height = g.h * dpr;
    g.ctx.setTransform(dpr, 0, 0, dpr, 0, 0);
    g.redraw();
  }).observe(wrap);
  canvas.addEventListener('wheel', (e) => {
    e.preventDefault();
    if (e.ctrlKey) {
      const { x } = g.point(e), at = g.stepAt(x);
      g.stepW = Math.min(80, Math.max(3, g.stepW * (e.deltaY < 0 ? 1.15 : 1 / 1.15)));
      g.sx = at * g.stepW - (x - g.gutter);
    } else if (e.shiftKey) g.sx += e.deltaY || e.deltaX;
    else { g.sy += e.deltaY; g.sx += e.deltaX; }
    g.redraw();
  }, { passive: false });
  canvas.addEventListener('contextmenu', (e) => e.preventDefault());
  return g;
}

/** Linhas verticais e régua de compassos (só o trecho visível). */
export function drawTimeline(g, bottom) {
  const c = g.ctx;
  const first = Math.floor(g.sx / g.stepW), last = Math.ceil((g.sx + g.w) / g.stepW);
  for (let s = first; s <= last; s++) {
    const bar = s % 16 === 0, beat = s % 4 === 0;
    if (!beat && g.stepW < 8) continue;
    if (!bar && g.stepW < 4) continue;
    c.fillStyle = bar ? '#5b6670' : beat ? '#3d454d' : '#2c3238';
    c.fillRect(Math.round(g.x(s)), HEADER, 1, bottom - HEADER);
  }
  c.fillStyle = '#20252a';
  c.fillRect(0, 0, g.w, HEADER);
  c.fillStyle = '#aab4bd';
  c.font = '11px system-ui';
  const every = g.stepW * 16 < 30 ? 4 : 1;
  for (let bar = Math.floor(first / 16); bar * 16 <= last; bar++) {
    if (bar % every) continue;
    c.fillText(String(bar + 1), g.x(bar * 16) + 4, 15);
    c.fillRect(Math.round(g.x(bar * 16)), 12, 1, 10);
  }
}
