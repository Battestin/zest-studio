// Janelas flutuantes: mover, redimensionar, maximizar, fechar e trazer para frente.
import { h, drag } from './dom.js';

const windows = new Map();
let z = 1;
let active = null;

export function createWindow(id, title, { x, y, w, h: height, open = true }) {
  const body = h('div', { class: 'win-body' });
  const tools = h('div', { class: 'win-tools' });
  const titleEl = h('span', { class: 'win-title' }, title);
  const bar = h('div', { class: 'win-bar' }, titleEl, tools,
    h('button', { class: 'win-btn', title: 'Maximizar', onclick: () => el.classList.toggle('max') }, '▢'),
    h('button', { class: 'win-btn', title: 'Fechar (Esc)', onclick: () => win.hide() }, '✕'));
  const grip = h('div', { class: 'win-grip' });
  const el = h('section', { class: 'win', 'data-win': id, style: `left:${x}px;top:${y}px;width:${w}px;height:${height}px` }, bar, body, grip);

  const win = {
    id, el, body, tools,
    onShow: null,
    setTitle: (t) => { titleEl.textContent = t; },
    get visible() { return !el.hidden; },
    focus() {
      el.style.zIndex = ++z;
      active?.el.classList.remove('active');
      active = win;
      el.classList.add('active');
      document.dispatchEvent(new Event('winchange'));
    },
    show() { el.hidden = false; win.focus(); win.onShow?.(); },
    hide() {
      el.hidden = true;
      if (active === win) active = null;
      document.dispatchEvent(new Event('winchange'));
    },
    /** Como nas teclas F: abre, traz para frente ou fecha. */
    toggle() { if (el.hidden || active !== win) win.show(); else win.hide(); },
  };

  el.addEventListener('pointerdown', () => { if (active !== win) win.focus(); }, true);
  bar.addEventListener('pointerdown', (e) => {
    if (e.target.closest('button,select,input') || el.classList.contains('max')) return;
    const ox = el.offsetLeft, oy = el.offsetTop;
    drag(e, (dx, dy) => {
      const parent = el.parentElement;
      el.style.left = `${Math.min(parent.clientWidth - 60, Math.max(60 - el.offsetWidth, ox + dx))}px`;
      el.style.top = `${Math.min(parent.clientHeight - 28, Math.max(0, oy + dy))}px`;
    });
  });
  bar.addEventListener('dblclick', (e) => { if (!e.target.closest('button,select,input')) el.classList.toggle('max'); });
  grip.addEventListener('pointerdown', (e) => {
    const ow = el.offsetWidth, oh = el.offsetHeight;
    drag(e, (dx, dy) => {
      el.style.width = `${Math.max(320, ow + dx)}px`;
      el.style.height = `${Math.max(160, oh + dy)}px`;
    });
  });

  el.hidden = !open;
  document.getElementById('workspace').append(el);
  windows.set(id, win);
  if (open) win.focus();
  return win;
}

export const getWindow = (id) => windows.get(id);
export const activeWindow = () => active;
