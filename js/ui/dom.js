// Utilitários de interface. Texto sempre entra via textContent (nunca innerHTML).
export function h(tag, props = {}, ...children) {
  const el = document.createElement(tag);
  for (const [k, v] of Object.entries(props)) {
    if (v === undefined || v === null || v === false) continue;
    if (k.startsWith('on')) el.addEventListener(k.slice(2), v);
    else if (k === 'class') el.className = v;
    else if (k === 'style') el.style.cssText = v;
    else el.setAttribute(k, v === true ? '' : v);
  }
  el.append(...children.flat().filter((c) => c !== null && c !== undefined && c !== false));
  return el;
}

export function drag(event, onMove, onUp) {
  const x = event.clientX, y = event.clientY;
  const move = (e) => onMove(e.clientX - x, e.clientY - y, e);
  const up = (e) => {
    window.removeEventListener('pointermove', move);
    window.removeEventListener('pointerup', up);
    window.removeEventListener('pointercancel', up);
    onUp?.(e);
  };
  window.addEventListener('pointermove', move);
  window.addEventListener('pointerup', up);
  window.addEventListener('pointercancel', up);
}

export const hint = (text) => { document.getElementById('hint').textContent = text; };

/** Botão giratório: arraste na vertical; duplo clique restaura o padrão. */
export function knob({ label, min = 0, max = 1, value, def, format, onStart, onInput }) {
  let v = value;
  const el = h('div', { class: 'knob', role: 'slider', 'aria-label': label });
  const show = () => {
    el.style.setProperty('--angle', `${-135 + ((v - min) / (max - min)) * 270}deg`);
    el.setAttribute('aria-valuenow', v.toFixed(2));
  };
  const text = () => `${label}: ${format ? format(v) : `${Math.round(((v - min) / (max - min)) * 100)}%`}`;
  const set = (n) => { v = Math.min(max, Math.max(min, n)); show(); onInput(v); hint(text()); };
  el.addEventListener('pointerdown', (e) => {
    if (e.button !== 0) return;
    e.preventDefault();
    const start = v;
    onStart?.();
    drag(e, (_, dy, ev) => set(start - (dy / (ev.shiftKey ? 800 : 150)) * (max - min)));
  });
  el.addEventListener('dblclick', () => { onStart?.(); set(def ?? value); });
  el.addEventListener('pointerenter', () => hint(text()));
  show();
  return el;
}

export function download(blob, name) {
  const url = URL.createObjectURL(blob);
  h('a', { href: url, download: name }).click();
  setTimeout(() => URL.revokeObjectURL(url), 5000);
}
