// Minimal DOM helpers (no framework).
export function h(tag, attrs, ...children) {
  const el = document.createElement(tag);
  if (attrs) {
    for (const [k, v] of Object.entries(attrs)) {
      if (v === undefined || v === null || v === false) continue;
      if (k === 'class') el.className = v;
      else if (k === 'style' && typeof v === 'object') Object.assign(el.style, v);
      else if (k.startsWith('on') && typeof v === 'function') el.addEventListener(k.slice(2).toLowerCase(), v);
      else if (k === 'html') el.innerHTML = v;
      else if (v === true) el.setAttribute(k, '');
      else el.setAttribute(k, v);
    }
  }
  append(el, children);
  return el;
}

function append(el, children) {
  for (const c of children.flat(Infinity)) {
    if (c === null || c === undefined || c === false) continue;
    el.append(c instanceof Node ? c : document.createTextNode(String(c)));
  }
}

export function clear(el) {
  while (el.firstChild) el.firstChild.remove();
  return el;
}

export function $(sel, root = document) {
  return root.querySelector(sel);
}

/** Inline SVG icons (24x24 viewBox, stroke-based). */
const ICONS = {
  files: '<path d="M4 4h6l2 2h8v14H4z"/>',
  file: '<path d="M6 3h8l4 4v14H6z"/><path d="M14 3v4h4"/>',
  assets: '<rect x="3" y="5" width="18" height="14" rx="2"/><circle cx="9" cy="10" r="2"/><path d="M21 16l-5-5-8 8"/>',
  snippets: '<path d="M8 7l-5 5 5 5M16 7l5 5-5 5M13 5l-2 14"/>',
  vram: '<rect x="3" y="4" width="18" height="16" rx="1"/><path d="M3 10h18M9 4v16M15 10v10"/>',
  tools: '<path d="M14 7a4 4 0 1 0 3 3l4 4-3 3-4-4a4 4 0 0 1-3-3"/><path d="M3 21l7-7"/>',
  settings: '<circle cx="12" cy="12" r="3"/><path d="M12 2v3M12 19v3M2 12h3M19 12h3M5 5l2 2M17 17l2 2M5 19l2-2M17 7l2-2"/>',
  play: '<path d="M7 4l13 8-13 8z" fill="currentColor"/>',
  build: '<path d="M4 20h16M6 16l6-12 6 12M9 11h6"/>',
  stop: '<rect x="6" y="6" width="12" height="12" fill="currentColor"/>',
  plus: '<path d="M12 5v14M5 12h14"/>',
  refresh: '<path d="M20 12a8 8 0 1 1-3-6.2M20 4v5h-5"/>',
  trash: '<path d="M4 7h16M9 7V4h6v3M6 7l1 13h10l1-13"/>',
  folder: '<path d="M3 6h7l2 2h9v11H3z"/>',
  chevron: '<path d="M9 6l6 6-6 6"/>',
  image: '<rect x="3" y="5" width="18" height="14" rx="2"/><path d="M3 16l5-5 4 4 3-3 6 6"/>',
  sound: '<path d="M4 9v6h4l5 4V5L8 9z"/><path d="M16 9a4 4 0 0 1 0 6M18.5 6.5a8 8 0 0 1 0 11"/>',
  music: '<path d="M9 18V5l11-2v13"/><circle cx="6" cy="18" r="3"/><circle cx="17" cy="16" r="3"/>',
  keys: '<rect x="3" y="5" width="18" height="14" rx="1.5"/><path d="M7.5 13v6M12 13v6M16.5 13v6"/><path d="M6.3 5h2.4v8H6.3zM10.8 5h2.4v8h-2.4zM15.3 5h2.4v8h-2.4z" fill="currentColor"/>',
  notes: '<path d="M3 7h18M3 11h18M3 15h18" stroke-width="1"/><circle cx="8" cy="15" r="2" fill="currentColor"/><path d="M10 15V5"/><circle cx="15" cy="11" r="2" fill="currentColor"/><path d="M17 11V3"/>',
  video: '<rect x="3" y="6" width="13" height="12" rx="2"/><path d="M16 10l5-3v10l-5-3"/>',
  data: '<path d="M4 6c0-2 16-2 16 0v12c0 2-16 2-16 0z"/><path d="M4 6c0 2 16 2 16 0M4 12c0 2 16 2 16 0"/>',
  cube: '<path d="M12 3l8 4.5v9L12 21l-8-4.5v-9z"/><path d="M4 7.5l8 4.5 8-4.5M12 12v9"/>',
  check: '<path d="M5 12l5 5 9-10"/>',
  x: '<path d="M6 6l12 12M18 6L6 18"/>',
  warn: '<path d="M12 3l10 18H2z"/><path d="M12 10v4M12 17v.5"/>',
  disc: '<circle cx="12" cy="12" r="9"/><circle cx="12" cy="12" r="2"/>',
  code: '<path d="M8 7l-5 5 5 5M16 7l5 5-5 5"/>',
  home: '<path d="M3 11l9-7 9 7v9H3z"/>',
  bug: '<rect x="7" y="8" width="10" height="12" rx="5"/><path d="M12 8v12M9 5l1.5 3M15 5l-1.5 3M3 12h4M17 12h4M4 18l3.5-2M20 18l-3.5-2M4 6l3.5 2.5M20 6l-3.5 2.5"/>',
  continue: '<path d="M5 4v16" /><path d="M9 4l11 8-11 8z" fill="currentColor"/>',
  pause: '<path d="M8 5v14M16 5v14" stroke-width="3"/>',
  stepOver: '<path d="M4 13a8 8 0 0 1 15-3.5"/><path d="M20 5v5h-5"/><circle cx="12" cy="18" r="2" fill="currentColor"/>',
  stepInto: '<path d="M12 3v11M7 9l5 5 5-5"/><circle cx="12" cy="19" r="2" fill="currentColor"/>',
  stepOut: '<path d="M12 15V4M7 9l5-5 5 5"/><circle cx="12" cy="19" r="2" fill="currentColor"/>',
};

export function icon(name, size = 18) {
  const span = document.createElement('span');
  span.className = 'ui-icon';
  span.innerHTML = `<svg width="${size}" height="${size}" viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="1.8" stroke-linecap="round" stroke-linejoin="round">${ICONS[name] || ''}</svg>`;
  return span;
}

export function formatBytes(n) {
  if (n === undefined || n === null) return '';
  if (n < 1024) return `${n} B`;
  if (n < 1024 * 1024) return `${(n / 1024).toFixed(1)} KB`;
  return `${(n / 1024 / 1024).toFixed(2)} MB`;
}

export function debounce(fn, ms) {
  let t = null;
  return (...args) => {
    clearTimeout(t);
    t = setTimeout(() => fn(...args), ms);
  };
}

/** The four PlayStation face buttons as a small logo (SVG, so all shapes have equal weight). */
const PS_SHAPES = {
  tri: '<path d="M12 4.5l8 13.5H4z"/>',
  cir: '<circle cx="12" cy="12" r="7.5"/>',
  cro: '<path d="M6 6l12 12M18 6L6 18"/>',
  squ: '<rect x="5.5" y="5.5" width="13" height="13"/>',
};

export function psLogo() {
  const el = document.createElement('div');
  el.className = 'logo';
  for (const [k, d] of Object.entries(PS_SHAPES)) {
    const b = document.createElement('span');
    b.className = `b ${k}`;
    b.innerHTML = `<svg viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="2.4" stroke-linejoin="round" stroke-linecap="round">${d}</svg>`;
    el.append(b);
  }
  return el;
}
